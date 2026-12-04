import { api, target } from "./github.ts"
const { data } = await api.rest.repos.getEnvironment({ ...target, environment_name: "pr-review-quiet" })
const rules = data.protection_rules || []
if (!rules.some(r => r.type === "wait_timer" && "wait_timer" in r && r.wait_timer === 5) ||
    rules.some(r => r.type === "required_reviewers" || r.type === "custom_deployment_protection_rule")) {
  throw Error("Configure pr-review-quiet with a five-minute wait timer and no reviewer or custom protection gates before rollout")
}
