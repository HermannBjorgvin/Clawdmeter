import { mkdtemp, readFile, writeFile, rm } from "node:fs/promises"
import { tmpdir } from "node:os"
import { join } from "node:path"
import { test } from "node:test"
import assert from "node:assert/strict"
import { api } from "./github.ts"

test("selects exactly one eligible PR from manual, PR, comment and relay events", async (t) => {
  const directory = await mkdtemp(join(tmpdir(), "review-select-"))
  t.after(() => rm(directory, { recursive: true, force: true }))
  const keys = ["GITHUB_EVENT_PATH", "GITHUB_OUTPUT", "GITHUB_EVENT_NAME", "AUTO_REVIEW", "PILOT_PRS"] as const
  const prior = Object.fromEntries(keys.map(key => [key, process.env[key]]))
  t.after(() => {
    for (const key of keys) {
      if (prior[key] === undefined) delete process.env[key]
      else process.env[key] = prior[key]
    }
  })
  process.env.GITHUB_EVENT_PATH = join(directory, "event.json")
  process.env.GITHUB_OUTPUT = join(directory, "outputs")
  process.env.AUTO_REVIEW = "false"
  process.env.PILOT_PRS = "307"
  let lookups = 0
  let matching = [{ number: 307, head: { sha: "head" } }]
  t.mock.method(api, "paginate", async (_route: unknown, args: { state: string; head: string }) => {
    lookups++
    assert.equal(args.state, "open")
    assert.equal(args.head, "contributor:fix")
    return matching
  })
  let attempt = 0
  async function select(event: string, payload: unknown) {
    process.env.GITHUB_EVENT_NAME = event
    await writeFile(process.env.GITHUB_EVENT_PATH!, JSON.stringify(payload))
    await writeFile(process.env.GITHUB_OUTPUT!, "")
    await import(("./select.ts?case-" + ++attempt) as string)
    return Object.fromEntries((await readFile(process.env.GITHUB_OUTPUT!, "utf8")).trim().split("\n").map(
      line => [line.slice(0, line.indexOf("=")), line.slice(line.indexOf("=") + 1)],
    ))
  }
  const manual = (inputs: Record<string, string | undefined>) => select("workflow_dispatch", { inputs })
  assert.deepEqual(await manual({ pr: "278" }), {
    pr: "278", trigger: "review", kind: "issue", commentId: "0", publish: "false", wait: "false",
  })
  assert.equal((await manual({ pr: "278", mode: "publish" })).publish, "true")
  assert.equal((await manual({ pr: "278", quiet: "true" })).wait, "true")
  assert.equal((await manual({ pr: "278", quiet: "false" })).wait, "false")
  assert.equal(lookups, 0) // Manual dispatch never enumerates the backlog.
  for (const inputs of [{}, { pr: "0" }, { pr: "1e2" }, { pr: "9007199254740992" },
    { pr: "278", mode: "true" }, { scope: "all" }, { scope: "all", pr: "278" },
    { scope: "single", pr: "278" }]) {
    await assert.rejects(manual(inputs))
    assert.equal(await readFile(process.env.GITHUB_OUTPUT!, "utf8"), "")
  }
  await assert.rejects(select("schedule", {}), /Unknown event/)
  const pr = (number: number, action = "opened") => select("pull_request_target", { action, pull_request: { number } })
  assert.equal((await pr(278)).pr, "")
  assert.equal((await pr(307)).pr, "307")
  assert.equal((await pr(307, "synchronize")).trigger, "sync")
  assert.equal((await pr(307, "review_requested")).trigger, "review")
  process.env.AUTO_REVIEW = "true"
  assert.equal((await pr(278)).pr, "278")
  for (const number of [136, 191, 242]) {
    assert.equal((await pr(number)).pr, "")
    assert.equal((await manual({ pr: String(number), mode: "publish" })).pr, "")
  }
  const comment = { id: 123, user: { type: "User" } }
  assert.equal((await select("issue_comment", { issue: { number: 278, pull_request: {} }, comment })).commentId, "123")
  assert.equal((await select("issue_comment", { issue: { number: 278 }, comment })).pr, "")
  assert.equal((await select("issue_comment", { issue: { number: 278, pull_request: {} },
    comment: { ...comment, user: { type: "Bot" } } })).pr, "")

  const ci = { name: "Desktop", pull_requests: [{ number: 307 }], head_sha: "head" }
  assert.equal((await select("workflow_run", { workflow_run: ci })).pr, "307")
  assert.equal((await select("workflow_run", { workflow_run: { ...ci, pull_requests: [{ number: 307 }, { number: 307 }] } })).pr, "307")
  await assert.rejects(select("workflow_run", { workflow_run: { ...ci,
    pull_requests: [{ number: 307 }, { number: 278 }] } }), /multiple PRs/)
  const fallback = { ...ci, pull_requests: [], head_repository: { owner: { login: "contributor" } }, head_branch: "fix" }
  assert.equal((await select("workflow_run", { workflow_run: fallback })).pr, "307")
  matching = [{ number: 307, head: { sha: "old-head" } }]
  assert.equal((await select("workflow_run", { workflow_run: fallback })).pr, "")

  const relay = { ...ci, name: "PR review conversation", display_title: "PR 307 pull_request_review_comment 123",
    path: ".github/workflows/pr-review-signal.yml", event: "pull_request_review_comment", conclusion: "success" }
  assert.deepEqual(await select("workflow_run", { workflow_run: relay }), {
    pr: "307", trigger: "comment", kind: "inline", commentId: "123", publish: "true", wait: "true",
  })
  for (const override of [{ conclusion: "failure" }, { path: ".github/workflows/fake.yml" },
    { display_title: "PR 278 pull_request_review_comment 123" }, { event: "pull_request_review" }]) {
    assert.equal((await select("workflow_run", { workflow_run: { ...relay, ...override } })).pr, "")
  }
})
