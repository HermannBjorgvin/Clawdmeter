import { execFile } from "node:child_process"
import { mkdir, rm } from "node:fs/promises"
import { resolve } from "node:path"
import { promisify } from "node:util"

const exec = promisify(execFile)
const options = [
  "-c", "core.hooksPath=/dev/null", "-c", "core.symlinks=false",
  "-c", "core.autocrlf=false", "-c", "core.attributesFile=/dev/null",
]
const env = {
  ...Object.fromEntries(Object.entries(process.env).filter(([key]) => !key.startsWith("GIT_"))),
  GIT_CONFIG_NOSYSTEM: "1", GIT_CONFIG_GLOBAL: "/dev/null", GIT_TERMINAL_PROMPT: "0",
}
async function git(directory: string, ...args: string[]) {
  const { stdout } = await exec("git", [...options, "-C", directory, ...args], {
    env, maxBuffer: 128 * 1024 * 1024, timeout: 180_000,
  })
  return stdout
}

export type SourceFile = { path: string; previous?: string; status: string; patch: string; binary: boolean }

// No contributor code, hooks, filters or submodules run. The checkout lives separately
// from the trusted workflow, and symlinks become plain files instead of escaping it.
export async function checkoutSource(remote: string, base: string, head: string, directory: string) {
  if (![base, head].every(sha => /^[a-f0-9]{40}$/.test(sha))) throw Error("Invalid source revision")
  const root = resolve(directory)
  const database = resolve(root, "git")
  await mkdir(database, { recursive: true })
  await git(database, "init", "--bare")
  await git(database, "fetch", "--no-tags", "--no-recurse-submodules", "--", remote, base, head)
  const mergeBase = (await git(database, "merge-base", base, head)).trim()
  const diffOptions = ["--no-ext-diff", "--no-textconv", "--no-color", "--find-renames", "--ignore-submodules=none"]
  const [names, diff] = await Promise.all([
    git(database, "diff", ...diffOptions, "--name-status", "-z", mergeBase, head, "--"),
    git(database, "diff", ...diffOptions, "--full-index", "--src-prefix=a/", "--dst-prefix=b/", mergeBase, head, "--"),
  ])
  const tokens = names.split("\0")
  tokens.pop()
  const patches = diff ? diff.split(/(?=^diff --git )/m) : []
  const files: SourceFile[] = []
  const statuses: Record<string, string> = { A: "added", D: "removed", M: "modified", R: "renamed", C: "copied", T: "changed" }
  while (tokens.length) {
    const status = tokens.shift()![0]!
    const first = tokens.shift()
    const renamed = status === "R" || status === "C"
    const path = renamed ? tokens.shift() : first
    const patch = patches[files.length]
    if (!path || !statuses[status] || !patch?.startsWith("diff --git ")) throw Error("Incomplete Git diff")
    files.push({ path, ...(renamed ? { previous: first } : {}), status: statuses[status]!, patch,
      binary: /^Binary files /m.test(patch) })
  }
  if (files.length !== patches.length) throw Error("Mismatched Git diff and changed-file list")
  await rm(resolve(root, "source"), { recursive: true, force: true })
  await git(database, "worktree", "prune")
  await git(database, "worktree", "add", "--detach", resolve(root, "source/head"), head)
  await git(database, "worktree", "add", "--detach", resolve(root, "source/base"), mergeBase)
  return { mergeBase, files }
}

export const source = {
  read: async (repository: string, base: string, head: string) => {
    if (!/^[\w.-]+\/[\w.-]+$/.test(repository)) throw Error("Invalid GitHub repository")
    return checkoutSource(`https://github.com/${repository}.git`, base, head, ".review")
  },
}
