import type { Snapshot } from "./freshness.ts"
import type { Assessment } from "./graph.ts"
import { verdictHeading } from "./github.ts"

export function resolutionDenied(error: unknown): boolean {
  if (!(error instanceof Error) || !("errors" in error) || !Array.isArray(error.errors)) return false
  return error.errors.length > 0 && error.errors.every(e => e?.type === "FORBIDDEN" &&
    e.message === "Resource not accessible by integration" && e.path?.[0] === "resolveReviewThread")
}

export function resolvableThreads(snapshot: Snapshot, review: Assessment) {
  if (!review.complete) return []
  return snapshot.context.threads.filter(thread => {
    if (thread.isResolved) return false
    const root = thread.comments.nodes[0]
    const actor = root?.author
    if (actor?.__typename !== "Bot") return false
    const login = actor.login.replace(/\[bot\]$/, "")
    const own = login === "github-actions" && root.pullRequestReview?.body.startsWith(verdictHeading + "\n")
    const legacy = login === "claude"
    if (!own && !legacy) return false
    const findings = review.findings.filter(f => f.thread === thread.id)
    return findings.length > 0 && findings.every(f => f.status === "fixed" || f.status === "justified")
  }).map(t => t.id)
}
