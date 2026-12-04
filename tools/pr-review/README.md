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

Every workflow run handles one PR. Manual dispatch on the default branch requires `pr` and accepts `mode=preview` (the default, logs only) or `mode=publish` (posts intake questions, reviews and summaries). Manual runs bypass the pilot allowlist but respect the parked-PR exclusions in `policy.ts`: #136, #191 and #242. There is no bulk dispatch, PR matrix or scheduled sweep. Automatic events remain gated by the rollout variables.

```sh
# Preview one PR; this runs the applicable models but does not publish.
gh workflow run pr-review-assistant.yml --ref main -f pr=307
# Publish the review for that PR.
gh workflow run pr-review-assistant.yml --ref main -f pr=307 -f mode=publish
```

Automatic activity passes through the `pr-review-quiet` environment, which must have a **five-minute wait timer**, no required reviewers and no custom protection rules. `check-wait.ts` verifies this before queueing. Its per-PR concurrency group cancels an older waiting job when another event arrives. This uses GitHub's native environment timer, without polling or an idle runner; `deployment: false` avoids deployment records. Manual dispatch and GitHub review requests bypass the quiet period by default. Dispatch with `quiet=true` to exercise the same quiet gate manually, including cancellation of superseded waiting runs. The separate execution queue (`queue: max`) serializes analysis and publication for each PR without canceling an active review or dropping an explicit request. Different PRs run independently.

Before rollout, configure that environment and explicitly allow this workflow's `pull_request_target` event in the applicable Actions event policy. Enable the pilot or automatic variable only after testing the quiet gate on GitHub. Startup policy failures occur before jobs exist, so this workflow cannot post a failure notification for them.

Every eligible event reads authenticated conversation, formal-review and inline-reply history. A versioned checkpoint in the summary tracks successfully handled replies, including edits and replies with matching timestamps. If the inline relay needs fork approval, the next eligible event or targeted manual run can recover its missed replies without waiting for the relay. Resolving a thread alone does not trigger Actions. Enabling automation alone does not wake dormant PRs: dispatch each desired PR separately. There is no background recovery sweep or automatic failure-retry loop.

New PRs, ready PRs and review requests go through Sonnet intake before Opus. Intake compares the description with the diff. Routine fixes and board ports can proceed directly. New product features from other authors wait for the repository owner's decision. The owner's authorship counts as feature approval, based on GitHub's PR author identity; code review can still raise unresolved architecture choices and testing needs. Independently shippable changes can prompt a specific split suggestion. The author can decline it in ordinary language. A feature decision comes before a split question. The separate welcome workflow labels outside contributions and links related work when available.

The assistant posts one comment per intake question and updates that comment when its status changes. Standalone courtesies skip the reply classifier. Haiku interprets other replies as one batch with an exact ID-to-decision mapping, including progress, review evidence and independent feature and split decisions. Only the owner can accept a feature; either the owner or PR author can settle a split. An explicit reply such as "Approved, no need to split" can settle both recorded gates at once, even before the split question is displayed. Feature approval alone does not imply agreement to keep changes together. Verified reply history retains each commenter's explicit decisions in timestamp order without attributing someone else's approval to them. A partial feature approval holds the submitted scope for revision. Changes to a held PR get fresh intake. Settled decisions carry forward for the same scope. A push to a previously reviewed PR marks its assessment stale until the next review; it does not run Opus on every push. CI events refresh status and can recover pending replies, but CI results never request a code review by themselves.

The read-only `analyze` job uses Haiku with low effort for replies, Sonnet with low effort for intake and Opus with medium effort for code review. `normalize.ts` validates reply coverage; `gate.ts` applies decisions using GitHub actor identities. Natural-language requests such as "Please review again" request code review through intake, never bypassing scope approval. After analysis, `runtime.ts` reloads metadata using the original checkout's file list and patches, and optionally classifies newly arrived replies with Haiku. New substantive input, changed code/scope, edits or deletions hold publication; ordinary progress can pass. The handoff artifact contains the original review and validated metadata.

The write-enabled `finish` job contains no model. It receives `contents: write` because GitHub requires that permission, together with `pull-requests: write`, to resolve review threads. The caller permits that ceiling; `analyze` explicitly retains read-only permissions. No separate credential is used. `run.ts` checks the handoff against fresh metadata and `publish.ts` posts it using the saved patches, without fetching source or rebuilding the diff. A substantive reply arriving after final classification conservatively holds publication. A failed-jobs rerun uses the same artifact name as the successful analysis; artifacts expire after one day, after which a new per-PR dispatch is needed. Failures, incomplete assessments and held publication mention the owner with a workflow link and natural-language/manual retry instructions. Failed and incomplete work does not acknowledge pending replies as handled.

Live code reviews submit Approve for a complete assessment without blockers, Request changes for a concrete required fix, or Comment for missing evidence, incomplete coverage, or a maintainer decision. The bot reviews the current commit. CI appears on its own status line and does not change the code verdict or headline review status; the maintainer handles CI approval and results separately. To enable formal approvals, select **Allow GitHub Actions to create and approve pull requests** in the repository’s Actions settings. When GitHub denies approval under this setting, the bot records its recommendation in a comment review.

Actionable feedback uses Conventional Comments. Findings with a suitable diff line appear inline. The visible PR highlights summarize material trade-offs such as build cost. A justified scope choice stays with the contributor. The reviewer asks for a maintainer decision when that choice determines how the PR can proceed. The summary keeps unanchored requests visible and groups verified or resolved details in a collapsed section.

A merge recommendation mentions the repository owner in the posted review body, including the comment fallback when formal approvals are disabled. Replaying an identical verdict for the same revision does not post another review. Routine CI/status refreshes only update the summary and do not send another mention.

The summary comment records the reviewed commit, CI, and findings in readable Markdown. Stale assessments are collapsed beneath a clear current status. Each run reads GitHub again, including resolved threads and earlier Claude reviews. A complete review resolves its own or identifiable legacy Claude bot threads only when all findings for that thread are fixed or justified; human and unrelated automation threads stay untouched. A specific GitHub integration-access denial during thread resolution produces a warning and links to the threads left open, while the review summary and handled-reply checkpoint still publish. Unexpected resolution errors remain failures. The maintainer makes the merge decision.
