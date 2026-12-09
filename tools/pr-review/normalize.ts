import { readFile, writeFile, appendFile } from "node:fs/promises"
import { decisions } from "./replies.ts"
import type { Plan } from "./runtime.ts"
const plan: Plan = JSON.parse(await readFile(".review/plan.json", "utf8"))
const parsed = decisions(JSON.parse(process.env.REPLY_JSON || '{"replies":[]}'), plan.pendingReplies)
const review = plan.forceReview || parsed.some(r => r.intent === "review") || plan.pendingReplies.some(r => r.state === "CHANGES_REQUESTED")
await writeFile(".review/reply-decisions.json", JSON.stringify(parsed))
await appendFile(process.env.GITHUB_OUTPUT!, `review=${review}\n`)
