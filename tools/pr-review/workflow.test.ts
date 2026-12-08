import { mkdtemp, mkdir, readFile, writeFile, rm } from "node:fs/promises"
import { tmpdir } from "node:os"
import { join } from "node:path"
import { test } from "node:test"
import assert from "node:assert/strict"
import { api, snapshot, ciStatus } from "./github.ts"
import { source } from "./source.ts"
import { prepare, prepareValidation, seal, load, type Plan, type Handoff } from "./runtime.ts"
import { readCursor, unhandled, type Reply } from "./replies.ts"
import { isIntakeComment, type ReplyDecision } from "./intake.ts"
import type { Assessment } from "./graph.ts"
import type { Trigger } from "./policy.ts"
import { notify } from "./notify.ts"

test("review lifecycle against simulated GitHub, without models or external writes", async t => {
  const originalDir = process.cwd()
  const scratch = await mkdtemp(join(tmpdir(), "review-lifecycle-"))
  const env = { ...process.env }
  const argv = [...process.argv]
  t.after(async () => {
    process.chdir(originalDir)
    for (const key of Object.keys(process.env)) if (!(key in env)) delete process.env[key]
    Object.assign(process.env, env)
    process.argv = argv
    await rm(scratch, { recursive: true, force: true })
  })
  process.chdir(scratch)
  process.env.GH_TOKEN = "fixture"
  process.env.GITHUB_OUTPUT = join(scratch, "outputs")
  process.argv[2] = "307"
  const owner = "HermannBjorgvin"
  let sequence = 0, attempt = 0, fetches = 0, writes = 0
  let head = "a".repeat(40), base = "b".repeat(40), author = "author", draft = false, closed = false
  let denyApproval = false, failSummary = false
  let resolutionFailure: "" | "forbidden" | "unexpected" = ""
  const deniedThreads = new Set<string>()
  type Comment = { id: number; node_id: string; user: { login: string }; body: string;
    created_at: string; updated_at: string; editor?: string }
  type Review = { id: number; node_id: string; user: { login: string }; body: string;
    commit_id: string; state: string; submitted_at: string }
  type Inline = { id: string; fullDatabaseId: string; body: string; author: { login: string; __typename?: string };
    pullRequestReview?: { body: string };
    path: string; line: number; createdAt: string; updatedAt: string; editor?: string }
  const comments: Comment[] = [], reviews: Review[] = []
  const threads: { id: string; isResolved: boolean; isOutdated: boolean;
    comments: { nodes: Inline[]; pageInfo: { hasNextPage: boolean } } }[] = []
  const time = () => new Date(Date.UTC(2026, 0, 1, 0, 0, ++sequence)).toISOString()
  const add = (body: string, login = "author") => {
    const at = time(), id = ++sequence
    const c: Comment = { id, node_id: `issue-${id}`, user: { login }, body, created_at: at, updated_at: at }
    comments.push(c)
    return c
  }
  const inline = (body: string, login = "author") => {
    const at = time(), id = String(++sequence)
    const c: Inline = { id: `inline-${id}`, fullDatabaseId: id, body,
      author: { login, __typename: login.endsWith("[bot]") ? "Bot" : "User" },
      pullRequestReview: { body: login === "github-actions[bot]" ? "Clawdmeter code review\n" : "" },
      path: "README.md", line: 1, createdAt: at, updatedAt: at }
    threads.push({ id: `thread-${id}`, isResolved: false, isOutdated: false, comments: { nodes: [c], pageInfo: { hasNextPage: false } } })
    return c
  }
  const actor = (login: string) => ({ __typename: login.endsWith("[bot]") ? "Bot" : "User",
    login: login.replace(/\[bot\]$/, "") })
  t.mock.method(source, "read", async () => {
    fetches++
    return { mergeBase: base, files: [{ path: "README.md", status: "added", patch: "@@ -0,0 +1 @@\n+doc", binary: false }] }
  })
  api.hook.wrap("request", async (_request, opts) => {
    const url = api.request.endpoint(opts).url
    let data: unknown
    if (url.endsWith("/graphql")) {
      if (String(opts.query).includes("mutation($id:ID!){resolveReviewThread")) {
        writes++
        const { id } = opts.variables as { id: string }
        if (resolutionFailure && deniedThreads.has(id)) {
          data = { data: { resolveReviewThread: null }, errors: [{
            type: resolutionFailure === "forbidden" ? "FORBIDDEN" : "INTERNAL",
            message: resolutionFailure === "forbidden" ? "Resource not accessible by integration" : "Unexpected resolution failure",
            path: ["resolveReviewThread"],
          }] }
        } else {
          const thread = threads.find(t => t.id === id)!
          thread.isResolved = true
          data = { data: { resolveReviewThread: { thread: { id, isResolved: true } } } }
        }
      } else if (String(opts.query).includes("CommentVersions")) {
        const ids = (opts.variables as { ids: string[] }).ids
        data = { data: { nodes: ids.map(id => {
          const c = comments.find(c => c.node_id === id)
          const r = reviews.find(r => r.node_id === id)
          const i = threads.flatMap(t => t.comments.nodes).find(c => c.id === id)
          if (c) return { id, body: c.body, author: actor(c.user.login), editor: c.editor ? actor(c.editor) : null,
            createdAt: c.created_at, lastEditedAt: c.editor ? c.updated_at : null }
          if (r) return { id, body: r.body, author: actor(r.user.login), editor: null, createdAt: r.submitted_at, lastEditedAt: null }
          if (i) return { id, body: i.body, author: actor(i.author.login), editor: i.editor ? actor(i.editor) : null,
            createdAt: i.createdAt, lastEditedAt: i.editor ? i.updatedAt : null }
          return null
        }) } }
      } else data = { data: { repository: { pullRequest: { reviewThreads: { nodes: structuredClone(threads), pageInfo: { hasNextPage: false } } } } } }
    } else if (opts.method !== "GET") {
      writes++
      if (String(opts.body).startsWith("## Clawdmeter PR review") && failSummary) {
        failSummary = false
        throw Error("Temporary summary write failure")
      }
      if (url.endsWith("/reviews")) {
        if (denyApproval && opts.event === "APPROVE") throw Error("GitHub Actions is not permitted to approve pull requests.")
        const id = ++sequence
        const r = { id, node_id: `review-${id}`, body: String(opts.body), user: { login: "github-actions[bot]" },
          state: ({ APPROVE: "APPROVED", REQUEST_CHANGES: "CHANGES_REQUESTED", COMMENT: "COMMENTED" })[String(opts.event)]!,
          commit_id: String(opts.commit_id), submitted_at: time() }
        reviews.push(r)
        for (const c of (opts.comments || []) as { body: string }[]) inline(c.body, "github-actions[bot]")
        data = r
      } else if (opts.method === "PATCH") {
        const c = comments.find(c => c.id === Number(url.split("/").at(-1)))!
        c.body = String(opts.body); c.editor = "github-actions[bot]"; c.updated_at = time()
        data = c
      } else data = add(String(opts.body), "github-actions[bot]")
    } else if (url.includes("/comments")) data = structuredClone(comments)
    else if (url.includes("/reviews")) data = structuredClone(reviews)
    else data = { state: closed ? "closed" : "open", draft, title: "Repair connection", body: "A cohesive repair.",
      head: { sha: head }, base: { sha: base }, user: { login: author } }
    return { url, status: 200, headers: {}, data } as never
  })
  const progress = { intent: "progress", feature: "none", split: "none" } as const
  const request = { ...progress, intent: "review" } as const
  const proposal = { feature: { decision: "proceed" }, split: { decision: "proceed" } }
  const outputs = async () => Object.fromEntries((await readFile(process.env.GITHUB_OUTPUT!, "utf8")).trim().split("\n")
    .map(line => [line.slice(0, line.indexOf("=")), line.slice(line.indexOf("=") + 1)]))
  const summary = () => comments.find(c => c.body.startsWith("## Clawdmeter PR review"))!
  const intake = () => comments.filter(c => isIntakeComment(c.body)).at(-1)!
  async function cycle(options: {
    trigger?: Trigger; answers?: (reply: Reply) => ReplyDecision; scope?: unknown; preview?: boolean;
    assessment?: (plan: Plan) => Assessment; during?: () => void; late?: (reply: Reply) => ReplyDecision; afterSeal?: () => void
  } = {}) {
    await writeFile(process.env.GITHUB_OUTPUT!, "")
    process.env.GITHUB_RUN_ID = String(++attempt)
    await prepare(307, options.trigger || "review")
    const plan = await load<Plan>(".review/plan.json")
    process.env.REPLY_JSON = JSON.stringify({ replies: plan.pendingReplies.map(r => ({ id: r.id, ...(options.answers?.(r) || progress) })) })
    await import(`./normalize.ts?${++attempt}`)
    const normalized = await outputs()
    if (normalized.review === "true") {
      process.env.INTAKE_JSON = JSON.stringify(options.scope || proposal)
      await import(`./gate.ts?${++attempt}`)
    }
    const gate = await outputs()
    process.env.REVIEW_JSON = gate.review === "true" ? JSON.stringify(options.assessment?.(plan) || {
      complete: true, summary: "Verified the repair.",
      findings: plan.snapshot.input.threads.map(thread => ({ thread, status: "verified", detail: "Concern verified.", path: "", line: 0 })),
    }) : ""
    options.during?.()
    await prepareValidation(307)
    const late = await load<{ replies: Reply[] }>(".review/late-replies.json")
    process.env.LATE_JSON = JSON.stringify({ replies: late.replies.map(r => ({ id: r.id, ...(options.late?.(r) || progress) })) })
    await seal()
    options.afterSeal?.()
    process.env.REVIEW_STAGE = options.preview ? "report" : "publish"
    await import(`./run.ts?${++attempt}`)
    return { plan, normalized, handoff: await load<Handoff>(".review/handoff.json") }
  }
  const reset = () => {
    comments.length = reviews.length = threads.length = 0
    head = "a".repeat(40); base = "b".repeat(40); author = "author"
    denyApproval = failSummary = draft = closed = false
    resolutionFailure = ""; deniedThreads.clear()
  }
  await t.test("preview has no writes; publication reuses code and repeated verdicts do not duplicate", async () => {
    const before = writes, fetched = fetches
    await cycle({ preview: true })
    assert.equal(writes, before)
    assert.equal(fetches - fetched, 1) // Neither late validation nor publication fetches Git.
    await cycle()
    assert.equal(reviews.length, 1)
    assert.equal(reviews[0].state, "APPROVED")
    assert.match(reviews[0].body, /@HermannBjorgvin/)
    await cycle()
    assert.equal(reviews.length, 1)
  })
  await t.test("maintainer decisions mention the owner without duplicating a repeated question", async () => {
    reset()
    const assessment = (plan: Plan): Assessment => ({
      complete: true, summary: "The maintainer must choose the audio scope.",
      findings: (plan.snapshot.input.threads.length ? plan.snapshot.input.threads : [""]).map(thread => ({
        thread, status: "preference", detail: "Apply the audio change to all boards or only this one?",
        path: "README.md", line: 1,
      })),
    })
    await cycle({ assessment })
    assert.equal(reviews.length, 1)
    assert.equal(reviews[0].state, "COMMENTED")
    assert.match(reviews[0].body, /@HermannBjorgvin\n\nMaintainer decision needed\./)
    assert.equal(threads.length, 1)
    await cycle({ assessment })
    assert.equal(reviews.length, 1)
    assert.equal(threads.length, 1)
    await cycle({ trigger: "ci" })
    assert.equal(reviews.length, 1)
    assert.match(summary().body, /Status: Maintainer decision needed/)
    assert.doesNotMatch(summary().body, /@HermannBjorgvin/)
  })
  for (const status of ["blocking", "needs_evidence"] as const) {
    await t.test(`${status} requests address the author once and notify for a changed question`, async () => {
      reset()
      let detail = "Please verify the board on battery power."
      const assessment = (plan: Plan): Assessment => ({
        complete: true, summary: "Author input needed.",
        findings: (plan.snapshot.input.threads.length ? plan.snapshot.input.threads : [""]).map(thread => ({
          thread, status, detail, path: "README.md", line: 1,
        })),
      })
      await cycle({ assessment })
      assert.equal(reviews[0].state, status === "blocking" ? "CHANGES_REQUESTED" : "COMMENTED")
      assert.match(reviews[0].body, /## Your input is needed\n\n@author,/)
      assert.ok(reviews[0].body.includes(detail))
      assert.ok(reviews[0].body.includes("Thanks for working through the feedback with us. Just reply here when you’re ready for a follow-up review."))
      assert.doesNotMatch(reviews[0].body, /@HermannBjorgvin/)
      assert.equal(threads.length, 1)
      assert.doesNotMatch(threads[0].comments.nodes[0].body, /@author/)
      await cycle({ assessment })
      await cycle({ trigger: "ci" })
      assert.equal(reviews.length, 1)
      assert.equal(threads.length, 1)
      assert.doesNotMatch(summary().body, /@author/)
      detail = "Please also verify the power button on battery."
      await cycle({ assessment })
      assert.equal(reviews.length, 2)
      assert.ok(reviews[1].body.includes(detail))
    })
  }
  await t.test("friendly and legacy intake questions accept replies without duplicating mentions", async () => {
    for (const legacy of [false, true]) {
      reset()
      const scope = { feature: { decision: "proceed" }, split: { decision: "ask", question: "Split display work?" } }
      await cycle({ scope })
      const question = intake()
      assert.match(question.body, /@author, Split display work\?/)
      if (legacy) question.body = question.body.replace("## A question before review", "## Clawdmeter PR intake")
      const body = question.body, updated = question.updated_at
      await cycle({ trigger: "ci" })
      assert.equal(intake().id, question.id)
      assert.equal(question.body, body)
      assert.equal(question.updated_at, updated)
      add("These belong together because they fix the same problem.")
      const { plan } = await cycle({ trigger: "comment", scope, answers: () => ({ ...request, split: "keep" }) })
      assert.equal(plan.pendingReplies.length, 1)
      assert.equal(reviews.at(-1)?.state, "APPROVED")
      assert.equal(intake().id, question.id)
      assert.match(intake().body, /^## Ready for code review/)
      assert.doesNotMatch(intake().body, /@author/)
      assert.equal((await snapshot(307)).context.priorIntake?.splitDecision, "keep")
    }
  })
  await t.test("missed owner approval and author's inline scope answer recover together on a push", async () => {
    reset()
    const scope = { feature: { decision: "ask", question: "Want notifications?" }, split: { decision: "ask", question: "Split the display work?" } }
    await cycle({ scope })
    assert.equal(reviews.length, 0)
    const approval = add("Approved.", owner)
    const keep = inline("Keep these together.")
    const { plan } = await cycle({ trigger: "sync", scope, answers: r => r.id === approval.node_id
      ? { ...request, feature: "accept" } : r.id === keep.id ? { ...request, split: "keep" } : progress })
    assert.equal(plan.pendingReplies.length, 2)
    assert.equal(reviews.at(-1)?.state, "APPROVED")
    assert.equal((await snapshot(307)).context.priorIntake?.reviewDue, false)
    const duplicate = await cycle({ trigger: "comment" })
    assert.equal(duplicate.plan.pendingReplies.length, 0)
    assert.equal(duplicate.normalized.review, "false")
  })
  await t.test("feature permission, combined decisions and edits preserve authenticated identities", async () => {
    reset()
    const scope = { feature: { decision: "ask", question: "Want notifications?" }, split: { decision: "ask", question: "Split display?" } }
    await cycle({ scope })
    add("Approved, keep together.")
    const both = { ...request, feature: "accept", split: "keep" } as const
    await cycle({ trigger: "comment", scope, answers: () => both })
    assert.equal(reviews.length, 0)
    const forged = add("Approved.", owner)
    forged.editor = "someone-else"
    await cycle({ trigger: "comment", scope, answers: () => both })
    assert.equal(reviews.length, 0)
    add("Approved, no split.", owner)
    await cycle({ trigger: "comment", scope, answers: () => both })
    assert.equal(reviews.at(-1)?.state, "APPROVED")
    const edit = add("Working on it.", owner)
    await cycle({ trigger: "comment" })
    edit.body = "Actually hold this feature."; edit.editor = owner; edit.updated_at = time()
    await cycle({ trigger: "comment", scope, answers: () => ({ ...request, feature: "defer" }) })
    assert.equal((await snapshot(307)).context.priorIntake?.featureDecision, "deferred")
  })
  await t.test("a generic review request retries but does not bypass an intake hold", async () => {
    reset()
    const scope = { feature: { decision: "ask", question: "Want notifications?" }, split: { decision: "proceed" } }
    await cycle({ scope })
    add("Please review again.")
    await cycle({ trigger: "comment", scope, answers: () => request })
    assert.equal(reviews.length, 0)
    assert.match(intake().body, /Want notifications/)
  })
  await t.test("late chatter is accepted, while changed code and substantive late replies notify", async () => {
    reset()
    await cycle({ during: () => add("I will check back tomorrow."), late: () => progress })
    assert.equal(reviews.length, 1)
    assert.equal(unhandled((await snapshot(307)).replies, readCursor(summary().body)).length, 0)
    const before = reviews.length
    await cycle({ during: () => { head = "c".repeat(40) } })
    assert.equal(reviews.length, before)
    assert.ok(comments.some(c => c.body.includes("head or base commit changed")))
    await cycle({ during: () => add("Actually, hold the feature.", owner), late: () => ({ ...request, feature: "defer" }) })
    assert.equal(reviews.length, before)
    assert.ok(comments.some(c => c.body.includes("New review input")))
    await cycle({ afterSeal: () => add("There is another crash to check.") })
    assert.equal(reviews.length, before)
    assert.ok(comments.some(c => c.body.includes("after validation")))
  })
  await t.test("incomplete reviews retain due state, notify once, and a plain request recovers", async () => {
    reset()
    const scope = { feature: { decision: "ask", question: "Want notifications?" }, split: { decision: "proceed" } }
    await cycle({ scope })
    add("Approved.", owner)
    await cycle({ trigger: "comment", scope, answers: () => ({ ...request, feature: "accept" }),
      assessment: () => ({ complete: false, summary: "Firmware coverage is incomplete.", findings: [] }) })
    assert.equal((await snapshot(307)).context.priorIntake?.reviewDue, true)
    assert.match(summary().body, /Status: Review incomplete/)
    assert.ok(comments.some(c => c.body.includes("@HermannBjorgvin") && c.body.includes("Firmware coverage")))
    const count = comments.length
    await notify(307, "Repeated notification")
    assert.equal(comments.length, count)
    add("Please review again.")
    await cycle({ trigger: "comment", scope, answers: r => r.login === owner ? { ...request, feature: "accept" } : request })
    assert.equal(reviews.at(-1)?.state, "APPROVED")
    assert.equal((await snapshot(307)).context.priorIntake?.reviewDue, false)
  })
  await t.test("publication failures do not acknowledge replies and explicit retries recover", async () => {
    reset()
    add("Please review again.")
    failSummary = true
    await assert.rejects(cycle({ trigger: "comment", answers: () => request }), /Temporary summary/)
    assert.equal(reviews.length, 1)
    assert.equal(comments.some(c => c.body.startsWith("## Clawdmeter PR review")), false)
    await cycle({ trigger: "comment", answers: () => request })
    assert.equal(reviews.length, 1)
    assert.ok(readCursor(summary().body))
  })
  await t.test("denied thread cleanup preserves publication, checkpoints and retry deduplication", async () => {
    reset()
    const scope = { feature: { decision: "ask", question: "Want notifications?" }, split: { decision: "proceed" } }
    await cycle({ scope })
    add("Approved.", owner)
    const legacy = inline("Earlier finding", "claude[bot]")
    inline("Our finding", "github-actions[bot]")
    inline("Human finding", "maintainer")
    deniedThreads.add(threads[0].id)
    resolutionFailure = "forbidden"
    const assessment = (plan: Plan): Assessment => ({ complete: true, summary: "All findings addressed.",
      findings: plan.snapshot.input.threads.map(thread => ({ thread, status: "fixed", detail: "Verified fix.", path: "", line: 0 })) })
    await cycle({ scope, answers: () => ({ ...request, feature: "accept" }), assessment })
    assert.equal(reviews.length, 1)
    assert.equal(reviews[0].state, "APPROVED")
    assert.deepEqual(threads.map(t => t.isResolved), [false, true, false])
    assert.match(summary().body, /Status: Recommend merge/)
    assert.match(summary().body, /Thread cleanup needs attention/)
    assert.ok(summary().body.includes(`#discussion_r${legacy.fullDatabaseId}`))
    const current = await snapshot(307)
    assert.equal(unhandled(current.replies, readCursor(current.previous)).length, 0)
    assert.equal(current.context.priorIntake?.reviewDue, false)
    resolutionFailure = ""
    await cycle({ assessment })
    assert.equal(reviews.length, 1)
    assert.deepEqual(threads.map(t => t.isResolved), [true, true, false])
    assert.doesNotMatch(summary().body, /Thread cleanup needs attention/)
  })
  await t.test("unexpected thread-resolution errors remain visible failures", async () => {
    reset()
    inline("Earlier finding", "claude[bot]")
    deniedThreads.add(threads[0].id)
    resolutionFailure = "unexpected"
    await assert.rejects(cycle({ assessment: plan => ({ complete: true, summary: "Verified.",
      findings: plan.snapshot.input.threads.map(thread => ({ thread, status: "fixed", detail: "Verified fix.", path: "", line: 0 })) }) }),
      /Unexpected resolution failure/)
    assert.equal(reviews.length, 1)
    assert.equal(summary(), undefined)
    assert.equal(threads[0].isResolved, false)
  })
  await t.test("missing historical findings cannot approve; denied approvals fall back to comments", async () => {
    reset()
    inline("Please verify reconnect.")
    await cycle({ assessment: () => ({ complete: true, summary: "Missing a thread.", findings: [] }) })
    assert.equal(reviews.at(-1)?.state, "COMMENTED")
    assert.match(summary().body, /Review incomplete/)
    denyApproval = true
    await cycle()
    assert.equal(reviews.at(-1)?.state, "COMMENTED")
    assert.match(reviews.at(-1)!.body, /approval is disabled/)
  })
  await t.test("pushes refresh an existing assessment without Opus and show it as historical", async () => {
    reset()
    await cycle()
    head = "d".repeat(40)
    const result = await cycle({ trigger: "sync" })
    assert.equal(result.normalized.review, "false")
    assert.equal(reviews.length, 1)
    assert.match(summary().body, /New revision awaiting review/)
    assert.match(summary().body, /<summary>Previous assessment<\/summary>/)
  })
  await t.test("owner authorship clears feature intake but does not clear a split", async () => {
    reset(); author = owner
    await cycle({ scope: { feature: { decision: "ask", question: "Want notifications?" }, split: { decision: "ask", question: "Split display?" } } })
    assert.equal(reviews.length, 0)
    assert.equal((await snapshot(307)).context.priorIntake?.featureDecision, "accepted")
    add("Keep together.", owner)
    await cycle({ trigger: "comment", answers: () => ({ ...request, split: "keep" }) })
    assert.equal(reviews.at(-1)?.state, "APPROVED")
  })
  await t.test("failure notification uses diagnostics, deduplicates, and survives missing or malformed artifacts", async () => {
    reset()
    process.env.PR_NUMBER = "307"
    process.env.RUNNER_TEMP = scratch
    const directory = join(scratch, "review-failure")
    await mkdir(directory)
    const path = join(directory, "failure.json")
    for (const diagnostic of [
      JSON.stringify({ version: 1, stage: "intake", category: "rate_limit", status: 429 }),
      "private-content", "",
    ]) {
      process.env.GITHUB_RUN_ID = String(++attempt)
      if (diagnostic) await writeFile(path, diagnostic)
      else await rm(path, { force: true })
      await import(`./notify-run.ts?${++attempt}`)
      const posted = comments.at(-1)!
      assert.match(posted.body, /@HermannBjorgvin/)
      assert.match(posted.body, /Well, this is embarrassing/)
      assert.match(posted.body, /Please review again/)
      assert.match(posted.body, /Workflow run/)
      assert.doesNotMatch(posted.body, /private-content/)
      assert.match(posted.body, diagnostic.startsWith("{") ? /Claude reported a rate limit/ : /no specific cause could be confirmed/)
      const count = comments.length
      await import(`./notify-run.ts?${++attempt}`)
      assert.equal(comments.length, count)
    }
    assert.equal(reviews.length, 0)
  })
})

test("CI remains separate and distinguishes approval gates", () => {
  assert.equal(ciStatus(["success", "action_required"]), "awaiting maintainer approval")
  assert.equal(ciStatus(["failure", "action_required"]), "failed")
  assert.equal(ciStatus([undefined, "success"]), "pending")
  assert.equal(ciStatus(["success"]), "passed")
  assert.equal(ciStatus([]), "inapplicable")
})
