import { test } from "node:test"
import assert from "node:assert/strict"
import { resolvableThreads } from "./threads.ts"
import type { Snapshot } from "./freshness.ts"
import type { Assessment } from "./graph.ts"

test("only verified fixes in our own or legacy Claude bot threads are resolved", () => {
  const thread = (id: string, login: string, type = "Bot", body = "Clawdmeter code review\nChanges requested.") => ({
    id, isResolved: false, isOutdated: false,
    comments: { pageInfo: { hasNextPage: false, endCursor: null }, nodes: [{ id, fullDatabaseId: "1", body: "Issue", path: "file", line: 1,
      updatedAt: "2026-01-01", author: { login, __typename: type }, pullRequestReview: { body, author: { login, __typename: type } } }] },
  })
  const snapshot = { context: { threads: [thread("own", "github-actions"), thread("legacy", "claude"),
    thread("human", "maintainer", "User"), thread("fake", "claude", "User"), thread("other", "github-actions", "Bot", "Other automation"),
    thread("pending", "claude"), thread("ambiguous", "claude")] } } as unknown as Snapshot
  const finding = (thread: string, status: "fixed" | "needs_evidence" = "fixed") => ({ thread, status, detail: "Verified", path: "", line: 0 })
  const review: Assessment = { complete: true, summary: "Checked", findings: [
    ...["own", "legacy", "human", "fake", "other", "ambiguous"].map(id => finding(id)), finding("pending", "needs_evidence"), finding("ambiguous", "needs_evidence"),
  ] }
  assert.deepEqual(resolvableThreads(snapshot, review), ["own", "legacy"])
  assert.deepEqual(resolvableThreads(snapshot, { ...review, complete: false }), [])
})
