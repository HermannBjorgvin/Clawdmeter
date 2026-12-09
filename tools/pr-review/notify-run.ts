import { notify } from "./notify.ts"
import { readFile } from "node:fs/promises"
import { join } from "node:path"
import { failureReason, failureSchema, type Failure } from "./failure.ts"
const number = Number(process.env.PR_NUMBER)
if (!Number.isSafeInteger(number) || number < 1) throw Error("Invalid PR number")
let failure: Failure | undefined
try {
  const text = await readFile(join(process.env.RUNNER_TEMP!, "review-failure", "failure.json"), "utf8")
  if (text.length <= 4096) failure = failureSchema.parse(JSON.parse(text))
} catch { /* Earlier workflow failures may have no model diagnostic. */ }
await notify(number, failureReason(failure))
