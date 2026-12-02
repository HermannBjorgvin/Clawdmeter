# PR review assistant

Run from this directory with Node 24 or newer.

```sh
npm ci
npm test
npm run typecheck
npm run review-pr -- 307
```

The local command previews intake. Set GH_TOKEN to a read-only GitHub token to include review threads.

Code comes from a separate Git checkout of the exact PR head, with complete patches against its merge base and both trees available under `.review/source/`. GitHub's APIs supply discussion, review history, CI and publication. Git fetches the public repository without storing credentials. Contributor hooks, filters, submodules and build commands are not executed; symlinks are materialized as plain files containing their targets. The models have only Read, Glob, Grep and structured output tools. Binary files and unfetched submodules still require the reviewer to report any coverage limitations. Git failures stop the run rather than falling back to partial API patches.

Automatic review defaults to off. Once these workflows land on the default branch, dispatch **PR review assistant** with a PR number for a read-only preview. For a live pilot, set the Actions repository variable `CLAWDMETER_PILOT_PRS` to a comma-separated list of PR numbers. Set `CLAWDMETER_AUTO_REVIEW=true` for repo-wide automation. Clear both variables to end automatic review. The reviewer uses the existing CLAUDE_CODE_OAUTH_TOKEN secret.

The manual trigger on the default branch accepts `scope=single` (with `pr`) or `scope=all` (all open, non-draft PRs; leave `pr` blank). `mode=preview` is the default and writes results only to workflow logs. Choose `mode=publish` to post intake questions, reviews and summaries. Manual runs bypass the pilot allowlist without enabling automatic review, and request a fresh review even when a summary exists; pending intake decisions still apply. Backlog runs process at most two PRs concurrently. The scheduled sweep remains available for retries.

```sh
# Preview one PR (existing invocations remain valid).
gh workflow run pr-review-assistant.yml --ref main -f pr=136
# Preview the backlog; change mode to publish to post the results.
gh workflow run pr-review-assistant.yml --ref main -f scope=all -f mode=preview
```

New PRs, ready PRs, review requests and the first four-hour sweep go through Sonnet intake before Opus. Intake compares the description with the diff. Routine fixes and board ports can proceed directly. New product features from other authors wait for the repository owner's decision. The owner's authorship counts as feature approval, based on GitHub's PR author identity; code review can still raise unresolved architecture choices and testing needs. Independently shippable changes can prompt a specific split suggestion. The author can decline it in ordinary language. A feature decision comes before a split question. The separate welcome workflow labels outside contributions and links related work when available.

The assistant posts one comment per intake question and updates that comment when its status changes. Standalone courtesies skip the models. Haiku interprets other replies, including progress, review evidence and independent feature and split decisions. Only the owner can accept a feature; either the owner or PR author can settle a split. An explicit reply such as "Approved, no need to split" can settle both recorded gates at once, even before the split question is displayed. Feature approval alone does not imply agreement to keep changes together. Verified reply history retains each commenter's latest explicit decisions without attributing someone else's approval to them. A partial feature approval holds the submitted scope for revision. Changes to a held PR get fresh intake. Settled decisions carry forward for the same scope. A push to a previously reviewed PR marks its assessment stale until the next review. CI events only refresh status.

Live code reviews submit Approve for a complete assessment without blockers, Request changes for a concrete required fix, or Comment for missing evidence, incomplete coverage, or a maintainer decision. The bot reviews the current commit. CI appears on its own status line and does not change the code verdict or headline review status; the maintainer handles CI approval and results separately. To enable formal approvals, select **Allow GitHub Actions to create and approve pull requests** in the repository’s Actions settings. When GitHub denies approval under this setting, the bot records its recommendation in a comment review.

Actionable feedback uses Conventional Comments. Findings with a suitable diff line appear inline. The visible PR highlights summarize material trade-offs such as build cost. A justified scope choice stays with the contributor. The reviewer asks for a maintainer decision when that choice determines how the PR can proceed. The summary keeps unanchored requests visible and groups verified or resolved details in a collapsed section.

A merge recommendation mentions the repository owner in the posted review body, including the comment fallback when formal approvals are disabled. Replaying an identical verdict for the same revision does not post another review. Routine CI/status refreshes only update the summary and do not send another mention.

The summary comment records the reviewed commit, CI, and findings in readable Markdown. Each run reads GitHub again, including resolved threads and earlier Claude reviews. The maintainer makes the merge decision.
