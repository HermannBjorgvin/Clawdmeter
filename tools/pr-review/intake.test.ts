import { test } from "node:test"
import assert from "node:assert/strict"
import { answer, intakeComment, isIntakeComment, readIntake, intakeOutputSchema, parseIntake, proposalQuestions, reconcile, replyDecision, replyOutputSchema, waitingOn } from "./intake.ts"

test("intake addresses the decision maker and preserves records across visible headings", () => {
  const scope = reconcile("head", "base", { feature: "Want notifications?", split: "Split display work?" })
  const feature = intakeComment(scope, "owner", "author")
  assert.match(feature, /^## A question before review\n\n@owner, Want notifications\?/)
  assert.match(feature, /Please reply here with your decision/)
  assert.doesNotMatch(feature, /@author/)
  const accepted = { ...scope, featureDecision: "accepted" as const }
  const split = intakeComment(accepted, "owner", "author")
  assert.match(split, /@author, Split display work\?/)
  assert.match(split, /Please reply here/)
  assert.doesNotMatch(split, /@owner/)
  for (const body of [split, split.replace("## A question before review", "## Clawdmeter PR intake")]) {
    assert.equal(isIntakeComment(body), true)
    assert.deepEqual(readIntake(body), accepted)
  }
  assert.equal(isIntakeComment("## A question before review\n\nAn ordinary comment."), false)
  assert.equal(isIntakeComment("## Previous Clawdmeter PR intake\n\nSuperseded."), false)
  for (const state of [
    { ...scope, featureDecision: "deferred" as const },
    { ...accepted, splitDecision: "splitting" as const },
    { ...accepted, splitDecision: "keep" as const },
  ]) assert.doesNotMatch(intakeComment(state, "owner", "author"), /@(?:author|owner)/)
})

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

test("one owner reply can approve a feature and keep its recorded split together", () => {
  const prior = reconcile("head", "base", { feature: "Want rotation?", split: "Split the IMU support?" })
  const both = { intent: "review", feature: "accept", split: "keep" } as const
  const owner = { author: false, owner: true, fresh: true }
  const approved = answer(prior, prior, both, owner)
  assert.equal(waitingOn(approved), "ready")
  assert.equal(approved.featureDecision, "accepted")
  assert.equal(approved.splitDecision, "keep")

  const featureOnly = answer(prior, prior, { ...both, split: "none" }, owner)
  assert.equal(waitingOn(featureOnly), "split")
  assert.equal(waitingOn(answer(featureOnly, featureOnly, { ...both, feature: "none" }, owner)), "ready")
  // A partial approval remains held even when the owner accepts keeping the scope together.
  assert.equal(waitingOn(answer(prior, prior, { ...both, feature: "defer" }, owner)), "feature")
  assert.equal(waitingOn(answer(prior, prior, { ...both, split: "split" }, owner)), "split")
})

test("combined decisions retain actor, freshness and per-question scope checks", () => {
  const scope = { feature: "Want rotation?", split: "Split the IMU support?" }
  const prior = reconcile("head", "base", scope)
  const both = { intent: "review", feature: "accept", split: "keep" } as const
  const owner = { author: false, owner: true, fresh: true }
  assert.deepEqual(answer(prior, prior, both, { ...owner, owner: false }), prior)
  assert.deepEqual(answer(prior, prior, both, { ...owner, fresh: false }), prior)
  assert.deepEqual(answer(prior, undefined, both, owner), prior)
  const retargeted = reconcile("head", "new-base", scope, prior)
  assert.deepEqual(answer(retargeted, prior, both, owner), retargeted)

  const author = answer(prior, prior, both, { author: true, owner: false, fresh: true })
  assert.equal(author.featureDecision, "open")
  assert.equal(author.splitDecision, "keep")
  const changedSplit = reconcile("new-head", "base", { ...scope, split: "Split unrelated audio?" }, prior)
  const featureAccepted = answer(changedSplit, prior, both, owner)
  assert.equal(featureAccepted.featureDecision, "accepted")
  assert.equal(featureAccepted.splitDecision, "open")
  const changedFeature = reconcile("new-head", "base", { ...scope, feature: "Want audio too?" }, prior)
  const splitAccepted = answer(changedFeature, prior, both, owner)
  assert.equal(splitAccepted.featureDecision, "open")
  assert.equal(splitAccepted.splitDecision, "keep")
  assert.deepEqual(answer(prior, prior, { intent: "review", feature: "none", split: "none" }, owner), prior)
})

test("reply schema requires separate explicit decisions and rejects ambiguous payloads", () => {
  assert.equal(replyOutputSchema.type, "object")
  assert.deepEqual(replyOutputSchema.required, ["intent", "feature", "split"])
  assert.equal(replyOutputSchema.additionalProperties, false)
  assert.doesNotMatch(JSON.stringify(replyOutputSchema), /"(?:oneOf|anyOf|allOf)":/)
  assert.deepEqual(replyDecision.parse({ intent: "review", feature: "accept", split: "keep" }),
    { intent: "review", feature: "accept", split: "keep" })
  for (const value of [
    { intent: "accept_feature" },
    { intent: "review", feature: "accept" },
    { intent: "review", feature: "approved", split: "keep" },
    { intent: "progress", feature: "accept", split: "keep" },
  ]) assert.throws(() => replyDecision.parse(value))
})
