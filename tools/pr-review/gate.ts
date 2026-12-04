import { appendFile, readFile, writeFile } from "node:fs/promises"
import { proposalQuestions, reconcile, waitingOn } from "./intake.ts"
import { applyReplies, type Decisions } from "./replies.ts"
import type { Plan } from "./runtime.ts"
import { target } from "./github.ts"
const plan: Plan = JSON.parse(await readFile(".review/plan.json", "utf8"))
const replies: Decisions = JSON.parse(await readFile(".review/reply-decisions.json", "utf8"))
const scope = plan.classify ? proposalQuestions(JSON.parse(process.env.INTAKE_JSON || "{}")) : plan.prior
if (!scope) throw Error("Missing intake assessment")
const { input, context, intake } = plan.snapshot
const state = applyReplies(reconcile(input.sha, context.base, scope, plan.prior, context.ownerAuthored),
  plan.prior, replies, plan.pendingReplies, target.owner, context.author, intake?.created_at)
await writeFile(".review/scope-decision.json", JSON.stringify(state))
await appendFile(process.env.GITHUB_OUTPUT!, `review=${waitingOn(state) === "ready"}\n`)
