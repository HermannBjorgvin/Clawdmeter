import { z } from "zod"

export const failureSchema = z.object({
  version: z.literal(1),
  stage: z.enum(["triage", "intake", "claude", "late"]),
  category: z.enum(["rate_limit", "authentication", "service", "turn_limit", "invalid_output", "unknown"]),
  status: z.number().int().min(100).max(599).optional(),
  resetAt: z.iso.datetime().optional(),
}).strict()
export type Failure = z.infer<typeof failureSchema>
export type ModelStage = Failure["stage"]

function record(value: unknown): Record<string, unknown> {
  return value !== null && typeof value === "object" && !Array.isArray(value)
    ? value as Record<string, unknown> : {}
}

// Read only SDK protocol fields. Model/tool text must never decide whether to
// retry or be copied to a public comment, log, or artifact.
export function classifyFailure(stage: ModelStage, messages: unknown, now = Date.now()): Failure {
  const failure: Failure = { version: 1, stage, category: "unknown" }
  if (!Array.isArray(messages)) return failure
  const events = messages.map(record)
  const result = events.findLast(event => event.type === "result")
  if (!result || result.is_error !== true) return failure
  const status = result.api_error_status
  if (typeof status === "number" && Number.isInteger(status) && status >= 100 && status <= 599) failure.status = status
  if (status === 401 || status === 403) return { ...failure, category: "authentication" }
  if (failure.status && failure.status >= 500) return { ...failure, category: "service" }
  if (result.subtype === "error_max_turns") return { ...failure, category: "turn_limit" }
  if (result.subtype === "error_max_structured_output_retries") return { ...failure, category: "invalid_output" }
  // Earlier quota telemetry must not override a different terminal HTTP error.
  if (failure.status !== undefined && failure.status !== 429) return failure

  const limit = record(events.findLast(event => event.type === "rate_limit_event")?.rate_limit_info)
  if (status !== 429 && limit.status !== "rejected") return failure
  failure.category = "rate_limit"
  // A timestamp on an allowed/warning event may describe an unrelated window.
  // Missing, stale or implausible reset times remain unknown; never guess from prose.
  const reset = limit.resetsAt
  if (limit.status === "rejected" && typeof reset === "number" && Number.isFinite(reset)
    && reset * 1000 > now && reset * 1000 <= now + 8 * 24 * 60 * 60 * 1000) {
    failure.resetAt = new Date(reset * 1000).toISOString()
  }
  return failure
}

export function failureReason(failure?: Failure): string {
  const intro = "Well, this is embarrassing… the review bot hit a snag."
  const stages: Record<ModelStage, string> = {
    triage: "reading the conversation", intake: "assessing the scope",
    claude: "reviewing the code", late: "checking the latest replies",
  }
  const where = failure ? ` It stopped while ${stages[failure.stage]}.` : ""
  let reason: string
  switch (failure?.category) {
    case "rate_limit":
      reason = "Claude reported a rate limit. This can be a usage allowance or temporary throttling; it is not a finding against this pull request."
      if (failure.resetAt) reason += ` Claude reported a reset at **${failure.resetAt.replace("T", " ").replace(".000Z", " UTC")}**. Retry after that time; capacity may still be shared with other sessions.`
      else reason += " No reliable reset time was provided. Please retry once capacity is available."
      break
    case "authentication":
      reason = "Claude rejected the workflow's credentials or access. The maintainer needs to check the Claude authentication setup before retrying."
      break
    case "service":
      reason = "Claude reported a service error. Please try the review again later."
      break
    case "turn_limit":
      reason = "Claude reached the configured turn limit before completing the review. The maintainer needs to check the failed step before retrying."
      break
    case "invalid_output":
      reason = "Claude could not produce the required structured response within its retry limit. The maintainer needs to check the failed step before retrying."
      break
    default:
      reason = "The workflow could not complete analysis or publication, and no specific cause could be confirmed. Please check the failed step in the linked run."
  }
  return `${intro}${where}\n\n${reason}\n\nNo automatic retry has been started.`
}
