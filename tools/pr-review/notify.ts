import { api, target } from "./github.ts"
import { excludedPRs } from "./policy.ts"
export async function notify(number: number, reason: string) {
  if (excludedPRs.has(number)) return
  const { data: pr } = await api.rest.pulls.get({ ...target, pull_number: number })
  if (pr.state !== "open" || pr.draft) return
  const run = process.env.GITHUB_RUN_ID || "local"
  const attempt = process.env.GITHUB_RUN_ATTEMPT || "1"
  const marker = `<!-- review-attention:${run}:${attempt} -->`
  const comments = await api.paginate(api.rest.issues.listComments, { ...target, issue_number: number, per_page: 100 })
  if (comments.some(c => c.user?.login === "github-actions[bot]" && c.body?.endsWith(marker))) return
  const link = process.env.GITHUB_RUN_ID ? ` [Workflow run](https://github.com/${target.owner}/${target.repo}/actions/runs/${run}).` : ""
  await api.rest.issues.createComment({ ...target, issue_number: number,
    body: `@${target.owner} — the review needs attention.\n\n${reason}\n\nTo retry, reply in the PR conversation with **“Please review again”**, or manually run **PR review assistant** for this pull request in **publish** mode.${link}\n\n${marker}` })
}
