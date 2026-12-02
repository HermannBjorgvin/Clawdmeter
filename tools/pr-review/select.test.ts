import { mkdtemp, readFile, writeFile, rm } from "node:fs/promises"
import { tmpdir } from "node:os"
import { join } from "node:path"
import { test } from "node:test"
import assert from "node:assert/strict"
import { api } from "./github.ts"

test("manual selection previews by default and publishes only on explicit selection", async (t) => {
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
  let pulls = [{ number: 136, draft: false }, { number: 295, draft: true }, { number: 307, draft: false }]
  t.mock.method(api, "paginate", async (_route: unknown, args: { state: string }) => {
    assert.equal(args.state, "open")
    return pulls
  })
  let attempt = 0
  async function select(inputs: Record<string, string>, event = "workflow_dispatch") {
    process.env.GITHUB_EVENT_NAME = event
    await writeFile(process.env.GITHUB_EVENT_PATH!, JSON.stringify({ inputs }))
    await writeFile(process.env.GITHUB_OUTPUT!, "")
    await import(("./select.ts?case-" + ++attempt) as string)
    return Object.fromEntries((await readFile(process.env.GITHUB_OUTPUT!, "utf8")).trim().split("\n").map(
      line => [line.slice(0, line.indexOf("=")), line.slice(line.indexOf("=") + 1)],
    ))
  }
  const single = await select({ pr: "136" })
  assert.deepEqual(single, { prs: "[136]", trigger: "review", kind: "issue", commentId: "0", publish: "false" })
  assert.equal((await select({ pr: "136", scope: "single", mode: "publish" })).publish, "true")
  const all = await select({ scope: "all" })
  assert.equal(all.prs, "[136,307]") // Excludes drafts and bypasses the automatic pilot restriction.
  assert.equal(all.trigger, "review") // Existing summaries do not turn a manual backlog run into a status refresh.
  assert.equal(all.publish, "false")
  assert.equal((await select({ scope: "all", mode: "publish" })).publish, "true")
  const invalid: Record<string, string>[] = [{}, { pr: "0" }, { pr: "1e2" }, { pr: "136", mode: "true" },
    { scope: "anything" }, { scope: "all", pr: "136" }]
  for (const inputs of invalid) {
    await assert.rejects(select(inputs))
    assert.equal(await readFile(process.env.GITHUB_OUTPUT!, "utf8"), "")
  }
  const sweep = await select({}, "schedule")
  assert.equal(sweep.prs, "[307]")
  assert.equal(sweep.trigger, "sweep")
  assert.equal(sweep.publish, "true")
  process.env.AUTO_REVIEW = "true"
  assert.equal((await select({}, "schedule")).prs, "[136,307]")
  pulls = []
  assert.equal((await select({ scope: "all", mode: "publish" })).prs, "[]")
})
