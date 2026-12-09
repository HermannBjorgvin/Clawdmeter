import { mkdir, open, rm, writeFile } from "node:fs/promises"
import { join } from "node:path"
import { classifyFailure, failureSchema } from "./failure.ts"

const stage = failureSchema.shape.stage.parse(process.env.MODEL_STAGE)
const path = process.env.EXECUTION_FILE
const failed = process.env.MODEL_OUTCOME === "failure"
let messages: unknown
if (path) {
  try {
    if (failed) {
      const file = await open(path, "r")
      try {
        const stat = await file.stat()
        if (stat.isFile() && stat.size <= 8 * 1024 * 1024) messages = JSON.parse(await file.readFile("utf8"))
      } finally { await file.close() }
    }
  } catch {
    // Missing/invalid diagnostics must not mask the original action failure.
  } finally {
    // The action reuses one filename. Consume it after EVERY invocation so a
    // later startup failure cannot accidentally report an earlier run's result.
    try { await rm(path, { force: true }) }
    catch { if (!failed) throw Error("Could not clear the consumed Claude execution file") }
  }
}
if (failed) {
  const failure = classifyFailure(stage, messages)
  const directory = join(process.env.RUNNER_TEMP!, "review-failure")
  await mkdir(directory, { recursive: true })
  await writeFile(join(directory, "failure.json"), JSON.stringify(failure) + "\n")
  console.log(JSON.stringify(failure))
}
