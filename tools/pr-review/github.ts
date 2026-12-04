import { intakeHeading, readIntake } from "./intake.ts"
import { courtesy, summaryItems } from "./history.ts"
import { Octokit } from "@octokit/rest"
import { createHash } from "node:crypto"
import { type Input } from "./graph.ts"
import { source as code, type SourceFile } from "./source.ts"
import { type Reply } from "./replies.ts"

export const api = new Octokit({ auth: process.env.GH_TOKEN || undefined })
const [owner, repo] = (process.env.GITHUB_REPOSITORY || "HermannBjorgvin/Clawdmeter").split("/")
export const target = { owner, repo }
export const heading = "## Clawdmeter PR review"
export const verdictHeading = "Clawdmeter code review"
export const digest = (data: unknown) => createHash("sha256").update(JSON.stringify(data)).digest("hex")

type Page<T> = { nodes: T[]; pageInfo: { hasNextPage: boolean; endCursor: string } }
type Comment = {
  fullDatabaseId: string
  path: string
  line: number | null
  id: string
  body: string
  author: { login: string; __typename?: string } | null
  pullRequestReview?: { body: string; author: { login: string; __typename?: string } | null } | null
  updatedAt: string
}
type Thread = { id: string; isResolved: boolean; isOutdated: boolean; comments: Page<Comment> }
const page = "pageInfo { hasNextPage endCursor }"
const comment = "nodes { id fullDatabaseId path line body authorAssociation author { login __typename } updatedAt pullRequestReview { body author { login __typename } } }"
async function reviewThreads(number: number) {
  const all: Thread[] = []
  let after: string | null = null
  do {
    const query = `query($owner:String!,$repo:String!,$number:Int!,$after:String){
      repository(owner:$owner,name:$repo){pullRequest(number:$number){reviewThreads(first:100,after:$after){
      ${page} nodes { id isResolved isOutdated comments(first:100){ ${comment} ${page} } } }}}}`
    const result = await api.graphql<{ repository: { pullRequest: { reviewThreads: Page<Thread> } } }>(
      query,
      { ...target, number, after },
    )
    const threads: Page<Thread> = result.repository.pullRequest.reviewThreads
    for (const thread of threads.nodes) {
      while (thread.comments.pageInfo.hasNextPage) {
        const next = await api.graphql<{ node: { comments: Page<Comment> } }>(
          `query($id:ID!,$after:String!){node(id:$id){... on PullRequestReviewThread{comments(first:100,after:$after){${comment} ${page}}}}}`,
          { id: thread.id, after: thread.comments.pageInfo.endCursor },
        )
        thread.comments.nodes.push(...next.node.comments.nodes)
        thread.comments.pageInfo = next.node.comments.pageInfo
      }
      all.push(thread)
    }
    after = threads.pageInfo.hasNextPage ? threads.pageInfo.endCursor : null
  } while (after)
  return all
}

type Actor = { __typename: string; login: string }
type Version = {
  id: string; body: string; author: Actor | null; editor: Actor | null
  lastEditedAt: string | null; createdAt: string
}

// Read the body and its provenance together. REST's user identifies the creator even after an edit.
async function commentVersions(ids: (string | undefined)[]) {
  const unique = [...new Set(ids.filter((id): id is string => !!id))]
  if (!process.env.GH_TOKEN || !unique.length) return new Map<string, Version>()
  const versions = new Map<string, Version>()
  for (let i = 0; i < unique.length; i += 100) {
    const { nodes } = await api.graphql<{ nodes: (Version | null)[] }>(
      `query CommentVersions($ids:[ID!]!) { nodes(ids:$ids) { id ... on Comment {
        body createdAt lastEditedAt author { __typename login } editor { __typename login }
      } } }`, { ids: unique.slice(i, i + 100) },
    )
    for (const n of nodes) if (n?.author) versions.set(n.id, n)
  }
  return versions
}

