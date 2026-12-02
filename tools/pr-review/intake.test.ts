import { test } from "node:test"
import assert from "node:assert/strict"
import { intakeOutputSchema, parseIntake, proposalQuestions, reconcile, waitingOn } from "./intake.ts"

test("bug-fix intake can ask about a split without opening a feature gate", () => {
  const scope = proposalQuestions({
    feature: { decision: "proceed" },
    split: { decision: "ask", question: "Would you split out display geometry?" },
  })
  assert.equal(waitingOn(reconcile("head", "base", scope)), "split")
  assert.equal(waitingOn(reconcile("head", "base", proposalQuestions({
    feature: { decision: "proceed" }, split: { decision: "proceed" },
  }))), "ready")
})

test("intake rejects prose decisions and asks without a question", () => {
  const split = { decision: "proceed" }
  for (const feature of [
    "Empty. The change is bug fixes with no new product feature.",
    { decision: "ask" },
    { decision: "ask", question: "   " },
    { decision: "proceed", question: "Empty. No new product feature." },
  ]) assert.throws(() => proposalQuestions({ feature, split }))
})

test("structured proposals preserve accepted decisions in existing intake records", () => {
  const prior = parseIntake(JSON.stringify({
    head: "old-head", base: "base", feature: "Do you want notifications?", split: "",
    featureDecision: "accepted", splitDecision: "open",
  }))
  const scope = proposalQuestions({
    feature: { decision: "ask", question: prior.feature }, split: { decision: "proceed" },
  })
  assert.equal(waitingOn(reconcile("new-head", "base", scope, prior)), "ready")
  assert.equal(intakeOutputSchema.$schema, "http://json-schema.org/draft-07/schema#")
})

test("owner authorship approves features but preserves split gates and explicit deferrals", () => {
  const scope = { feature: "Do you want live sessions?", split: "" }
  assert.equal(waitingOn(reconcile("head", "base", scope)), "feature")
  const accepted = reconcile("head", "base", scope, undefined, true)
  assert.equal(accepted.featureDecision, "accepted")
  assert.equal(waitingOn(accepted), "ready")
  assert.equal(waitingOn(reconcile("head", "base", { ...scope, split: "Split unrelated changes?" }, undefined, true)), "split")
  const deferred = { ...accepted, featureDecision: "deferred" as const }
  assert.equal(waitingOn(reconcile("head", "base", scope, deferred, true)), "feature")
})
