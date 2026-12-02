import { mkdtemp, readFile, writeFile, rm } from "node:fs/promises"
import { tmpdir } from "node:os"
import { join } from "node:path"
import { test } from "node:test"
import assert from "node:assert/strict"
import { inPilot, plan } from "./policy.ts"
import { api, ciStatus, snapshot } from "./github.ts"
import { source } from "./source.ts"
import { type ReplyDecision } from "./intake.ts"

test("publish, replay, reply and superseded publication against a simulated GitHub API", async (t) => {
  const calls: string[] = []
  const saved: { id: number; user: { login: string }; body: string; created_at?: string; updated_at?: string }[] = []
  const events: string[] = []
  const inline: unknown[] = []
  let denyApproval = false
  let failSummary = false
  let base = "b".repeat(40)
  const editors = new Map<number, string>()
  let head = "a".repeat(40)
  let prAuthor = "author"
  t.mock.method(source, "read", async () => ({ mergeBase: base, files: [
    { path: "README.md", status: "added", patch: "@@ -0,0 +1 @@\n+doc", binary: false },
  ] }))
  const reviews: { id: number; state: string; body: string; commit_id?: string; user: { login: string } }[] = []
  let unrelatedAffirmation = false
  let threadBody = "I kept the two parts together."
  process.env.GH_TOKEN = "fixture"
  process.argv[2] = "307"
  api.hook.wrap("request", async (_request, opts) => {
    const url = api.request.endpoint(opts).url
    let data: unknown
    if (opts.method === "POST" && url.endsWith("/graphql") && String(opts.query).includes("CommentVersions")) {
      const ids = (opts.variables as { ids: string[] }).ids
      const nodes = ids.map((nodeId) => {
        const c = saved.find((c) => "issue-" + c.id === nodeId)
        if (nodeId === "inline-affirmation" && unrelatedAffirmation) return { id: nodeId,
          author: { __typename: "User", login: "HermannBjorgvin" }, body: "Yes, all of it.",
          editor: null, createdAt: "2026-01-04T00:00:00Z", lastEditedAt: null }
        if (!c) return null
        const actor = (login: string) => login === "github-actions[bot]"
          ? { __typename: "Bot", login: "github-actions" } : { __typename: "User", login }
        return { id: nodeId, author: actor(c.user.login), body: c.body, createdAt: c.created_at || c.updated_at,
          editor: editors.has(c.id) ? actor(editors.get(c.id)!) : null,
          lastEditedAt: editors.has(c.id) ? c.updated_at || c.created_at : null }
      })
      data = { data: { nodes } }
    } else if (opts.method === "POST" && url.endsWith("/graphql")) {
      data = {
        data: {
          repository: {
            pullRequest: {
              reviewThreads: {
                pageInfo: { hasNextPage: false },
                nodes: [
                  {
                    id: "thread",
                    comments: {
                      pageInfo: { hasNextPage: false },
                      nodes: [
                        ...(unrelatedAffirmation ? [
                          { id: "inline-root", fullDatabaseId: "800", body: "Should I move all this documentation?", path: "README.md", author: { login: "author" } },
                          { id: "inline-affirmation", fullDatabaseId: "801", body: "Yes, all of it.", path: "README.md", author: { login: "HermannBjorgvin" }, updatedAt: "2026-01-04T00:00:00Z" },
                        ] : []),
                        { body: threadBody, fullDatabaseId: "4306343315", author: { login: "author" } },
                      ],
                    },
                  },
                ],
              },
            },
          },
        },
      }
    } else if (opts.method !== "GET") {
      calls.push(opts.method + " " + url)
      if (failSummary && String(opts.body).startsWith("## Clawdmeter PR review")) {
        failSummary = false
        throw Error("Temporary summary write failure")
      }
      if (url.endsWith("/reviews")) {
        if (denyApproval && opts.event === "APPROVE")
          throw Error("GitHub Actions is not permitted to approve pull requests.")
        events.push(String(opts.event))
        if (Array.isArray(opts.comments)) inline.push(...opts.comments)
        reviews.push({
          id: reviews.length + 1,
          state: ({ APPROVE: "APPROVED", REQUEST_CHANGES: "CHANGES_REQUESTED", COMMENT: "COMMENTED" })[String(opts.event)]!,
          commit_id: String(opts.commit_id),
          body: String(opts.body),
          user: { login: "github-actions[bot]" },
        })
      }
      if (opts.method === "PATCH" && url.includes("/comments/"))
        saved.find((c) => c.id === Number(url.split("/").at(-1)))!.body = String(opts.body)
      else if (url.endsWith("/comments"))
        saved.push({ id: saved.length + 1, user: { login: "github-actions[bot]" }, body: String(opts.body), created_at: "2026-01-01T00:00:00Z" })
      data = { id: saved.at(-1)?.id }
    } else if (url.includes("/comments")) data = saved.map(c => ({ ...c, node_id: "issue-" + c.id }))
    else if (url.includes("/reviews")) data = reviews
    else
      data = {
        state: "open",
        draft: false,
        changed_files: 1,
        head: { sha: head },
        base: { sha: base },
        user: { login: prAuthor },
      }
    return { url, status: 200, headers: {}, data } as never
  })
  const key = (await snapshot(307)).key
  const clearGate = () => JSON.stringify({ head, base, feature: "", split: "", featureDecision: "open", splitDecision: "open" })
  process.env.REVIEW_GATE = clearGate()
  process.env.REVIEW_STAGE = "publish"
  process.env.REVIEW_KEY = key
  process.env.REVIEW_JSON = JSON.stringify({
    summary: "Coupled changes verified",
    complete: true,
    findings: [
      {
        thread: "thread",
        status: "justified",
        detail: "Both changes use the same setting",
        path: "",
        line: 0,
      },
      {
        thread: "",
        status: "highlight",
        detail: "The battery build adds CI time.",
        path: "README.md",
        line: 1,
      },
    ],
  })
  const cleanReview = JSON.parse(process.env.REVIEW_JSON)
  const suggestion = {
    status: "nit", detail: "Document the toggle.", thread: "", path: "README.md", line: 1,
  }
  process.env.REVIEW_JSON = JSON.stringify({ ...cleanReview, findings: [...cleanReview.findings, suggestion] })
  process.env.REVIEW_STAGE = "report"
  await import("./run.ts?preview" as string)
  assert.equal(calls.length, 0)
  process.env.REVIEW_STAGE = "publish"
  await import("./run.ts?first" as string)
  assert.deepEqual(inline, [{
    body: "**suggestion (non-blocking):** Document the toggle.", line: 1, path: "README.md", side: "RIGHT",
  }])
  assert.doesNotMatch(saved[0].body, /Document the toggle/)
  const visible = saved[0].body.split("<details>")[0]
  assert.match(visible, /\*\*PR highlights\*\*\n\n- The battery build adds CI time\./)
  assert.deepEqual((await snapshot(307)).outstanding, [])
  process.env.REVIEW_JSON = JSON.stringify(cleanReview)
  assert.deepEqual(events, ["APPROVE"])
  assert.match(reviews.at(-1)!.body, /@HermannBjorgvin\n\nRecommend merge\./)
  process.env.REVIEW_KEY = (await snapshot(307)).key
  await import("./run.ts?repeat" as string)
  assert.deepEqual(events, ["APPROVE"])
  assert.match(saved[0].body, /Recommend merge/)
  assert.doesNotMatch(saved[0].body, /<!--/)
  const reviewed = saved[0].body
  delete process.env.REVIEW_JSON
  head = "c".repeat(40)
  process.env.REVIEW_GATE = clearGate()
  for (const trigger of ["sync", "ci", "sweep"] as const) {
    process.env.REVIEW_TRIGGER = trigger
    process.env.REVIEW_KEY = (await snapshot(307)).key
    assert.equal(plan(trigger, reviewed, ""), "refresh")
    await import(("./run.ts?" + trigger) as string)
    assert.match(saved[0].body, /New revision awaiting review/)
    assert.match(saved[0].body, /Reviewed commit: `aaa/)
  }
  saved.push({ id: 2, user: { login: "author" }, body: "Everything should work now; tested on Mac." })
  process.env.REVIEW_TRIGGER = "comment"
  process.env.COMMENT_ID = "2"
  process.env.REVIEW_KEY = (await snapshot(307)).key
  const finding = { thread: "thread", status: "fixed", detail: "Verified", path: "", line: 0 }
  process.env.REVIEW_JSON = JSON.stringify({
    summary: "One issue remains",
    complete: true,
    findings: [finding, { ...finding, thread: "", status: "blocking", detail: "Reconnect hangs" }],
  })
  await import("./run.ts?followup" as string)
  assert.equal(events.at(-1), "REQUEST_CHANGES")
  assert.doesNotMatch(reviews.at(-1)!.body, /@HermannBjorgvin/)
  assert.match(saved[0].body, /issue \(blocking\):/)
  process.env.REVIEW_TRIGGER = "review"
  process.env.REVIEW_KEY = (await snapshot(307)).key
  process.env.REVIEW_JSON = JSON.stringify({
    summary: "Checked thread",
    complete: true,
    findings: [finding],
  })
  await import("./run.ts?omitted" as string)
  assert.match(saved[0].body, /Review incomplete/)
  assert.match(saved[0].body, /Reconnect hangs/)
  assert.equal(events.at(-1), "COMMENT")
  process.env.REVIEW_JSON = JSON.stringify({
    summary: "Reconnect is fixed", complete: true,
    findings: [finding, { ...finding, thread: "previous-1", detail: "Reconnect verified" }],
  })
  process.env.REVIEW_KEY = (await snapshot(307)).key
  await import("./run.ts?resolved" as string)
  assert.equal(events.at(-1), "APPROVE")
  head = "d".repeat(40)
  process.env.REVIEW_GATE = clearGate()
  denyApproval = true
  process.env.REVIEW_KEY = (await snapshot(307)).key
  await import("./run.ts?permission" as string)
  assert.equal(events.at(-1), "COMMENT")
  assert.match(reviews.at(-1)!.body, /approval is disabled/)
  process.env.REVIEW_TRIGGER = "comment"
  process.env.COMMENT_KIND = "inline"
  process.env.COMMENT_ID = "4306343315"
  process.env.REVIEW_JSON = JSON.stringify({
    summary: "Handled inline reply",
    complete: false,
    findings: [finding],
  })
  process.env.REVIEW_KEY = (await snapshot(307)).key
  await import("./run.ts?largeId" as string)
  assert.match(saved[0].body, /Handled inline reply/)
  reviews.push({ id: 99, state: "CHANGES_REQUESTED", body: "", user: { login: "maintainer" } })
  process.env.COMMENT_KIND = "review"
  process.env.COMMENT_ID = "99"
  process.env.REVIEW_KEY = (await snapshot(307)).key
  process.env.REVIEW_JSON = JSON.stringify({
    summary: "Check formal review",
    complete: false,
    findings: [finding],
  })
  await import("./run.ts?emptyReview" as string)
  assert.match(saved[0].body, /Check formal review/)
  const writes = calls.length
  threadBody = "Request changed"
  await import("./run.ts?stale" as string)
  assert.equal(writes, calls.length)

  // Walk through plan → model fixtures → gate → publish using the real entry points.
  const originalDir = process.cwd()
  const scratch = await mkdtemp(join(tmpdir(), "review-intake-"))
  let attempt = 0
  async function stage(name: string) {
    process.env.REVIEW_STAGE = name
    await import(("./run.ts?intake-" + ++attempt) as string)
  }
  async function outputs() {
    return Object.fromEntries((await readFile(process.env.GITHUB_OUTPUT!, "utf8")).trim().split("\n").map(
      (line) => [line.slice(0, line.indexOf("=")), line.slice(line.indexOf("=") + 1)],
    ))
  }
  async function cycle(reply?: { login: string; body: string } & Partial<ReplyDecision>, trigger = "review", duringReview?: () => void) {
    process.env.REVIEW_TRIGGER = reply ? "comment" : trigger
    process.env.COMMENT_KIND = "issue"
    process.env.COMMENT_ID = "0"
    if (reply) {
      const id = saved.length + 1
      saved.push({ id, user: { login: reply.login }, body: reply.body, updated_at: "2026-01-02T00:00:00Z" })
      process.env.COMMENT_ID = String(id)
    }
    await writeFile(process.env.GITHUB_OUTPUT!, "")
    await stage("plan")
    const plan = await outputs()
    process.env.REVIEW_KEY = plan.key
    delete process.env.REVIEW_GATE
    delete process.env.REVIEW_JSON
    if (plan.needed === "true") {
      process.env.REPLY_JSON = JSON.stringify({
        intent: reply?.intent ?? "review", feature: reply?.feature ?? "none", split: reply?.split ?? "none",
      })
      await import(("./gate.ts?" + ++attempt) as string)
      const gate = await outputs()
      if (gate.state) process.env.REVIEW_GATE = gate.state
      if (gate.review === "true") process.env.REVIEW_JSON = JSON.stringify(cleanReview)
    }
    process.env.REVIEW_REUSE = String(reply?.intent === "progress")
    duringReview?.()
    await stage("publish")
    return plan
  }
  try {
    process.chdir(scratch)
    process.env.GITHUB_OUTPUT = join(scratch, "outputs")
    saved.length = reviews.length = events.length = 0
    denyApproval = false
    const split = "Would you split out display geometry so it can land separately?"
    process.env.INTAKE_JSON = JSON.stringify({ feature: { decision: "proceed" }, split: { decision: "ask", question: split } })
    const previewKey = (await snapshot(307)).key
    saved.push({ id: 1, user: { login: "github-actions[bot]" }, body: "Thanks for opening this pull request. See #122." })
    assert.equal((await snapshot(307)).key, previewKey)
    await cycle()
    assert.match(saved[1].body, /split out display geometry/)
    assert.equal((await cycle(undefined, "sweep")).needed, "false")
    assert.equal((await cycle({ login: "author", body: "Thanks!", intent: "progress" })).needed, "false")
    await cycle({ login: "other", body: "Keep these together.", intent: "review", split: "keep" })
    assert.equal(events.length, 0)
    await cycle({ login: "author", body: "I'd like to keep these together.", intent: "review", split: "keep" })
    assert.deepEqual(events, ["APPROVE"])

    head = "e".repeat(40)
    process.env.INTAKE_JSON = JSON.stringify({ feature: { decision: "ask", question: "Do you want reconnect notifications?" }, split: { decision: "ask", question: split } })
    await cycle()
    const questions = () => saved.filter((c) => c.body.startsWith("## Clawdmeter PR intake"))
    const count = questions().length
    await cycle({ login: "author", body: "I want notifications.", intent: "review", feature: "accept" })
    await cycle({ login: "HermannBjorgvin", body: "Please review.", intent: "review" })
    await cycle({ login: "HermannBjorgvin", body: "Leave this out for now.", intent: "review", feature: "defer" })
    assert.equal(events.length, 1)
    assert.equal(questions().length, count)
    assert.match(questions().at(-1)!.body, /on hold/)
    await cycle({ login: "HermannBjorgvin", body: "Yes, I want the notifications.", intent: "review", feature: "accept" })
    assert.equal(events.length, 2) // Author's split decision still applies to the unchanged scope.

    // A base-only retarget changes the diff. Revisit both gates, including accepted questions.
    base = "f".repeat(40)
    assert.equal((await cycle()).classify, "true")
    const owner = "HermannBjorgvin"
    const accept = { login: owner, body: "Yes to notifications.", intent: "review", feature: "accept" } as const
    const keep = { login: "author", body: "Please keep these together.", intent: "review", split: "keep" } as const
    const featureQuestion = questions().at(-1)!
    editors.set(saved.length + 1, "someone-else")
    await cycle(accept)
    assert.equal(events.length, 2)
    assert.match(featureQuestion.body, /@HermannBjorgvin/)

    await cycle(accept)
    assert.match(featureQuestion.body, /superseded|answered/i)
    assert.match(questions().at(-1)!.body, /split out display geometry/)
    assert.match(saved.find(c => c.body.startsWith("## Clawdmeter PR review"))!.body, /Status: Waiting for the author's scope/)
    assert.equal(events.length, 2)

    // A teammate comments during Opus. Keep the verified answer but discard the stale verdict.
    await cycle(keep, "comment", () => saved.push({ id: saved.length + 1,
      user: { login: "teammate" }, body: "There is another edge case to check." }))
    assert.equal(events.length, 2)
    assert.equal((await snapshot(307)).context.priorIntake?.reviewDue, true)
    failSummary = true
    await assert.rejects(cycle(undefined, "sweep"), /Temporary summary write failure/)
    assert.equal((await snapshot(307)).context.priorIntake?.reviewDue, true)
    await cycle(undefined, "sweep")
    assert.equal(events.length, 3)
    assert.equal((await snapshot(307)).context.priorIntake?.reviewDue, false)

    // A human edit invalidates both mutable bot shortcuts, even if their body still parses.
    editors.set(questions().at(-1)!.id, "someone-else")
    const summary = saved.find(c => c.body.startsWith("## Clawdmeter PR review"))!
    editors.set(summary.id, "someone-else")
    const edited = await snapshot(307)
    assert.equal(edited.context.priorIntake, undefined)
    assert.equal(edited.previous, "")
    const featureRun = await cycle()
    assert.equal(featureRun.classify, "true")
    assert.equal(events.length, 3)

    // The owner changes their answer while the review is running. The earlier acceptance
    // cannot advance the question, and Haiku sees the current, verified conversation on retry.
    await cycle(accept, "comment", () => saved.push({ id: saved.length + 1,
      user: { login: owner }, body: "Actually, hold this feature.", updated_at: "2026-01-03T00:00:00Z" }))
    assert.equal(events.length, 3)
    assert.equal((await snapshot(307)).context.priorIntake?.featureDecision, "open")
    await cycle({ login: owner, body: "Still on hold.", intent: "review", feature: "defer" })
    const replies = JSON.parse(await readFile(".review/replies.json", "utf8")).decisionReplies
    assert.ok(replies.some((r: {body: string}) => r.body === "Actually, hold this feature."))
    assert.equal((await snapshot(307)).context.priorIntake?.featureDecision, "deferred")
    unrelatedAffirmation = true
    await cycle({ login: owner, body: "Checking the docs.", intent: "progress" })
    const history = JSON.parse(await readFile(".review/replies.json", "utf8")).decisionReplies
    assert.deepEqual(history.find((r: {id: string}) => r.id === "inline-affirmation").origin,
      { kind: "inline", thread: "thread", path: "README.md", root: "Should I move all this documentation?" })
    assert.equal((await snapshot(307)).context.priorIntake?.featureDecision, "deferred")
    assert.equal(events.length, 3)
    // The PR author's verified identity satisfies only the feature gate, even if
    // the model redundantly asks for approval. Being the owner does not waive a split.
    saved.length = reviews.length = events.length = 0
    editors.clear()
    unrelatedAffirmation = false
    prAuthor = owner.toLowerCase()
    head = "9".repeat(40)
    process.env.INTAKE_JSON = JSON.stringify({
      feature: { decision: "ask", question: "Do you want live sessions?" }, split: { decision: "proceed" },
    })
    await cycle()
    assert.deepEqual(events, ["APPROVE"])
    assert.equal(questions().length, 0)
    assert.equal(JSON.parse(await readFile(".review/input.json", "utf8")).ownerAuthored, true)
    assert.equal(JSON.parse(process.env.REVIEW_GATE!).featureDecision, "accepted")

    head = "8".repeat(40)
    process.env.INTAKE_JSON = JSON.stringify({
      feature: { decision: "ask", question: "Do you want live sessions?" }, split: { decision: "ask", question: split },
    })
    await cycle()
    assert.equal(events.length, 1)
    assert.match(questions().at(-1)!.body, /split out display geometry/)
    await cycle({ login: owner, body: "Keep these together.", intent: "review", split: "keep" })
    assert.deepEqual(events, ["APPROVE", "APPROVE"])

    // External PR: the owner's combined reply clears both gates in one cycle.
    saved.length = reviews.length = events.length = 0
    prAuthor = "author"
    head = "7".repeat(40)
    await cycle()
    assert.equal(events.length, 0)
    const questionCount = questions().length
    await cycle({ login: owner, body: "Yeah approved. OK to ship together as well no need to split.",
      intent: "review", feature: "accept", split: "keep" })
    assert.deepEqual(events, ["APPROVE"])
    assert.equal(questions().length, questionCount)
    assert.equal((await snapshot(307)).context.priorIntake?.splitDecision, "keep")

    // The owner can also answer a separately posted split question. Keep history
    // authenticated and scoped to that actor, even when both decision-makers replied.
    saved.length = reviews.length = events.length = 0
    base = "6".repeat(40)
    await cycle()
    await cycle({ login: owner, body: "Approved.", intent: "review", feature: "accept" })
    assert.equal(events.length, 0)
    assert.match(questions().at(-1)!.body, /split out display geometry/)
    await cycle({ login: "author", body: "I'll split it.", intent: "review", split: "split" })
    assert.equal(events.length, 0)
    editors.set(saved.length + 1, "someone-else")
    await cycle({ login: owner, body: "No need to split.", intent: "review", split: "keep" })
    assert.equal(events.length, 0)
    await cycle({ login: owner.toLowerCase(), body: "No need to split.", intent: "review", split: "keep" })
    assert.deepEqual(events, ["APPROVE"])
    const splitHistory = JSON.parse(await readFile(".review/replies.json", "utf8")).decisionReplies
    assert.ok(splitHistory.some((r: { body: string }) => r.body === "No need to split."))
    assert.ok(splitHistory.every((r: { login: string }) => r.login.toLowerCase() === owner.toLowerCase()))
  } finally {
    process.chdir(originalDir)
    await rm(scratch, { recursive: true, force: true })
  }

})
test("pilot opt-in matches whole PR numbers", () => {
  assert.equal(inPilot(28, ""), false)
  assert.equal(inPilot(28, "286, 307"), false)
  assert.equal(inPilot(307, "286, 307"), true)
})
test("comments are triaged and a first scheduled review is distinct from a push", () => {
  assert.equal(plan("comment", "previous", "Thanks!"), "refresh")
  assert.equal(plan("comment", "previous", "Can we keep these features together?"), "triage")
  assert.equal(plan("sweep", "", ""), "review")
  assert.equal(plan("sync", "", ""), "refresh")
  assert.equal(plan("ci", "", ""), "refresh")
})

test("CI distinguishes an approval gate from failed or running checks", () => {
  assert.equal(ciStatus(["success", "action_required"]), "awaiting maintainer approval")
  assert.equal(ciStatus(["failure", "action_required"]), "failed")
  assert.equal(ciStatus([undefined, "success"]), "pending")
  assert.equal(ciStatus(["success"]), "passed")
  assert.equal(ciStatus([]), "inapplicable")
})
