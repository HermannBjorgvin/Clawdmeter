import { z } from "zod"

const legacyIntakeHeading = "## Clawdmeter PR intake"
const intakeMarker = /\n<!-- intake-v1 ([A-Za-z0-9+/=]+) -->$/

export function isIntakeComment(body: string | null | undefined): boolean {
  return !!body && (body.startsWith(legacyIntakeHeading + "\n") || intakeMarker.test(body))
}
const question = z.string().trim().max(700)
const decision = z.discriminatedUnion("decision", [
  z.object({ decision: z.literal("proceed") }).strict(),
  z.object({ decision: z.literal("ask"), question: question.min(1) }).strict(),
])
export const proposal = z.object({ feature: decision, split: decision }).strict()
export const intakeOutputSchema = z.toJSONSchema(proposal, { target: "draft-7" })

// Keep the persisted intake format compatible; only explicit asks create questions.
export function proposalQuestions(value: unknown) {
  const scope = proposal.parse(value)
  return {
    feature: scope.feature.decision === "ask" ? scope.feature.question : "",
    split: scope.split.decision === "ask" ? scope.split.question : "",
  }
}
// Claude accepts a plain object schema; discriminated unions emit unsupported oneOf.
const replyShape = z.object({
  intent: z.enum(["progress", "review"]),
  feature: z.enum(["none", "accept", "defer"]),
  split: z.enum(["none", "keep", "split"]),
}).strict()
export const replyOutputSchema = z.toJSONSchema(replyShape, { target: "draft-7" })
export const replyDecision = replyShape.refine(
  reply => reply.intent !== "progress" || (reply.feature === "none" && reply.split === "none"),
  "Progress updates cannot carry intake decisions",
)
export type ReplyDecision = z.infer<typeof replyDecision>
const questions = z.object({ feature: question, split: question })
const record = questions.extend({
  head: z.string().min(1),
  base: z.string().default(""), // Older intake records require fresh classification.
  reviewDue: z.boolean().default(false),
  featureDecision: z.enum(["open", "accepted", "deferred"]),
  splitDecision: z.enum(["open", "keep", "splitting"]),
})
export type Intake = z.infer<typeof record>

export function parseIntake(json: string): Intake {
  return record.parse(JSON.parse(json))
}

export function readIntake(body: string): Intake {
  const marker = intakeMarker.exec(body)
  if (!marker) throw Error("Unrecognized intake record")
  return parseIntake(Buffer.from(marker[1], "base64").toString("utf8"))
}

export function reconcile(head: string, base: string, next: z.infer<typeof questions>, prior?: Intake, ownerAuthored = false): Intake {
  const featureDecision = prior?.base === base && prior.feature === next.feature ? prior.featureDecision : "open"
  return {
    head, base, reviewDue: false, ...next,
    // Authorship approves the feature, but does not override an explicit deferral.
    featureDecision: ownerAuthored && featureDecision === "open" ? "accepted" : featureDecision,
    splitDecision: prior?.base === base && prior.split === next.split ? prior.splitDecision : "open",
  }
}

export function waitingOn(state: Intake) {
  if (state.feature && state.featureDecision !== "accepted") return "feature"
  if (state.split && state.splitDecision !== "keep") return "split"
  return "ready"
}

export function sameQuestion(a: Intake | undefined, b: Intake) {
  const gate = waitingOn(b)
  return !!a && a.base === b.base && gate !== "ready" && waitingOn(a) === gate && a[gate] === b[gate]
}

export function answer(state: Intake, prior: Intake | undefined, reply: ReplyDecision, who: {
  author: boolean; owner: boolean; fresh: boolean
}): Intake {
  // Explicit decisions can cover both gates, including a split not yet displayed.
  // Each must still refer to the same scope that existed when the reply arrived.
  if (!who.fresh || !prior || prior.base !== state.base) return state
  if (state.feature && prior.feature === state.feature && who.owner) {
    if (reply.feature === "accept") state = { ...state, featureDecision: "accepted" }
    if (reply.feature === "defer") state = { ...state, featureDecision: "deferred" }
  }
  if (state.split && prior.split === state.split && (who.author || who.owner)) {
    if (reply.split === "keep") state = { ...state, splitDecision: "keep" }
    if (reply.split === "split") state = { ...state, splitDecision: "splitting" }
  }
  return state
}

export function intakeComment(state: Intake, owner: string, author: string) {
  let heading = "## Ready for code review"
  let text = "Scope is ready for code review."
  switch (waitingOn(state)) {
    case "feature":
      heading = state.featureDecision === "deferred" ? "## Feature on hold" : "## A question before review"
      text = state.featureDecision === "deferred"
        ? "Feature review is on hold pending a revised scope or a new maintainer decision.\n\n" + state.feature
        : "@" + owner + ", " + state.feature + "\n\nPlease reply here with your decision so we can continue the review."
      break
    case "split":
      heading = state.splitDecision === "splitting" ? "## Waiting for revised scope" : "## A question before review"
      text = state.splitDecision === "splitting"
        ? "Waiting for the revised scope.\n\n" + state.split
        : "@" + author + ", " + state.split + "\n\nPlease reply here so we can continue the review. If you prefer to keep the changes together, explain why."
      break
  }
  const encoded = Buffer.from(JSON.stringify(state)).toString("base64")
  return heading + "\n\n" + text + "\n\n<!-- intake-v1 " + encoded + " -->"
}
