import { notify } from "./notify.ts"
const number = Number(process.env.PR_NUMBER)
if (!Number.isSafeInteger(number) || number < 1) throw Error("Invalid PR number")
await notify(number, "The workflow could not complete analysis or publication. Check the failed step in the linked run for the cause. No automatic retry has been started.")
