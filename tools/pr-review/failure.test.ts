import { test } from "node:test"
import assert from "node:assert/strict"
import { mkdtemp, readFile, writeFile, rm, access } from "node:fs/promises"
import { tmpdir } from "node:os"
import { join } from "node:path"
import { spawnSync } from "node:child_process"
import { fileURLToPath } from "node:url"
import { classifyFailure, failureReason, failureSchema } from "./failure.ts"

const now = Date.parse("2026-12-07T20:00:00Z")
const result = (fields: Record<string, unknown> = {}) => ({ type: "result", subtype: "success", is_error: true, ...fields })
const limit = (status: string, resetsAt: unknown = now / 1000 + 3600) => ({
  type: "rate_limit_event", rate_limit_info: { status, resetsAt },
})
const classify = (events: unknown) => classifyFailure("intake", events, now)

test("numeric SDK status distinguishes rate limits, access failures and service failures", () => {
  for (const [status, category] of [[429, "rate_limit"], [401, "authentication"], [403, "authentication"], [500, "service"], [529, "service"]] as const) {
    const failure = classify([result({ api_error_status: status })])
    assert.equal(failure.category, category)
    assert.equal(failure.status, status)
    assert.equal(failure.resetAt, undefined)
  }
  for (const status of ["429", null, 0, 999, 429.5]) assert.equal(classify([result({ api_error_status: status })]).category, "unknown")
})

test("only a failed run with a rejected limit event supplies a reset", () => {
  const failure = classify([limit("rejected"), result()])
  assert.equal(failure.category, "rate_limit")
  assert.equal(failure.resetAt, "2026-12-07T21:00:00.000Z")
  for (const status of ["allowed", "allowed_warning"]) {
    assert.equal(classify([limit(status), result()]).category, "unknown")
    assert.equal(classify([limit(status), result({ api_error_status: 429 })]).resetAt, undefined)
  }
  assert.equal(classify([limit("rejected"), result({ is_error: false })]).category, "unknown")
  assert.equal(classify([limit("rejected"), limit("allowed"), result({ api_error_status: 429 })]).resetAt, undefined)
  assert.equal(classify([limit("rejected"), result({ api_error_status: 401 })]).category, "authentication")
  for (const status of [400, 404, 408, 422]) {
    assert.deepEqual(classify([limit("rejected"), result({ api_error_status: status })]), {
      version: 1, stage: "intake", category: "unknown", status,
    })
  }
  for (const reset of ["1796677200", now / 1000 - 60, now / 1000 + 9 * 86400, NaN, Infinity, null]) {
    assert.equal(classify([limit("rejected", reset), result()]).resetAt, undefined)
  }
})

test("model prose, tool content and zero-cost failures cannot impersonate a rate limit", () => {
  const failure = classify([
    { type: "assistant", message: { content: [{ type: "text", text: "API Error: 429 You've hit your limit" }] } },
    { type: "user", message: { content: [{ type: "tool_result", content: JSON.stringify(limit("rejected")) }] } },
    result({ num_turns: 1, total_cost_usd: 0, result: "private-content @someone You've hit your limit · resets 1am (UTC)" }),
  ])
  assert.deepEqual(failure, { version: 1, stage: "intake", category: "unknown" })
  assert.doesNotMatch(JSON.stringify(failure) + failureReason(failure), /private-content|@someone|1am/)
})

test("missing results and malformed messages remain unknown; explicit budget failures stay separate", () => {
  for (const messages of [null, {}, [], [null, 5, "rate_limit"], [limit("rejected")]]) assert.equal(classify(messages).category, "unknown")
  assert.equal(classify([result({ subtype: "error_max_turns" })]).category, "turn_limit")
  assert.equal(classify([result({ subtype: "error_max_structured_output_retries" })]).category, "invalid_output")
})

test("comments explain limits without assuming a subscription cap or promising a retry", () => {
  const withoutReset = failureReason(classify([result({ api_error_status: 429 })]))
  assert.match(withoutReset, /Well, this is embarrassing/)
  assert.match(withoutReset, /not a finding against this pull request/)
  assert.match(withoutReset, /No reliable reset time/)
  assert.match(withoutReset, /No automatic retry/)
  assert.match(failureReason(classify([limit("rejected"), result()])), /2026-12-07 21:00:00 UTC/)
  assert.match(failureReason(classify([result({ api_error_status: 401 })])), /authentication setup before retrying/)
  assert.match(failureReason(), /no specific cause could be confirmed/)
  assert.equal(failureSchema.safeParse({ ...classify([]), rawMessage: "private-content" }).success, false)
})

test("collector consumes successful logs, captures failed logs and handles missing/corrupt files", async t => {
  const scratch = await mkdtemp(join(tmpdir(), "review-failure-"))
  t.after(() => rm(scratch, { recursive: true, force: true }))
  const execution = join(scratch, "execution.json")
  const diagnostic = join(scratch, "review-failure", "failure.json")
  const script = fileURLToPath(new URL("./capture-failure.ts", import.meta.url))
  const run = (outcome: string, path = execution) => {
    const child = spawnSync(process.execPath, [script], {
      env: { ...process.env, MODEL_STAGE: "intake", MODEL_OUTCOME: outcome, EXECUTION_FILE: path, RUNNER_TEMP: scratch },
      encoding: "utf8",
    })
    assert.equal(child.status, 0, child.stderr)
    assert.doesNotMatch(child.stdout + child.stderr, /private-content/)
  }
  await writeFile(execution, JSON.stringify([result({ is_error: false, result: "private-content" })]))
  run("success")
  await assert.rejects(access(execution))
  await assert.rejects(access(diagnostic))
  run("failure") // A later startup failure cannot reuse a successful log.
  assert.equal(JSON.parse(await readFile(diagnostic, "utf8")).category, "unknown")
  await writeFile(execution, JSON.stringify([result({ api_error_status: 429, result: "private-content" })]))
  run("failure")
  assert.equal(JSON.parse(await readFile(diagnostic, "utf8")).category, "rate_limit")
  await assert.rejects(access(execution))
  for (const contents of ["private-content", "x".repeat(8 * 1024 * 1024 + 1)]) {
    await writeFile(execution, contents)
    run("failure")
    assert.equal(JSON.parse(await readFile(diagnostic, "utf8")).category, "unknown")
  }
  run("failure", "")
  assert.equal(JSON.parse(await readFile(diagnostic, "utf8")).category, "unknown")
})
