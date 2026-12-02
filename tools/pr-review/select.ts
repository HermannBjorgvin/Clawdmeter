import { appendFile, readFile } from "node:fs/promises"
import { api, target } from "./github.ts"
import { inPilot, type Trigger } from "./policy.ts"

const e = JSON.parse(await readFile(process.env.GITHUB_EVENT_PATH!, "utf8"))
let numbers: number[] = []
let trigger: Trigger = "review"
let commentId = "0"
let kind = "issue"
const event = process.env.GITHUB_EVENT_NAME
let publish = event !== "workflow_dispatch"
async function openPullRequests() {
  return (await api.paginate(api.rest.pulls.list, { ...target, state: "open", per_page: 100 }))
    .filter((p) => !p.draft)
    .map((p) => p.number)
}
switch (event) {
  case "workflow_dispatch": {
    // Omitted inputs preserve the existing single-PR, read-only CLI invocation.
    const { scope = "single", mode = "preview", pr = "" } = e.inputs ?? {}
    if (!["single", "all"].includes(scope) || !["preview", "publish"].includes(mode))
      throw Error("Invalid manual review scope or mode")
    publish = mode === "publish"
    if (scope === "all") {
      if (String(pr).trim()) throw Error("Leave the PR number blank when scope is all")
      numbers = await openPullRequests()
    } else {
      if (!/^[1-9]\d*$/.test(String(pr).trim())) throw Error("A PR number is required when scope is single")
      numbers = [Number(pr)]
    }
    break
  }
  case "pull_request_target":
    numbers = [e.pull_request.number]
    if (e.action === "synchronize") trigger = "sync"
    break
  case "issue_comment":
    if (e.issue.pull_request && e.comment.user.type !== "Bot") numbers = [e.issue.number]
    trigger = "comment"
    commentId = String(e.comment.id)
    break
  case "workflow_run": {
    const run = e.workflow_run
    trigger = "ci"
    numbers = run.pull_requests.map((p: { number: number }) => p.number)
    if (!numbers.length && run.head_repository?.owner?.login && run.head_branch) {
      const head = run.head_repository.owner.login + ":" + run.head_branch
      const matching = await api.paginate(api.rest.pulls.list, {
        ...target,
        state: "open",
        head,
        per_page: 100,
      })
      numbers = matching.filter((p) => p.head.sha === run.head_sha).map((p) => p.number)
    }
    if (run.name === "PR review conversation") {
      const match = /^PR (\d+) (pull_request_review_comment|pull_request_review) (\d+)$/.exec(
        run.display_title,
      )
      if (
        !match ||
        run.path !== ".github/workflows/pr-review-signal.yml" ||
        run.event !== match[2] ||
        run.conclusion !== "success"
      ) {
        numbers = []
        break
      }
      // Only accept a comment hint for a PR independently associated with this run by GitHub.
      numbers = numbers.filter((n) => n === Number(match[1]))
      trigger = "comment"
      kind = match[2] === "pull_request_review" ? "review" : "inline"
      commentId = match[3]
    }
    break
  }
  case "schedule":
    trigger = "sweep"
    numbers = await openPullRequests()
    break
  default:
    throw Error("Unknown event")
}
if (!numbers.every((n) => Number.isSafeInteger(n) && n > 0) || !/^\d+$/.test(commentId))
  throw Error("Invalid event")
if (event !== "workflow_dispatch" && process.env.AUTO_REVIEW !== "true")
  numbers = numbers.filter((n) => inPilot(n, process.env.PILOT_PRS || ""))
await appendFile(
  process.env.GITHUB_OUTPUT!,
  `prs=${JSON.stringify(numbers)}\ntrigger=${trigger}\nkind=${kind}\ncommentId=${commentId}\npublish=${publish}\n`,
)
