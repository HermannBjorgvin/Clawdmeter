# PR review assistant

Run from this directory with Node 24 or newer.

```sh
npm ci
npm test
npm run typecheck
npm run review-pr -- 307
```

The local command previews intake. Set GH_TOKEN to a read-only GitHub token to include review threads.

Automatic review defaults to off. Once these workflows land on the default branch, dispatch **PR review assistant** with a PR number for a read-only preview. For a live pilot, set the Actions repository variable `CLAWDMETER_PILOT_PRS` to a comma-separated list of PR numbers. Set `CLAWDMETER_AUTO_REVIEW=true` for repo-wide automation. Clear both variables to end automatic review. The reviewer uses the existing CLAUDE_CODE_OAUTH_TOKEN secret.

Newly opened or ready PRs and explicit review requests receive an Opus review. A four-hour sweep picks up eligible open PRs that have no assistant summary. A push only marks an earlier assessment stale. CI events update status. Haiku reads substantive comments in context to decide if the author is ready for review, providing evidence, or still working. Contributors can reply in their own words or use a quote reply.

Live code reviews submit Approve for a complete assessment without blockers, Request changes for a concrete required fix, or Comment for missing evidence, incomplete coverage, or a maintainer decision. The bot reviews the current commit and reports CI separately, including workflows awaiting maintainer approval. To enable formal approvals, select **Allow GitHub Actions to create and approve pull requests** in the repository’s Actions settings. When GitHub denies approval under this setting, the bot records its recommendation in a comment review.

Actionable feedback uses Conventional Comments. Findings with a suitable diff line appear inline. The visible PR highlights summarize material trade-offs such as build cost. A justified scope choice stays with the contributor. The reviewer asks for a maintainer decision when that choice determines how the PR can proceed. The summary keeps unanchored requests visible and groups verified or resolved details in a collapsed section.

The summary comment records the reviewed commit, CI, and findings in readable Markdown. Each run reads GitHub again, including resolved threads and earlier Claude reviews. The maintainer makes the merge decision.