function authoredVersion(version: Version | undefined, body: string | null | undefined, login: string, type: string) {
  if (!version || version.body !== body || version.author?.__typename !== type ||
      version.author.login.toLowerCase().replace(/\[bot\]$/, "") !== login.toLowerCase()) return false
  if (!version.editor) return version.lastEditedAt === null
  return version.editor.__typename === type && version.editor.login.toLowerCase().replace(/\[bot\]$/, "") === login.toLowerCase()
}

export async function snapshot(number: number, cached?: { files: SourceFile[]; mergeBase: string }) {
  const args = { ...target, pull_number: number, per_page: 100 }
  const { data: pr } = await api.rest.pulls.get(args)
  const active = pr.state === "open" && !pr.draft
  const gaps: string[] = []
  const [checkout, comments, reviews, threads] = await Promise.all([
    cached || (active ? code.read(`${owner}/${repo}`, pr.base.sha, pr.head.sha) : { files: [] as SourceFile[], mergeBase: pr.base.sha }),
    api.paginate(api.rest.issues.listComments, { ...target, issue_number: number, per_page: 100 }),
    api.paginate(api.rest.pulls.listReviews, args),
    process.env.GH_TOKEN ? reviewThreads(number) : Promise.resolve([] as Thread[]),
  ])
  const { files, mergeBase } = checkout
  if (!process.env.GH_TOKEN) gaps.push("Authenticated review-thread data unavailable")
  const summary = comments.find(
    (c) => c.user?.login === "github-actions[bot]" && c.body?.startsWith(heading + "\n"),
  )
  const intakeComments = comments.filter((c) =>
    c.user?.login === "github-actions[bot]" && c.body?.startsWith(intakeHeading + "\n"),
  )
  const intake = intakeComments.at(-1)
  const versions = await commentVersions([summary?.node_id, intake?.node_id])
  const botAuthored = (c: typeof summary) => !!c && authoredVersion(
    versions.get(c.node_id), c.body, "github-actions", "Bot",
  )
  const trustedIntake = botAuthored(intake)
  const priorIntake = trustedIntake ? readIntake(intake!.body!) : undefined
  const previous = botAuthored(summary) ? summary!.body || "" : ""
  // Every event can recover missed replies, including inline replies and edits.
  // Read body and editor provenance together before attributing any decision.
  const candidates = [
    ...comments.map(c => ({ id: c.node_id, login: c.user?.login, body: c.body, state: undefined as string | undefined,
      origin: { kind: "conversation" as const } })),
    ...reviews.map(r => ({ id: r.node_id, login: r.user?.login, body: r.body, state: r.state,
      origin: { kind: "review" as const } })),
    ...threads.flatMap(t => t.comments.nodes.map(c => ({ id: c.id, login: c.author?.login, body: c.body, state: undefined as string | undefined,
      origin: { kind: "inline" as const, thread: t.id, path: c.path, root: t.comments.nodes[0]?.body } }))),
  ].filter(c => c.login && !/\[bot\]$/.test(c.login) && c.login !== "github-actions" && (c.body?.trim() || c.state === "CHANGES_REQUESTED"))
  const bodies = await commentVersions(candidates.map(c => c.id))
  const replies: Reply[] = []
  for (const c of candidates) {
    const v = bodies.get(c.id)
    if (!v || !c.login || !authoredVersion(v, c.body, c.login, "User")) continue
    const at = v.lastEditedAt || v.createdAt
    if (!Number.isFinite(Date.parse(at))) throw Error("Reply timestamp unavailable")
    replies.push({ id: v.id, login: c.login, at: new Date(at).toISOString(), body: v.body, origin: c.origin, ...(c.state ? { state: c.state } : {}) })
  }
  replies.sort((a, b) => a.at.localeCompare(b.at) || a.id.localeCompare(b.id))
  // Older summaries recorded unresolved items with bare status labels.
  const outstanding = [...previous.matchAll(/^- \*\*(?:blocking|evidence|preference|issue \(blocking\):|question:|question \(maintainer\):)\*\* .+$/gm)].map(
    (m, i) => ({ id: "previous-" + (i + 1), text: m[0] }),
  )
  const relevantThreads = threads
  const conversation = comments.filter((c) => {
    if (c.id === summary?.id || courtesy(c.body)) return false
    if (c.user?.login !== "github-actions[bot]") return true
    if (/<!-- review-attention:[^>]+ -->$/.test(c.body || "")) return false
    // Welcome links can arrive while intake runs; they do not change the review snapshot.
    return !c.body?.startsWith("Thanks for opening this pull request.") &&
      !c.body?.startsWith(intakeHeading + "\n") && !c.body?.startsWith("## Previous Clawdmeter PR intake\n")
  })
  const legacy = conversation.filter(
    (c) => c.user?.login === "github-actions[bot]" && /^## Claude review(?:\s|$)/i.test(c.body || ""),
  )
  const summaryChecks = [
    ...outstanding,
    ...legacy.flatMap((c) => summaryItems("comment-" + c.id, c.body || "")),
    ...reviews
      .filter((r) => r.state === "CHANGES_REQUESTED" && !(r.user?.login === "github-actions[bot]" && r.body?.startsWith(verdictHeading + "\n")))
      .flatMap((r) =>
        summaryItems(
          "review-" + r.id,
          r.body?.trim() || "Changes requested. Verify the associated threads and review history.",
        ),
      ),
  ]
  const context = {
    previous,
    priorIntake,
    title: pr.title,
    body: pr.body,
    author: pr.user.login,
    ownerAuthored: pr.user.login.toLowerCase() === owner.toLowerCase(),
    base: pr.base.sha,
    head: pr.head.sha,
    mergeBase,
    files,
    summaryChecks,
    comments: conversation.map((c) => ({
      id: c.id,
      nodeId: c.node_id,
      author: c.user?.login,
      association: c.author_association,
      body: c.body,
      updated: c.updated_at,
    })),
    reviews: reviews
      .filter((r) => r.body || ["CHANGES_REQUESTED", "APPROVED", "DISMISSED"].includes(r.state))
      .map((r) => ({
        id: r.id,
        nodeId: r.node_id,
        author: r.user?.login,
        association: r.author_association,
        commit: r.commit_id,
        updated: r.submitted_at,
        body: r.body,
        state: r.state,
      })),
    threads: relevantThreads,
  }

  const relevant = [
    ["Desktop", /^(desktop\/|\.github\/(workflows\/desktop\.yml$|actions\/linux-desktop-deps\/))/],
    [
      "Firmware",
      /^(firmware\/|tools\/(ci|packaging)\/|\.github\/(workflows\/firmware\.yml$|actions\/setup-pio\/))/,
    ],
  ] as const
  const affected = files.flatMap((f) => [f.path, f.previous ?? ""])
  const expected = relevant.filter(([, rule]) => affected.some((p) => rule.test(p)))
  const runs = expected.length
    ? await api.paginate(api.rest.actions.listWorkflowRunsForRepo, {
        ...target,
        event: "pull_request",
        head_sha: pr.head.sha,
        per_page: 100,
      })
    : []
  const conclusions = expected.map(
    ([name]) =>
      runs
        .filter(
          (r) =>
            r.name === name &&
            r.head_repository?.id === pr.head.repo?.id &&
            r.head_branch === pr.head.ref &&
            (!r.pull_requests?.length ||
              r.pull_requests.some((p) => p.number === number && p.base.sha === pr.base.sha)),
        )
        .sort((a, b) => b.id - a.id)[0]?.conclusion,
  )
  const input: Input = {
    active,
    sha: pr.head.sha,
    ci: ciStatus(conclusions),
    gaps,
    threads: [...relevantThreads.map((t) => t.id), ...summaryChecks.map((f) => f.id)],
  }
  return { number, input, context, intake, intakeComments, summary, previous, outstanding, replies }

}

export function ciStatus(conclusions: (string | null | undefined)[]): Input["ci"] {
  if (!conclusions.length) return "inapplicable"
  if (conclusions.some((c) => c && c !== "success" && c !== "action_required")) return "failed"
  if (conclusions.includes("action_required")) return "awaiting maintainer approval"
  return conclusions.every((c) => c === "success") ? "passed" : "pending"
}
