import { writeFile, mkdir, appendFile } from "node:fs/promises"
import { assessment, graph, reviewOutputSchema } from "./graph.ts"
import { api, heading, snapshot, target, verdictHeading } from "./github.ts"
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
const route = changeRequested ? "review" : plan(trigger, previous, body)
const needed = input.active && !input.gaps.length && route !== "refresh"
const canPublish = stage === "publish" && input.active

function liveStatus(code: string, revisionMatches: boolean) {
  if (!revisionMatches) return "New revision awaiting review"
  if (input.gaps.length) return "Review incomplete"
  if (code !== "Recommend merge") return code
  if (input.ci === "awaiting maintainer approval") return "Waiting for maintainer to approve CI"
  if (input.ci === "pending") return "Waiting for CI"
  if (input.ci === "failed") return "Contributor follow-up"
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
    console.log({ pr: number, head: input.sha, ci: input.ci, route, gaps: input.gaps })
    return
  }
  if (stage === "plan") {
    await appendFile(
      process.env.GITHUB_OUTPUT!,
      `key=${data.key}\nactive=${input.active}\nneeded=${needed}\ntriage=${needed && route === "triage"}\n`,
    )
    if (!needed) return
    await mkdir(".review", { recursive: true })
    if (route === "triage")
      await writeFile(
        ".review/replies.json",
        JSON.stringify(
          {
            title: context.title,
            previous,
            ci: input.ci,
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
      "schema=" + JSON.stringify(reviewOutputSchema) + "\n",
    )
    const { files, ...rest } = context
    for (const [i, file] of files.entries())
      await writeFile(".review/patch-" + i + ".txt", file.patch || "(No text patch)")
    await writeFile(
      ".review/input.json",
      JSON.stringify(
        { ...rest, files: files.map(({ patch, ...f }, i) => ({ ...f, source: "patch-" + i + ".txt" })) },
        null,
        2,
      ),
    )
    return
  }
  if (!["report", "publish"].includes(stage)) throw Error("Unknown review stage")
  if (process.env.REVIEW_KEY !== data.key || !input.active) {
    console.log("PR changed or inactive. Discarding result.")
    return
  }
  if (route === "refresh" || process.env.REVIEW_REUSE === "true") {
    if (!previous) return
    const code = /^Code assessment: (.+)$/m.exec(previous)?.[1] || "Review incomplete"
    const same = previous.includes(
      "\nReviewed commit: `" + input.sha + "` · base `" + context.base + "`\n",
    )
    await publishSummary(
      previous
        .replace(/^Status: .*$/m, "Status: " + liveStatus(code, same))
        .replace(/^Current CI: .*$/m, "Current CI: " + input.ci),
    )
    return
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
    const body = `${verdictHeading}\n\n${verdict}\n\nReviewed base: \`${context.base}\``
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
