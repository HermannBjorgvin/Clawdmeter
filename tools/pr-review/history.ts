// Keep this fast path narrow. Anything beyond a standalone courtesy goes to triage.
export function courtesy(body = "") {
  return /^(?:thanks(?: so much| a lot)?|thank you(?: so much)?|cheers|👍|🙏)[!.\s👍🙏]*$/iu.test(
    body.trim(),
  )
}

export function summaryItems(source: string, body: string) {
  const text = body
    .replace(/^## Claude review\s*/i, "")
    .replace(/\n<sub>[^]*?<\/sub>\s*$/i, "")
    .trim()
  // Preserve prose before lists and continuation paragraphs inside numbered findings.
  const sections = text.split(/\n(?=(?:\d+[.)]|[-*])\s)/)
  const blocks = sections.length > 1 ? sections : text.split(/\n\s*\n/)
  return blocks
    .filter((block) => block.trim())
    .map((text, i) => ({ id: source + "#" + (i + 1), text: text.trim() }))
}
