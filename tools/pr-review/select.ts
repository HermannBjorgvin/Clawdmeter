import { appendFile, readFile } from "node:fs/promises"
import { api, target } from "./github.ts"
import { excludedPRs, inPilot, type Trigger } from "./policy.ts"

const e = JSON.parse(await readFile(process.env.GITHUB_EVENT_PATH!, "utf8"))
let numbers: number[] = []
let trigger: Trigger = "review"
let commentId = "0"
let kind = "issue"
const event = process.env.GITHUB_EVENT_NAME
let publish = event !== "workflow_dispatch"
const wait = event === "workflow_dispatch" ? e.inputs?.quiet === true || e.inputs?.quiet === "true"
  : !(event === "pull_request_target" && e.action === "review_requested")
switch (event) {
  case "workflow_dispatch": {
    const { mode = "preview", pr = "" } = e.inputs ?? {}
    if (e.inputs?.scope !== undefined || !["preview", "publish"].includes(mode))
      throw Error("Manual review requires one PR and preview or publish mode")
    if (!/^[1-9]\d*$/.test(String(pr).trim())) throw Error("A PR number is required")
    publish = mode === "publish"
    numbers = [Number(pr)]
    break
  }
  case "pull_request_target":
    numbers = [e.pull_request.number]
    trigger = e.action === "review_requested" ? "review" : e.action === "synchronize" ? "sync" : "activity"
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
  default:
    throw Error("Unknown event")
}
if (!numbers.every((n) => Number.isSafeInteger(n) && n > 0) || !/^\d+$/.test(commentId))
  throw Error("Invalid event")
// A relay names one PR, but CI runs can be associated with multiple PRs.
// Never fan out or pick an arbitrary PR from an ambiguous association.
numbers = [...new Set(numbers)]
if (numbers.length > 1) throw Error("Workflow run matches multiple PRs; dispatch a review for one PR explicitly")
numbers = numbers.filter(n => !excludedPRs.has(n))
if (event !== "workflow_dispatch" && process.env.AUTO_REVIEW !== "true")
  numbers = numbers.filter((n) => inPilot(n, process.env.PILOT_PRS || ""))
await appendFile(
  process.env.GITHUB_OUTPUT!,
  `pr=${numbers[0] ?? ""}\ntrigger=${trigger}\nkind=${kind}\ncommentId=${commentId}\npublish=${publish}\nwait=${wait}\n`,
)
