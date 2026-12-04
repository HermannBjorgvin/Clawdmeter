// These parked PRs remain outside the rollout, including manual dispatch.
export const excludedPRs = new Set([136, 191, 242])

export type Trigger = "review" | "activity" | "comment" | "sync" | "ci"

export function inPilot(pr: number, list: string) {
  return list.split(/[\s,]+/).some((value) => /^[1-9]\d*$/.test(value) && Number(value) === pr)
}
