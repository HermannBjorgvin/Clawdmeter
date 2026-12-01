import { intakeHeading, readIntake, waitingOn } from "./intake.ts"
import { courtesy, summaryItems } from "./history.ts"
import { Octokit } from "@octokit/rest"
import { createHash } from "node:crypto"
import { type Input } from "./graph.ts"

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
  author: { login: string } | null
  updatedAt: string
}
type Thread = { id: string; isResolved: boolean; isOutdated: boolean; comments: Page<Comment> }
const page = "pageInfo { hasNextPage endCursor }"
const comment = "nodes { id fullDatabaseId path line body authorAssociation author { login } updatedAt }"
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

export async function snapshot(number: number) {
  const args = { ...target, pull_number: number, per_page: 100 }
  const { data: pr } = await api.rest.pulls.get(args)
  const active = pr.state === "open" && !pr.draft
  const gaps: string[] = []
  const [files, comments, reviews, threads] = await Promise.all([
    api.paginate(api.rest.pulls.listFiles, args),
    api.paginate(api.rest.issues.listComments, { ...target, issue_number: number, per_page: 100 }),
    api.paginate(api.rest.pulls.listReviews, args),
    process.env.GH_TOKEN ? reviewThreads(number) : Promise.resolve([] as Thread[]),
  ])
  if (!process.env.GH_TOKEN) gaps.push("Authenticated review-thread data unavailable")
  const summary = comments.find(
    (c) => c.user?.login === "github-actions[bot]" && c.body?.startsWith(heading + "\n"),
  )
  const intakeComments = comments.filter((c) =>
    c.user?.login === "github-actions[bot]" && c.body?.startsWith(intakeHeading + "\n"),
  )
  const intake = intakeComments.at(-1)
  const eventId = process.env.COMMENT_ID
  const kind = process.env.COMMENT_KIND
  const inline = threads.flatMap((t) => t.comments.nodes).find((c) => String(c.fullDatabaseId) === eventId)
  const source = kind === "inline" ? inline : kind === "review"
    ? reviews.find((r) => String(r.id) === eventId)
    : comments.find((c) => String(c.id) === eventId)
  const sourceId = source && ("node_id" in source ? source.node_id : source.id)
  const versions = await commentVersions([summary?.node_id, intake?.node_id, sourceId])
  const botAuthored = (c: typeof summary) => !!c && authoredVersion(
    versions.get(c.node_id), c.body, "github-actions", "Bot",
  )
  const trustedIntake = botAuthored(intake)
  const priorIntake = trustedIntake ? readIntake(intake!.body!) : undefined
  const previous = botAuthored(summary) ? summary!.body || "" : ""
  const version = sourceId ? versions.get(sourceId) : undefined
  const trustedReply = version?.author && authoredVersion(version, source?.body, version.author.login, "User")
    ? { login: version.author.login, body: version.body, id: version.id, kind,
        at: version.lastEditedAt || version.createdAt } : undefined
  // Reconcile the decision-maker's replies as a conversation: an explicit correction can
  // arrive during Opus, and a subsequent progress update must not erase a valid answer.
  type ReplyOrigin = { kind: "conversation" | "review" | "inline"; thread?: string; path?: string; root?: string }
  const decisionReplies: { id: string; at: string; body: string; origin: ReplyOrigin }[] = []
  if (intake && priorIntake && waitingOn(priorIntake) !== "ready") {
    const decider = (waitingOn(priorIntake) === "feature" ? owner : pr.user.login).toLowerCase()
    const candidates = [
      ...comments.map(c => ({ id: c.node_id, login: c.user?.login, body: c.body, updated: c.updated_at, origin: { kind: "conversation" as const } })),
      ...reviews.map(r => ({ id: r.node_id, login: r.user?.login, body: r.body, updated: undefined, origin: { kind: "review" as const } })),
      ...threads.flatMap(t => t.comments.nodes.map(c => ({ id: c.id, login: c.author?.login, body: c.body, updated: c.updatedAt,
        origin: { kind: "inline" as const, thread: t.id, path: c.path, root: t.comments.nodes[0]?.body } }))),
    ].filter(c => c.login?.toLowerCase() === decider && c.body?.trim() && !courtesy(c.body) &&
      (!c.updated || Date.parse(c.updated) >= Date.parse(intake.created_at)))
    const bodies = await commentVersions(candidates.map(c => c.id))
    for (const c of candidates) {
      const v = bodies.get(c.id)
      if (!v || !authoredVersion(v, c.body, decider, "User")) continue
      const at = v.lastEditedAt || v.createdAt
      if (Date.parse(at) >= Date.parse(intake.created_at)) decisionReplies.push({ id: v.id, at, body: v.body, origin: c.origin })
    }
    decisionReplies.sort((a, b) => a.at.localeCompare(b.at))
  }
  // Older summaries recorded unresolved items with bare status labels.
  const outstanding = [...previous.matchAll(/^- \*\*(?:blocking|evidence|preference|issue \(blocking\):|question:|question \(maintainer\):)\*\* .+$/gm)].map(
    (m, i) => ({ id: "previous-" + (i + 1), text: m[0] }),
  )
  const relevantThreads = threads
  if (files.length !== pr.changed_files) gaps.push("Incomplete changed-file list")
  for (const f of files) {
    if (
      (f.additions || f.deletions) &&
      (!f.patch ||
        f.patch.split("\n").filter((l) => l.startsWith("+") || l.startsWith("-")).length !==
          f.additions + f.deletions)
    ) {
      gaps.push("Incomplete patch for " + f.filename)
    }
  }
  const conversation = comments.filter((c) => {
    if (c.id === summary?.id || courtesy(c.body)) return false
    if (c.user?.login !== "github-actions[bot]") return true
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
    base: pr.base.sha,
    head: pr.head.sha,
    files: files.map((f) => ({
      path: f.filename,
      previous: f.previous_filename,
      status: f.status,
      patch: f.patch,
    })),
    summaryChecks,
    comments: conversation.map((c) => ({
      id: c.id,
      author: c.user?.login,
      association: c.author_association,
      body: c.body,
      updated: c.updated_at,
    })),
    reviews: reviews
      .filter((r) => r.body || ["CHANGES_REQUESTED", "APPROVED", "DISMISSED"].includes(r.state))
      .map((r) => ({
        id: r.id,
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
  const affected = files.flatMap((f) => [f.filename, f.previous_filename ?? ""])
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
  // An unrelated reply invalidates an Opus verdict, but cannot invalidate an answer to
  // the same intake question about the same scope. Recheck all decision inputs at publication.
  const decisionKey = digest([number, context.base, context.head, context.title, context.body,
    context.author, intake?.id, intake?.body, trustedIntake, trustedReply, decisionReplies, previous])
  return { input, context, intake, intakeComments, summary, previous, outstanding, trustedReply, decisionReplies, decisionKey,
    key: digest(context) + ":" + decisionKey }
}

export function ciStatus(conclusions: (string | null | undefined)[]): Input["ci"] {
  if (!conclusions.length) return "inapplicable"
  if (conclusions.some((c) => c && c !== "success" && c !== "action_required")) return "failed"
  if (conclusions.includes("action_required")) return "awaiting maintainer approval"
  return conclusions.every((c) => c === "success") ? "passed" : "pending"
}
