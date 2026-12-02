import { writeFile, mkdir, appendFile } from "node:fs/promises"
import { assessment, graph, reviewOutputSchema } from "./graph.ts"
import { api, heading, snapshot, target, verdictHeading } from "./github.ts"
import { intakeComment, intakeHeading, intakeOutputSchema, replyOutputSchema, parseIntake, reconcile, sameQuestion, waitingOn, type Intake } from "./intake.ts"
import { plan, type Trigger } from "./policy.ts"

const number = Number(process.argv[2])
if (!Number.isSafeInteger(number) || number < 1) throw Error("Usage: npm run review-pr -- PR_NUMBER")
const stage = process.env.REVIEW_STAGE || "preview"
const trigger = (process.env.REVIEW_TRIGGER || "review") as Trigger
const data = await snapshot(number)
const { context, input, previous } = data
const id = process.env.COMMENT_ID
const inline = context.threads
  .flatMap((t) => t.comments.nodes)
  .find((c) => String(c.fullDatabaseId) === id)
const comment =
  process.env.COMMENT_KIND === "inline"
    ? inline
    : process.env.COMMENT_KIND === "review"
      ? context.reviews.find((r) => String(r.id) === id)
      : context.comments.find((c) => String(c.id) === id)
const commentAuthor =
  comment && (typeof comment.author === "string" ? comment.author : comment.author?.login)
const body =
  commentAuthor && !/\[bot\]$/.test(commentAuthor) && commentAuthor !== "github-actions"
    ? comment?.body || ""
    : ""
const changeRequested = comment && "state" in comment && comment.state === "CHANGES_REQUESTED" &&
  commentAuthor !== "github-actions[bot]"
const prior = context.priorIntake ?? (
  !data.intake && previous.includes("\nIntake checked: `" + input.sha + "` · base `" + context.base + "`\n")
    ? reconcile(input.sha, context.base, { feature: "", split: "" })
    : undefined
)
const pending = prior && waitingOn(prior) !== "ready"
const classify = prior?.head !== input.sha || prior?.base !== context.base
const changedScope = pending && classify
const route = changedScope && (trigger === "sync" || trigger === "sweep") ? "review"
  : prior?.reviewDue && trigger === "sweep" ? "review"
  : changeRequested && !pending ? "review" : plan(trigger, previous, body)
const needed = input.active && !input.gaps.length && route !== "refresh" &&
  (!pending || classify || route === "triage")
const canPublish = stage === "publish" && input.active

