import test from "node:test"
import assert from "node:assert/strict"
import { summaryItems } from "./history.ts"
import { assessment, graph, reviewOutputSchema, type Assessment, type Input } from "./graph.ts"

const initial: Input = { active: true, sha: "abc", ci: "passed", gaps: [], threads: [] }
const clean: Assessment = { complete: true, summary: "Reviewed current revision", findings: [] }
const outcome = async (input: Partial<Input>, review: Assessment | null) =>
  (await graph.invoke({ input: { ...initial, ...input }, review })).outcome

// Compact replay cases modeled on public discussions. Reviewer outputs are fixtures.
const finding = (status: Assessment["findings"][number]["status"], detail: string, thread = "") => ({
  status,
  detail,
  thread,
  path: "",
  line: 0,
})
test("#297 asks once for board evidence and then accepts the response", async () => {
  assert.equal(
    await outcome({}, { ...clean, findings: [finding("needs_evidence", "Which board revision was tested?")] }),
    "Contributor follow-up",
  )
  assert.equal(await outcome({}, clean), "Recommend merge")
})
test("#243 and #283 require a disposition for every earlier review thread", async () => {
  const input = { threads: ["reconnect"] }
  assert.equal(await outcome(input, clean), "Review incomplete")
  assert.equal(
    await outcome(input, {
      ...clean,
      findings: [finding("justified", "Reconnect also goes through the bounded path", "reconnect")],
    }),
    "Recommend merge",
  )
})
test("#307 accepts coupled changes after the author explains the dependency", async () => {
  assert.equal(
    await outcome({}, { ...clean, findings: [finding("blocking", "Split the independent change")] }),
    "Changes requested",
  )
  assert.equal(
    await outcome(
      {},
      { ...clean, findings: [finding("justified", "Both sides require the new protocol field")] },
    ),
    "Recommend merge",
  )
})
test("#308 accepts related battery work and asks the contributor for outstanding hardware evidence", async () => {
  const scope = finding("highlight", "The battery build adds CI time.", "old-split-question")
  const batteryTest = finding("needs_evidence", "Confirm light sleep on battery.")
  const input = { threads: ["old-split-question"] }
  assert.equal(await outcome(input, { ...clean, findings: [scope, batteryTest] }), "Contributor follow-up")
  assert.equal(await outcome(input, { ...clean, findings: [scope] }), "Recommend merge")
})
test("independent contributor work takes priority over a maintainer decision", async () => {
  const evidence = finding("needs_evidence", "Verify the supported firmware.")
  const choice = finding("preference", "Should the experimental editor be available by default?")
  assert.equal(await outcome({}, { ...clean, findings: [evidence, choice] }), "Contributor follow-up")
})
test("#246 routes a product choice to the maintainer", async () => {
  assert.equal(
    await outcome({}, { ...clean, findings: [finding("preference", "Ship the custom editor?")] }),
    "Maintainer decision needed",
  )
})
test("#233 and incomplete inputs cannot produce a clean review", async () => {
  assert.equal(await outcome({}, null), "Review needed")
  assert.equal(await outcome({}, { ...clean, complete: false }), "Review incomplete")
  assert.equal(await outcome({ gaps: ["Missing diff"] }, clean), "Review incomplete")
})
test("code assessment is independent of CI and accepts verified evidence", async () => {
  for (const ci of ["pending", "failed", "awaiting maintainer approval"] as const)
    assert.equal(await outcome({ ci }, { ...clean, findings: [finding("verified", "Hardware tested")] }), "Recommend merge")
  assert.equal(await outcome({ active: false }, clean), "Inactive")
})

test("each numbered legacy finding needs its own disposition", async () => {
  const items = summaryItems(
    "comment-286",
    "## Claude review\n\n1. Fixed rotation is sideways.\n2. Bright frame during rotation.",
  )
  assert.equal(items.length, 2)
  const ids = items.map((f) => f.id)
  assert.equal(
    await outcome(
      { threads: ids },
      { ...clean, findings: [finding("fixed", "Verified quadrant", ids[0])] },
    ),
    "Review incomplete",
  )
})
test("a reviewed history of 85 findings can reach the merge gate", async () => {
  const threads = Array.from({ length: 85 }, (_, i) => String(i))
  const review = assessment.parse({
    ...clean,
    findings: threads.map((id) => finding("fixed", "Verified", id)),
  })
  assert.equal(await outcome({ threads }, review), "Recommend merge")
})

test("Claude Code receives a draft-07 assessment schema", () => {
  assert.equal(reviewOutputSchema.$schema, "http://json-schema.org/draft-07/schema#")
  assert.deepEqual(reviewOutputSchema.required, ["complete", "summary", "findings"])
})
