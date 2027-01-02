import type { Item } from './api'

export const join = (...parts: string[]) => parts.filter(Boolean).join('/')
export const nameOf = (path: string) => path.split('/').pop()!
export const folderOf = (path: string) => path.split('/').slice(0, -1).join('/')
export const titleOf = (name: string) => name.replace(/\.epub$/i, '')
export const isEpub = (name: string) => /.\.epub$/i.test(name)
export const sameName = (a: string, b: string) => a.toLowerCase() === b.toLowerCase() // the card ignores case
export const count = (n: number, word: string) => `${n} ${word}${n === 1 ? '' : 's'}`

const compare = new Intl.Collator(undefined, { numeric: true, sensitivity: 'base' }).compare
export const byName = (a: string, b: string) => compare(a, b)
export const inOrder = (items: Item[]) =>
  [...items].sort((a, b) => Number(!!b.folder) - Number(!!a.folder) || byName(a.name, b.name))

/** A name that the SD card accepts. Macs allow more, and store accents apart. */
export function cleanName(name: string): string {
  const [, stem, ending] = /^(.*?)(\.epub)?$/is.exec(name.normalize('NFC'))!
  let clean = stem.replace(/[\x00-\x1f\x7f\\/:*?"<>|]/g, '_').replace(/^[. ]+|[. ]+$/g, '') || 'Book'
  while (new TextEncoder().encode(clean).length > 180) clean = [...clean].slice(0, -1).join('').trimEnd()
  return clean + (ending ?? '')
}

export function sizeText(bytes: number): string {
  const units = ['B', 'KB', 'MB', 'GB']
  let unit = 0
  for (; bytes >= 1000 && unit < 3; unit++) bytes /= 1000
  return `${unit && bytes < 10 ? bytes.toFixed(1) : Math.round(bytes)} ${units[unit]}`
}

/** "Oz 01.epub", "Oz, Vol. 2 - The Marvelous Land.epub" and "Oz #3.epub" are all of "Oz". */
export function seriesOf(name: string): string {
  const match = /^(.+?)[\s._,(\[-]*(?:\b(?:volume|vol|book|part|no|v)[\s._]*|#\s*)?\d{1,3}(?:\.\d)?(?!\d)/i.exec(titleOf(name))
  const series = match?.[1].replace(/[\s._,(\[-]+$/, '') ?? ''
  // A stem that ends in a digit is half of a longer number, such as a year.
  return series.length > 1 && /\p{L}/u.test(series) && !/\d$/.test(series) ? cleanName(series) : ''
}

export type Series = { name: string; books: string[]; exists: boolean }

/** Loose books that seem to belong together, or to a folder that is there already. */
export function findSeries(items: Item[]): Series[] {
  const found = new Map<string, Series>()
  for (const { name, folder } of inOrder(items)) {
    const series = folder ? '' : seriesOf(name)
    if (!series) continue
    const key = series.toLowerCase()
    const home = items.find((i) => i.folder && sameName(i.name, series))
    if (!found.has(key)) found.set(key, { name: home?.name ?? series, books: [], exists: !!home })
    found.get(key)!.books.push(name)
  }
  return [...found.values()].filter((s) => s.exists || s.books.length > 1)
}