function liveStatus(code: string, revisionMatches: boolean) {
  if (!revisionMatches) return "New revision awaiting review"
  if (input.gaps.length) return "Review incomplete"
  return code
}
async function currentRevision() {
  const { data: pr } = await api.rest.pulls.get({ ...target, pull_number: number })
  return pr.state === "open" && !pr.draft && pr.head.sha === input.sha && pr.base.sha === context.base
}
async function publishSummary(message: string) {
  console.log(message)
  if (!canPublish || message === previous || !(await currentRevision())) return
  if (data.summary)
    await api.rest.issues.updateComment({ ...target, comment_id: data.summary.id, body: message })
  else await api.rest.issues.createComment({ ...target, issue_number: number, body: message })
}
async function run() {
  if (stage === "preview") {
    console.log({ pr: number, head: input.sha, ci: input.ci, route, classify, intake: prior && waitingOn(prior), gaps: input.gaps })
    return
  }
  if (stage === "plan") {
    await appendFile(
      process.env.GITHUB_OUTPUT!,
      `key=${data.key}\nactive=${input.active}\nneeded=${needed}\ntriage=${needed && route === "triage"}\nclassify=${needed && classify}\n`,
    )
    if (!needed) return
    await mkdir(".review", { recursive: true })
    const reply = data.trustedReply
    await writeFile(".review/gate.json", JSON.stringify({
      head: input.sha, base: context.base, prior, classify, triage: route === "triage",
      ownerAuthored: context.ownerAuthored,
      who: {
        author: !!reply && reply.login.toLowerCase() === context.author.toLowerCase(),
        owner: !!reply && reply.login.toLowerCase() === target.owner.toLowerCase(),
        fresh: !!reply && !!data.intake?.created_at && Date.parse(reply.at) >= Date.parse(data.intake.created_at),
      },
    }))
    if (route === "triage")
      await writeFile(
        ".review/replies.json",
        JSON.stringify(
          {
            title: context.title,
            previous,
            intake: prior,
            // Apply only this authenticated actor's decisions; never attribute another
            // person's approval to the actor whose event is being processed.
            decisionReplies: data.decisionReplies.some(r => r.id === reply?.id)
              ? data.decisionReplies.filter(r => r.login.toLowerCase() === reply!.login.toLowerCase()) : [],
            head: input.sha,
            comment,
            thread: context.threads.find((t) =>
              t.comments.nodes.some((c) => String(c.fullDatabaseId) === id),
            ),
          },
          null,
          2,
        ),
      )
    await appendFile(
      process.env.GITHUB_OUTPUT!,
      "schema=" + JSON.stringify(reviewOutputSchema) + "\nintakeSchema=" + JSON.stringify(intakeOutputSchema) +
      "\nreplySchema=" + JSON.stringify(replyOutputSchema) + "\n",
    )
    const { files, ...rest } = context
    for (const [i, file] of files.entries())
      await writeFile(".review/patch-" + i + ".txt", file.patch || "(No text patch)")
    await writeFile(
      ".review/input.json",
      JSON.stringify(
        { ...rest, code: { head: "source/head", base: "source/base" },
          files: files.map(({ patch, ...f }, i) => ({ ...f, source: "patch-" + i + ".txt" })) },
        null,
        2,
      ),
    )
    return
  }
  if (!["report", "publish"].includes(stage)) throw Error("Unknown review stage")
  if (!input.active) return
  const stale = process.env.REVIEW_KEY !== data.key
  if (stale && (!pending || !process.env.REVIEW_GATE || !process.env.REVIEW_KEY?.endsWith(":" + data.decisionKey))) {
    console.log("PR changed. Discarding result.")
    return
  }
  const refresh = async (status?: string) => {
    if (!previous) {
      if (data.summary && status) await publishSummary([heading, "", "Status: " + status, "", "Current CI: " + input.ci].join("\n"))
      return
    }
    const code = /^Code assessment: (.+)$/m.exec(previous)?.[1] || "Review incomplete"
    const same = previous.includes(
      "\nReviewed commit: `" + input.sha + "` · base `" + context.base + "`\n",
    )
    await publishSummary(
      previous
        .replace(/^Status: .*$/m, "Status: " + (status || liveStatus(code, same)))
        .replace(/^Current CI: .*$/m, "Current CI: " + input.ci),
    )
  }
  function holdStatus(state: Intake) {
    if (waitingOn(state) === "feature") return state.featureDecision === "deferred"
      ? "Feature deferred by maintainer" : "Waiting for a maintainer feature decision"
    return state.splitDecision === "splitting" ? "Waiting for revised scope" : "Waiting for the author's scope decision"
  }
  async function closeSuperseded(keepId?: number) {
    if (!canPublish) return
    for (const old of data.intakeComments) {
      if (old.id === keepId) continue
      const question = (old.body || "").split("\n<!-- intake-v1 ")[0].slice(intakeHeading.length).trim()
      const archived = `## Previous Clawdmeter PR intake\n\n${question}\n\n**Superseded.** [Current intake question](#issuecomment-${keepId})`
      if (await currentRevision()) await api.rest.issues.updateComment({ ...target, comment_id: old.id, body: archived })
    }
  }
  if (route === "refresh" || process.env.REVIEW_REUSE === "true" || (!needed && pending)) {
    if (pending && stage === "report") console.log(intakeComment(prior, target.owner).split("\n<!--")[0])
    await closeSuperseded(data.intake?.id)
    await refresh(pending ? holdStatus(prior) : prior?.reviewDue ? "Awaiting fresh code review" : undefined)
    return
  }
  let scope: Intake | undefined
  if (needed) {
    if (!process.env.REVIEW_GATE) throw Error("Intake did not produce a decision")
    scope = parseIntake(process.env.REVIEW_GATE)
    if (scope.head !== input.sha || scope.base !== context.base) throw Error("Intake evaluated a different revision")
    const waiting = waitingOn(scope) !== "ready"
    scope.reviewDue = !waiting && !!data.intake
    if (waiting || data.intake) {
      const message = intakeComment(scope, target.owner)
      console.log(message.split("\n<!--")[0])
      let keepId = data.intake?.id
      if (canPublish && message !== data.intake?.body && await currentRevision()) {
        if (data.intake && (!waiting || sameQuestion(prior, scope)))
          await api.rest.issues.updateComment({ ...target, comment_id: data.intake.id, body: message })
        else {
          const result = await api.rest.issues.createComment({ ...target, issue_number: number, body: message })
          keepId = result.data.id
        }
      }
      await closeSuperseded(keepId)
    }
    if (waiting || stale) {
      await refresh(waiting ? holdStatus(scope) : "Awaiting fresh code review")
      return
    }
  }
  const review = process.env.REVIEW_JSON ? assessment.parse(JSON.parse(process.env.REVIEW_JSON)) : null
  const checked = new Set(review?.findings.map((f) => f.thread))
  const missing = data.outstanding.filter((o) => !checked.has(o.id))
  const state = await graph.invoke({ input, review })
  const code = state.outcome === "Review needed" ? "Review incomplete" : state.outcome
  const labels = {
    blocking: "issue (blocking):",
    needs_evidence: "question:",
    preference: "question (maintainer):",
    nit: "suggestion (non-blocking):",
    highlight: "note:",
    verified: "note:",
    fixed: "note:",
    justified: "note:",
  }
  const inlineComments: { path: string; line: number; side: "RIGHT"; body: string }[] = []
  const actions = new Set<string>()
  const highlights = new Set<string>()
  const verified = new Set<string>()
  for (const f of review?.findings ?? []) {
    const detail = f.detail.replace(/\s+/g, " ").trim()
    const body = `**${labels[f.status]}** ${detail}`
    if (f.status === "highlight") {
      highlights.add(detail)
      continue
    }
    const item = f.path ? `**${labels[f.status]}** \`${f.path}\` — ${detail}` : body
    if (["verified", "fixed", "justified"].includes(f.status)) {
      verified.add(item)
      continue
    }
    const existing = context.threads.some((t) =>
      !t.isResolved && !t.isOutdated && t.comments.nodes.some((c) =>
        c.path === f.path && c.line === f.line &&
        (c.body === body || c.body === f.detail) &&
        ["github-actions", "github-actions[bot]"].includes(c.author?.login || ""),
      ))
    if (existing) continue
    if (!f.thread && onRightSide(context.files.find((file) => file.path === f.path)?.patch || "", f.line)) {
      if (!inlineComments.some((c) => c.body === body && c.path === f.path && c.line === f.line))
        inlineComments.push({ path: f.path, line: f.line, side: "RIGHT", body })
    } else {
      actions.add(item)
    }
  }

  const metadata = [
    ...(scope ? ["Intake checked: `" + scope.head + "` · base `" + scope.base + "`"] : []),
    "Code assessment: " + code,
    "Reviewed commit: `" + input.sha + "` · base `" + context.base + "`",
  ]
  const message = [
    heading,
    "",
    "Status: " + liveStatus(code, true),
    "",
    "Current CI: " + input.ci,
    "",
    ...input.gaps,
    review?.summary.replace(/\s+/g, " ").trim(),
    "",
    ...Array.from(actions, (item) => "- " + item),
    ...missing.map((m) => m.text),
    "",
    ...(highlights.size ? ["**PR highlights**", "", ...Array.from(highlights, (h) => "- " + h), ""] : []),
    `<details><summary>Review details · ${verified.size} verified or resolved</summary>`,
    "",
    ...metadata,
  ].filter((s) => s !== undefined).join("\n")
  const checks = Array.from(verified, (item) => "- " + item).join("\n")
  let details = checks
  if (message.length + checks.length >= 64950 && checks) {
    console.log(checks)
    details = "See the workflow log for the full verification details."
  }
  const summaryBody = message + "\n\n" + details + "\n\n</details>"
  if (summaryBody.length > 65000) throw Error("Review exceeds GitHub comment length")
  if (!canPublish) {
    for (const c of inlineComments) console.log(`${c.path}:${c.line} ${c.body}`)
    await publishSummary(summaryBody)
    return
  }

  let event: "APPROVE" | "REQUEST_CHANGES" | "COMMENT" = "COMMENT"
  if (context.author !== "github-actions[bot]") {
    if (code === "Recommend merge") event = "APPROVE"
    if (code === "Changes requested") event = "REQUEST_CHANGES"
  }
  const latest = context.reviews.findLast(
    (r) => r.author === "github-actions[bot]" && r.body?.startsWith(verdictHeading + "\n"),
  )
  const states = { APPROVE: "APPROVED", REQUEST_CHANGES: "CHANGES_REQUESTED", COMMENT: "COMMENTED" }
  async function submit(event: keyof typeof states, verdict: string) {
    const mention = code === "Recommend merge" ? `@${target.owner}\n\n` : ""
    const body = `${verdictHeading}\n\n${mention}${verdict}\n\nReviewed base: \`${context.base}\``
    const repeated = latest?.state === states[event] && latest.commit === input.sha && latest.body === body
    if (repeated && !inlineComments.length) return
    if (!(await currentRevision())) return
    await api.rest.pulls.createReview({
      ...target,
      pull_number: number,
      commit_id: input.sha,
      event,
      body,
      comments: inlineComments,
    })
  }
  try {
    await submit(event, code + ".")
  } catch (err) {
    const approvalDisabled = err instanceof Error &&
      /not permitted to (?:create or )?approve pull requests/i.test(err.message)
    if (event !== "APPROVE" || !approvalDisabled) throw err
    await submit("COMMENT", "No code blockers found. GitHub Actions approval is disabled for this repository.")
  }
  await publishSummary(summaryBody)
  // A failed review or summary write leaves the durable retry outstanding.
  if (review && scope?.reviewDue && data.intake && await currentRevision()) {
    await api.rest.issues.updateComment({ ...target, comment_id: data.intake.id,
      body: intakeComment({ ...scope, reviewDue: false }, target.owner) })
  }
}
await run()

function onRightSide(patch: string, targetLine: number) {
  let right = 0
  for (const line of patch.split("\n")) {
    const hunk = /^@@ -\d+(?:,\d+)? \+(\d+)/.exec(line)
    if (hunk) right = Number(hunk[1])
    else if (right && (line.startsWith("+") || line.startsWith(" "))) {
      if (right++ === targetLine) return true
    }
  }
  return false
}
