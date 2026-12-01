import { test } from "node:test"
import assert from "node:assert/strict"
import { inPilot, plan } from "./policy.ts"
import { api, ciStatus, snapshot } from "./github.ts"

test("publish, replay, reply and superseded publication against a simulated GitHub API", async () => {
  const calls: string[] = []
  const saved: { id: number; user: { login: string }; body: string }[] = []
  const events: string[] = []
  const inline: unknown[] = []
  let denyApproval = false
  let head = "a".repeat(40)
  const reviews: { id: number; state: string; body: string; commit_id?: string; user: { login: string } }[] = []
  let threadBody = "I kept the two parts together."
  process.env.GH_TOKEN = "fixture"
  process.argv[2] = "307"
  api.hook.wrap("request", async (_request, opts) => {
    const url = api.request.endpoint(opts).url
    let data: unknown
    if (opts.method === "POST" && url.endsWith("/graphql")) {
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
      if (opts.method === "PATCH" && url.endsWith("/comments/1")) saved[0].body = String(opts.body)
      else if (url.endsWith("/comments"))
        saved.push({ id: 1, user: { login: "github-actions[bot]" }, body: String(opts.body) })
      data = {}
    } else if (url.includes("/comments")) data = saved
    else if (url.includes("/reviews")) data = reviews
    else if (url.includes("/files"))
      data = [{ filename: "README.md", patch: "@@ -0,0 +1 @@\n+doc", additions: 1, deletions: 0 }]
    else
      data = {
        state: "open",
        draft: false,
        changed_files: 1,
        head: { sha: head },
        base: { sha: "b".repeat(40) },
        user: { login: "author" },
      }
    return { url, status: 200, headers: {}, data } as never
  })
  const key = (await snapshot(307)).key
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
  process.env.REVIEW_KEY = (await snapshot(307)).key
  await import("./run.ts?repeat" as string)
  assert.deepEqual(events, ["APPROVE"])
  assert.match(saved[0].body, /Recommend merge/)
  assert.doesNotMatch(saved[0].body, /<!--/)
  const reviewed = saved[0].body
  delete process.env.REVIEW_JSON
  head = "c".repeat(40)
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
