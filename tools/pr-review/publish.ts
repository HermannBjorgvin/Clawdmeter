import { api, heading, target, verdictHeading } from "./github.ts"
import { graph } from "./graph.ts"
import { intakeComment, sameQuestion, waitingOn, type Intake } from "./intake.ts"
import { checkpoint, readCursor } from "./replies.ts"
import { resolvableThreads, resolutionDenied } from "./threads.ts"
import { notify } from "./notify.ts"
import type { Handoff } from "./runtime.ts"
import type { Snapshot } from "./freshness.ts"

export async function publish(handoff: Handoff, current: Snapshot, canPublish: boolean) {
  const { plan, review, reuse } = handoff
  let scope = handoff.scope
  const data = plan.snapshot
  const { context, previous } = data
  const input = { ...data.input, ci: current.input.ci }
  const number = data.number
  const prior = plan.prior
  const pending = prior && waitingOn(prior) !== "ready"
  async function currentRevision() {
    const { data: pr } = await api.rest.pulls.get({ ...target, pull_number: number })
    return pr.state === "open" && !pr.draft && pr.head.sha === input.sha && pr.base.sha === context.base
  }
  async function publishSummary(message: string) {
    // Incomplete reviews keep replies pending so an explicit retry can recover them.
    message = checkpoint(message, message.includes("Status: Review incomplete") ? [] : current.replies, readCursor(previous))
    if (message.length > 65000) throw Error("Review summary exceeds GitHub comment length")
    console.log(message)
    if (!canPublish || message === previous || !(await currentRevision())) return
    if (data.summary) await api.rest.issues.updateComment({ ...target, comment_id: data.summary.id, body: message })
    else await api.rest.issues.createComment({ ...target, issue_number: number, body: message })
  }
  function liveStatus(code: string, same: boolean) { return same ? code : "New revision awaiting review" }
  const refresh = async (status?: string) => {
    const code = /^Code assessment: (.+)$/m.exec(previous)?.[1] || "Awaiting code review"
    const same = previous.includes(`\nReviewed commit: \`${input.sha}\` · base \`${context.base}\`\n`)
    const state = status || liveStatus(code, same)
    if (!previous) {
      await publishSummary([heading, "", "Status: " + state, "", "Current CI: " + input.ci].join("\n"))
      return
    }
    let message = previous.replace(/^Status: .*$/m, "Status: " + state).replace(/^Current CI: .*$/m, "Current CI: " + input.ci)
    if (!same && previous.includes("Reviewed commit:") && !previous.includes("<!-- review-stale -->")) {
      const historical = previous.replace(/\n<!-- review-replies-v1 [A-Za-z0-9+/=]+ -->$/, "")
      message = [heading, "", "Status: " + state, "", "Current CI: " + input.ci, "",
        "The code has changed since the assessment below.", "", "<!-- review-stale -->",
        "<details><summary>Previous assessment</summary>", "", historical, "", "</details>"].join("\n")
    }
    await publishSummary(message)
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
      const question = (old.body || "").split("\n<!-- intake-v1 ")[0].replace(/^## [^\n]+\n+/, "").trim()
      const archived = `## Previous Clawdmeter PR intake\n\n${question}\n\n**Superseded.** [Current intake question](#issuecomment-${keepId})`
      if (await currentRevision()) await api.rest.issues.updateComment({ ...target, comment_id: old.id, body: archived })
    }
  }
  if (reuse || (!scope && pending)) {
    if (pending && !canPublish) console.log(intakeComment(prior, target.owner, context.author).split("\n<!--")[0])
    await closeSuperseded(data.intake?.id)
    await refresh(pending ? holdStatus(prior) : prior?.reviewDue ? "Awaiting fresh code review" : undefined)
    return
  }
  if (scope) {
    if (scope.head !== input.sha || scope.base !== context.base) throw Error("Intake evaluated a different revision")
    const waiting = waitingOn(scope) !== "ready"
    scope.reviewDue = !waiting && !!data.intake
    if (waiting || data.intake) {
      const message = intakeComment(scope, target.owner, context.author)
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
    if (waiting) {
      await refresh(waiting ? holdStatus(scope) : "Awaiting fresh code review")
      return
    }
  }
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
    const authorNeeded = code === "Contributor follow-up" || code === "Changes requested"
    const mention = authorNeeded ? `@${context.author}`
      : code === "Recommend merge" || code === "Maintainer decision needed" ? `@${target.owner}\n\n` : ""
    const requests = [...new Set((review?.findings ?? [])
      .filter(f => f.status === "blocking" || f.status === "needs_evidence")
      .map(f => (f.path ? `\`${f.path}\` — ` : "") + f.detail.replace(/\s+/g, " ").trim()))].sort()
    const introduction = authorNeeded
      ? `## Your input is needed\n\n${mention}, the code review is complete. ` +
        (code === "Changes requested" ? "Please address the following before we can recommend merging:" : "Please answer the following before we can recommend merging:") +
        "\n\n" + requests.map(r => "- " + r).join("\n") +
        "\n\nReply in this conversation or the review threads. When your updates are ready, you can ask for another review in plain language."
      : mention + verdict
    const body = `${verdictHeading}\n\n${introduction}\n\nReviewed base: \`${context.base}\``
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
  const unresolved: string[] = []
  if (review && code !== "Review incomplete") {
    for (const id of resolvableThreads(current, review)) {
      if (!(await currentRevision())) break
      try {
        await api.graphql(`mutation($id:ID!){resolveReviewThread(input:{threadId:$id}){thread{id isResolved}}}`, { id })
      } catch (error) {
        if (!resolutionDenied(error)) throw error
        const root = current.context.threads.find(t => t.id === id)!.comments.nodes[0]
        const anchor = /^\d+$/.test(root.fullDatabaseId) ? `#discussion_r${root.fullDatabaseId}` : ""
        unresolved.push(`- [Review thread](https://github.com/${target.owner}/${target.repo}/pull/${number}${anchor})`)
        console.warn(`::warning::GitHub denied permission to resolve review thread ${id}; continuing publication.`)
      }
    }
  }
  const cleanup = unresolved.length ? "\n\n**Thread cleanup needs attention**\n\n" +
    "These findings are addressed, but GitHub denied permission to close their threads. They remain open:\n\n" +
    unresolved.join("\n") : ""
  await publishSummary(summaryBody + cleanup)
  if (code === "Review incomplete") await notify(number,
    "The assessment is incomplete. " + (review?.summary || "The reviewer did not return a complete assessment."))
  // A failed review or summary write leaves the durable retry outstanding.
  if (review && code !== "Review incomplete" && scope?.reviewDue && data.intake && await currentRevision()) {
    await api.rest.issues.updateComment({ ...target, comment_id: data.intake.id,
      body: intakeComment({ ...scope, reviewDue: false }, target.owner, context.author) })
  }
}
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
