import { courtesy } from "./history.ts"

export type Trigger = "review" | "comment" | "sync" | "sweep" | "ci"

export function plan(trigger: Trigger, previous: string, body: string) {
  if (trigger === "review") return "review"
  if (trigger === "comment") return !body.trim() || courtesy(body) ? "refresh" : "triage"
  if (trigger === "sweep" && !previous) return "review"
  return "refresh"
}

export function inPilot(pr: number, list: string) {
  return list.split(/[\s,]+/).some((value) => /^[1-9]\d*$/.test(value) && Number(value) === pr)
}
