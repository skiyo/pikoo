// SPDX-License-Identifier: Apache-2.0
// Parse tracked diagrams without running Markdown examples or loading a browser.
import {execFileSync} from 'node:child_process'
import {readFileSync} from 'node:fs'
import {JSDOM} from 'jsdom'

const {window} = new JSDOM('<html><body></body></html>')
for (const name of ['window','document','HTMLElement','Element','SVGElement','Node','DOMParser','XMLSerializer'])
  globalThis[name] = window[name]
const {default: mermaid} = await import('mermaid')
mermaid.initialize({startOnLoad: false, securityLevel: 'strict'})

// Negative control keeps the job from reporting success if the parser
// is replaced with a no-op or starts swallowing syntax errors.
let rejected = false
try { await mermaid.parse('flowchart LR\n  A --> B{broken\n  B --> C') }
catch { rejected = true }
if (!rejected) throw new Error('Mermaid accepted the malformed control diagram')

let count = 0
const files = execFileSync('git', ['ls-files', '-z', '*.md'], {encoding: 'utf8'})
for (const file of files.split('\0').filter(Boolean)) {
  const text = readFileSync(file, 'utf8')
  for (const match of text.matchAll(/^ {0,3}(\x60{3,}|~{3,})mermaid[ \t]*\r?\n([\s\S]*?)^ {0,3}\1[ \t]*\r?$/gm)) {
    const line = text.slice(0, match.index).split('\n').length
    try {
      await mermaid.parse(match[2])
      count++
    } catch (err) {
      console.error(file + '#L' + line, err.message.slice(0,300))
      process.exitCode = 1
    }
  }
}
if (!count) throw new Error('No diagrams found')
console.log(count + ' Mermaid diagrams parsed')
window.close()
