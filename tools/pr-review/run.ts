import { excludedPRs, type Trigger } from "./policy.ts"
import { prepare, prepareValidation, seal, publication, makePlan } from "./runtime.ts"
import { snapshot } from "./github.ts"
import { notify } from "./notify.ts"
import { publish } from "./publish.ts"

const number = Number(process.argv[2])
if (!Number.isSafeInteger(number) || number < 1) throw Error("Usage: node run.ts PR_NUMBER")
if (excludedPRs.has(number)) throw Error(`PR #${number} is excluded from the review rollout`)
const stage = process.env.REVIEW_STAGE || "preview"
const trigger = process.env.REVIEW_TRIGGER || "review"
if (!["review", "activity", "comment", "sync", "ci"].includes(trigger)) throw Error("Unknown review trigger")
switch (stage) {
  case "preview": console.log(makePlan(await snapshot(number), trigger as Trigger)); break
  case "plan": await prepare(number, trigger as Trigger); break
  case "validate": await prepareValidation(number); break
  case "seal": await seal(); break
  case "report":
  case "publish": {
    const { handoff, current, rejection } = await publication(number)
    if (!current.input.active) break
    if (rejection) {
      console.log(rejection)
      if (stage === "publish") await notify(number, rejection)
      break
    }
    if (current.input.gaps.length) {
      if (stage === "publish") await notify(number, current.input.gaps.join(" "))
      break
    }
    await publish(handoff, current, stage === "publish")
    break
  }
  default: throw Error("Unknown review stage")
}
