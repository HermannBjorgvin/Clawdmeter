import { digest, type snapshot } from "./github.ts"
import { courtesy } from "./history.ts"
import { versionOf } from "./replies.ts"
export type Snapshot = Awaited<ReturnType<typeof snapshot>>
export function meaningful(r: Snapshot["replies"][number]) {
  return r.state === "CHANGES_REQUESTED" || !courtesy(r.body)
}
export function addedReplies(before: Snapshot, after: Snapshot) {
  const seen = new Set(before.replies.map(versionOf))
  return after.replies.filter(r => !seen.has(versionOf(r)))
}
// Code/scope changes and edits/deletions are conservative invalidation boundaries.
// New human replies are classified separately; resolved flags and CI are not blockers.
export function invalidation(before: Snapshot, after: Snapshot): string | undefined {
  if (!after.input.active) return "The PR is closed or is now a draft."
  if (before.context.head !== after.context.head || before.context.base !== after.context.base)
    return "The PR head or base commit changed during review."
  if (digest([before.context.title, before.context.body, before.context.author, before.context.priorIntake, before.previous]) !==
      digest([after.context.title, after.context.body, after.context.author, after.context.priorIntake, after.previous]))
    return "The PR scope or recorded maintainer decisions changed during review."
  const current = new Set(after.replies.map(versionOf))
  if (before.replies.some(r => !current.has(versionOf(r)))) return "An existing reply was edited or removed during review."
  // Also guard text whose author/editor provenance could not be verified, and bot findings.
  const other = (s: Snapshot) => {
    const verified = new Set(s.replies.map(r => r.id))
    return [s.context.comments.filter(c => !verified.has(c.nodeId) && !courtesy(c.body || "")),
      s.context.reviews.filter(r => !verified.has(r.nodeId)),
      s.context.threads.flatMap(t => t.comments.nodes.filter(c => !verified.has(c.id) && !courtesy(c.body)))]
  }
  if (digest(other(before)) !== digest(other(after))) return "Review history changed during review."
}
