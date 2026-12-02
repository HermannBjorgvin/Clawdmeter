// Combine model classifications with authenticated actors before allowing an Opus run.
import { appendFile, readFile, writeFile } from "node:fs/promises"
import { answer, proposalQuestions, reconcile, replyDecision, waitingOn, type Intake } from "./intake.ts"

const input: {
  head: string; base: string; prior?: Intake; classify: boolean; triage: boolean
  ownerAuthored: boolean
  who: { author: boolean; owner: boolean; fresh: boolean }
} = JSON.parse(await readFile(".review/gate.json", "utf8"))
const reply = replyDecision.parse(input.triage
  ? JSON.parse(process.env.REPLY_JSON || "{}")
  : { intent: "review", feature: "none", split: "none" })
if (reply.intent !== "progress") {
  const scope = input.classify
    ? proposalQuestions(JSON.parse(process.env.INTAKE_JSON || "{}"))
    : input.prior
  if (!scope) throw Error("Missing intake assessment")
  const state = answer(reconcile(input.head, input.base, { feature: scope.feature, split: scope.split }, input.prior, input.ownerAuthored), input.prior, reply, input.who)
  await writeFile(".review/scope-decision.json", JSON.stringify(state))
  await appendFile(process.env.GITHUB_OUTPUT!, "state=" + JSON.stringify(state) + "\nreview=" + (waitingOn(state) === "ready") + "\n")
}
