import { execFile } from "node:child_process"
import { mkdtemp, mkdir, readFile, writeFile, rm, rename, symlink, lstat } from "node:fs/promises"
import { tmpdir } from "node:os"
import { join } from "node:path"
import { promisify } from "node:util"
import { test } from "node:test"
import assert from "node:assert/strict"
import { checkoutSource } from "./source.ts"

test("checkout provides complete three-dot patches and isolated source at exact revisions", async (t) => {
  const root = await mkdtemp(join(tmpdir(), "review-source-"))
  t.after(() => rm(root, { recursive: true, force: true }))
  const repo = join(root, "repo")
  const out = join(root, "review")
  await mkdir(repo)
  const exec = promisify(execFile)
  const git = async (...args: string[]) => (await exec("git", ["-C", repo,
    "-c", "user.name=Fixture", "-c", "user.email=fixture@example.test", "-c", "commit.gpgsign=false",
    "-c", "core.hooksPath=/dev/null", ...args])).stdout.trim()
  await git("init", "-b", "main")
  await writeFile(join(repo, "unchanged.ts"), "export const context = 1\n")
  await writeFile(join(repo, "removed.ts"), "deleted\n")
  await writeFile(join(repo, "old name.ts"), "export const renamed = 2\n")
  await git("add", ".")
  await git("commit", "-m", "base")
  const ancestor = await git("rev-parse", "HEAD")
  await git("checkout", "-b", "pr")
  const large = Array.from({ length: 18000 }, (_, i) => `const icon${i} = ${i};`).join("\n") + "\n"
  await writeFile(join(repo, "icons.h"), large)
  const unusual = "new\n\" name.ts"
  await rename(join(repo, "old name.ts"), join(repo, unusual))
  await rm(join(repo, "removed.ts"))
  await writeFile(join(repo, "image.bin"), Buffer.from([0, 1, 2, 3, 0, 4]))
  await symlink("/etc/passwd", join(repo, "outside"))
  await writeFile(join(repo, ".gitattributes"), "*.ts filter=untrusted diff=untrusted\n")
  // Repository-local execution configuration must not cross into the review checkout.
  await git("config", "filter.untrusted.smudge", "touch " + join(root, "executed"))
  await git("config", "diff.untrusted.textconv", "touch " + join(root, "executed"))
  await git("add", ".")
  await git("commit", "-m", "PR")
  const head = await git("rev-parse", "HEAD")
  await git("checkout", "main")
  await writeFile(join(repo, "base-only.ts"), "base advance\n")
  await git("add", ".")
  await git("commit", "-m", "advance base")
  const base = await git("rev-parse", "HEAD")
  // Clear a potential fixture checkout invocation; only reviewer operations count below.
  await rm(join(root, "executed"), { force: true })
  const result = await checkoutSource(repo, base, head, out)
  assert.equal(result.mergeBase, ancestor)
  assert.equal(result.files.find(f => f.path === "icons.h")?.patch.split("\n").filter(l => /^\+const icon/.test(l)).length, 18000)
  assert.equal(result.files.find(f => f.path === unusual)?.previous, "old name.ts")
  assert.equal(result.files.find(f => f.path === "removed.ts")?.status, "removed")
  assert.equal(result.files.find(f => f.path === "image.bin")?.binary, true)
  assert.ok(!result.files.some(f => f.path === "base-only.ts" || f.path === "unchanged.ts"))
  assert.equal(await readFile(join(out, "source/head/icons.h"), "utf8"), large)
  assert.equal(await readFile(join(out, "source/head/unchanged.ts"), "utf8"), "export const context = 1\n")
  assert.equal(await readFile(join(out, "source/base/old name.ts"), "utf8"), "export const renamed = 2\n")
  assert.equal((await lstat(join(out, "source/head/outside"))).isSymbolicLink(), false)
  assert.equal(await readFile(join(out, "source/head/outside"), "utf8"), "/etc/passwd")
  await assert.rejects(lstat(join(root, "executed")), { code: "ENOENT" })
  assert.deepEqual(await checkoutSource(repo, base, head, out), result)
  await assert.rejects(checkoutSource(repo, "--upload-pack=bad", head, out), /Invalid source revision/)
  assert.deepEqual((await checkoutSource(repo, base, base, out)).files, [])
  await assert.rejects(lstat(join(out, "source/head/icons.h")), { code: "ENOENT" })
})
