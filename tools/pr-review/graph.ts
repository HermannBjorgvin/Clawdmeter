import { Annotation, END, START, StateGraph } from "@langchain/langgraph"
import { z } from "zod"

export const assessment = z.object({
  complete: z.boolean(),
  summary: z.string().min(1).max(1500),
  findings: z.array(
    z.object({
      thread: z.string().max(100),
      status: z.enum(["fixed", "justified", "blocking", "needs_evidence", "verified", "highlight", "preference", "nit"]),
      detail: z.string().min(1).max(800),
      path: z.string().max(300),
      line: z.number().int().nonnegative(),
    }),
  ),
})
// Claude Code validates --json-schema with a draft-07 validator.
export const reviewOutputSchema = z.toJSONSchema(assessment, { target: "draft-7" })

export type Assessment = z.infer<typeof assessment>
export interface Input {
  active: boolean
  sha: string
  ci: "passed" | "pending" | "failed" | "awaiting maintainer approval" | "inapplicable"
  gaps: string[]
  threads: string[]
}
const State = Annotation.Root({
  input: Annotation<Input>(),
  review: Annotation<Assessment | null>(),
  outcome: Annotation<string>(),
})

export const graph = new StateGraph(State)
  .addNode("reconcile", ({ input, review }) => {
    if (!review?.complete || input.threads.some((id) => !review.findings.some((f) => f.thread === id))) {
      return { outcome: "Review incomplete" }
    }
    if (review.findings.some((f) => f.status === "blocking"))
      return { outcome: "Changes requested" }
    if (review.findings.some((f) => f.status === "needs_evidence"))
      return { outcome: "Contributor follow-up" }
    if (review.findings.some((f) => f.status === "preference"))
      return { outcome: "Maintainer decision needed" }
    return { outcome: "Recommend merge" }
  })
  .addNode("inactive", () => ({ outcome: "Inactive" }))
  .addNode("incomplete", () => ({ outcome: "Review incomplete" }))
  .addNode("requestReview", () => ({ outcome: "Review needed" }))
  .addConditionalEdges(
    START,
    ({ input, review }) => {
      if (!input.active) return "inactive"
      if (input.gaps.length) return "incomplete"
      return review ? "reconcile" : "requestReview"
    },
    ["inactive", "incomplete", "requestReview", "reconcile"],
  )
  .addEdge("reconcile", END)
  .addEdge("inactive", END)
  .addEdge("incomplete", END)
  .addEdge("requestReview", END)
  .compile()
