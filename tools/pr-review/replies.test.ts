import { test } from "node:test"
import assert from "node:assert/strict"
import { checkpoint, readCursor, unhandled, decisions, applyReplies, type Reply } from "./replies.ts"
import { reconcile } from "./intake.ts"
const r = (id: string, body: string, at = "2026-01-01T01:00:00.000Z"): Reply => ({ id, body, at, login: "owner", origin: { kind: "conversation" } })
const accept = { intent: "review", feature: "accept", split: "keep" } as const

test("reply checkpoints retain same-timestamp arrivals and same-timestamp edits", () => {
  const first = r("1", "Approved")
  const cursor = readCursor(checkpoint("Summary", [first]))
  assert.deepEqual(unhandled([first], cursor), [])
  const second = r("2", "Keep together")
  assert.deepEqual(unhandled([first, second], cursor), [second])
  const edited = { ...first, body: "Actually hold this" }
  assert.deepEqual(unhandled([edited], cursor), [edited])
  const advanced = readCursor(checkpoint("Summary", [second], cursor))!
  assert.equal(advanced.versions.length, 2)
})
test("batch output cannot omit, duplicate, invent or reorder identities", () => {
  const replies = [r("1", "Approved"), r("2", "Keep")]
  assert.deepEqual(decisions({ replies: [{ id: "2", ...accept }, { id: "1", ...accept }] }, replies).map(r => r.id), ["1", "2"])
  for (const ids of [["1"], ["1", "1"], ["1", "3"]])
    assert.throws(() => decisions({ replies: ids.map(id => ({ id, ...accept })) }, replies))
  assert.throws(() => decisions({ replies: [{ id: "1", ...accept, intent: "progress" }] }, [replies[0]]))
})
test("freshness compares instants, not timestamp formatting", () => {
  const prior = reconcile("head", "base", { feature: "Want this?", split: "Keep together?" })
  const state = applyReplies(prior, prior, [{ id: "1", ...accept }], [r("1", "Approved")],
    "owner", "author", "2026-01-01T01:00:00Z")
  assert.equal(state.featureDecision, "accepted")
  assert.equal(state.splitDecision, "keep")
})
