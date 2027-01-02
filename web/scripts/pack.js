// Puts the built page into one compressed file, which the firmware contains.
import { readdirSync, readFileSync, writeFileSync } from 'node:fs'
import { gzipSync } from 'node:zlib'

const dist = new URL('../dist/', import.meta.url)
const files = readdirSync(new URL('assets/', dist))
const read = (ending) => readFileSync(new URL(`assets/${files.find((f) => f.endsWith(ending))}`, dist), 'utf8')
const page = readFileSync(new URL('index.html', dist), 'utf8')
  .replace(/\s*<(script|link)[^>]*\/assets\/[^>]*>(<\/script>)?/g, '')
  .replace('</head>', () => `<style>${read('.css').trim()}</style></head>`)
  .replace('</body>', () => `<script type="module">${read('.js').trim().replaceAll('</script', '<\\/script')}</script></body>`)
const packed = gzipSync(page, { level: 9 })
writeFileSync(new URL('../../main/web/page.html.gz', import.meta.url), packed)
console.log(`page.html.gz: ${packed.length} bytes`)
