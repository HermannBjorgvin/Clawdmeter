import { mkdir, readFile, writeFile, appendFile, rm } from "node:fs/promises"
import { snapshot } from "./github.ts"
import { intakeOutputSchema, reconcile, waitingOn, type Intake } from "./intake.ts"
import { reviewOutputSchema, assessment, type Assessment } from "./graph.ts"
import { readCursor, unhandled, batchSchema, decisions, type Reply } from "./replies.ts"
import { meaningful, invalidation, addedReplies, type Snapshot } from "./freshness.ts"
import type { Trigger } from "./policy.ts"

export type Plan = {
  snapshot: Snapshot; prior?: Intake; classify: boolean; forceReview: boolean; pendingReplies: Reply[]
}
export type Handoff = {
  plan: Plan; validated: Snapshot; review: Assessment | null; scope?: Intake; reuse: boolean; rejection?: string
}
export const load = async <T>(path: string): Promise<T> => JSON.parse(await readFile(path, "utf8"))
const save = async (path: string, data: unknown) => writeFile(path, JSON.stringify(data, null, 2))
const output = async (data: Record<string, unknown>) => appendFile(process.env.GITHUB_OUTPUT!,
  Object.entries(data).map(([k, v]) => `${k}=${typeof v === "object" ? JSON.stringify(v) : v}\n`).join(""))
export function makePlan(data: Snapshot, trigger: Trigger): Plan {
  const prior = data.context.priorIntake ?? (!data.intake && data.previous.includes(
    `\nIntake checked: \`${data.input.sha}\` · base \`${data.context.base}\`\n`)
    ? reconcile(data.input.sha, data.context.base, { feature: "", split: "" }) : undefined)
  const classify = prior?.head !== data.input.sha || prior?.base !== data.context.base
  const pendingReplies = unhandled(data.replies, readCursor(data.previous)).filter(meaningful)
  const held = prior && waitingOn(prior) !== "ready"
  const forceReview = trigger === "review" || trigger === "activity" && classify || (!prior && !data.previous) || !!(held && classify && trigger === "sync")
  return { snapshot: data, prior, classify, forceReview, pendingReplies }
}
export async function prepare(number: number, trigger: Trigger) {
  const data = await snapshot(number)
  const plan = makePlan(data, trigger)
  await mkdir(".review", { recursive: true })
  for (const file of ["scope-decision.json", "reply-decisions.json", "validation.json", "handoff.json"])
    await rm(".review/" + file, { force: true })
  await save(".review/plan.json", plan)
  await output({ active: data.input.active, triage: data.input.active && !data.input.gaps.length && !!plan.pendingReplies.length,
    classify: plan.classify, usable: data.input.active && !data.input.gaps.length,
    schema: reviewOutputSchema, intakeSchema: intakeOutputSchema, replySchema: batchSchema })
  await save(".review/replies.json", { title: data.context.title, intake: plan.prior,
    previous: data.previous, replies: plan.pendingReplies })
  const { files, ...rest } = data.context
  for (const [i, file] of files.entries()) await writeFile(`.review/patch-${i}.txt`, file.patch || "(No text patch)")
  await save(".review/input.json", { ...rest, code: { head: "source/head", base: "source/base" },
    files: files.map(({ patch, ...f }, i) => ({ ...f, source: `patch-${i}.txt` })) })
}
export async function prepareValidation(number: number) {
  const plan = await load<Plan>(".review/plan.json")
  const current = await snapshot(number, plan.snapshot.context)
  await save(".review/validation.json", current)
  const late = addedReplies(plan.snapshot, current).filter(meaningful)
  await save(".review/late-replies.json", { title: current.context.title, intake: plan.prior, replies: late })
  await output({ triage: !invalidation(plan.snapshot, current) && !!late.length, replySchema: batchSchema })
}
export async function seal() {
  const plan = await load<Plan>(".review/plan.json")
  const validated = await load<Snapshot>(".review/validation.json")
  let rejection = invalidation(plan.snapshot, validated)
  const late = addedReplies(plan.snapshot, validated).filter(meaningful)
  if (!rejection && late.length) {
    const parsed = decisions(JSON.parse(process.env.LATE_JSON || "{}"), late)
    if (parsed.some(r => r.intent === "review") || late.some(r => r.state === "CHANGES_REQUESTED"))
      rejection = "New review input or a maintainer decision arrived during analysis."
  }
  let scope: Intake | undefined
  try { scope = await load<Intake>(".review/scope-decision.json") } catch (err) {
    if ((err as NodeJS.ErrnoException).code !== "ENOENT") throw err
  }
  const review = process.env.REVIEW_JSON ? assessment.parse(JSON.parse(process.env.REVIEW_JSON)) : null
  const handoff: Handoff = { plan, validated, scope, review, reuse: !scope, rejection }
  await save(".review/handoff.json", handoff)
}
export async function publication(number: number) {
  const handoff = await load<Handoff>(".review/handoff.json")
  if (handoff.plan.snapshot.number !== number) throw Error("Review artifact belongs to a different PR")
  const current = await snapshot(number, handoff.plan.snapshot.context)
  const rejection = handoff.rejection || invalidation(handoff.validated, current) ||
    (addedReplies(handoff.validated, current).some(meaningful)
      ? "New discussion arrived after validation; a fresh review is needed." : undefined)
  return { handoff, current, rejection }
}
