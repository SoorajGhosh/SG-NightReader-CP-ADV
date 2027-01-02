import { useCallback, useEffect, useRef, useState } from 'preact/hooks'
import { api, ApiError, messageOf, upload } from './api'
import { cleanName, isEpub, join, sameName } from './books'
import type { Picked } from './picked'

export type Upload = {
  id: number
  name: string
  folder: string
  size: number
  done: number
  state: 'queued' | 'moving' | 'done' | 'failed'
  note: string
}
type Job = Upload & { file: File; stop: AbortController }

const DEEPEST = 3 // folders in the books folder, as in main/share.c
const BUSY = 503
const sleep = (ms: number) => new Promise((resolve) => setTimeout(resolve, ms))
const isOver = (job: Upload) => job.state === 'done' || job.state === 'failed'

/** Sends books one after the other. `onSaved` is called after each. */
export function useUploads(onSaved: () => void) {
  const jobs = useRef<Job[]>([])
  const working = useRef(false)
  const nextId = useRef(0)
  const saved = useRef(onSaved)
  const [list, setList] = useState<Upload[]>([])
  saved.current = onSaved

  const show = useCallback(() => setList(jobs.current.map(({ file, stop, ...job }) => job)), [])

  const work = useCallback(async () => {
    if (working.current) return
    working.current = true
    const known = new Map<string, string[]>() // names in the folders used so far

    const namesIn = async (folder: string) => {
      if (!known.has(folder)) {
        const levels = folder.split('/')
        if (folder) for (let i = 1; i <= levels.length; i++) await api.makeFolder(levels.slice(0, i).join('/'))
        known.set(folder, (await api.list(folder)).map((item) => item.name))
      }
      return known.get(folder)!
    }
    const send = async (job: Job) => {
      const names = await namesIn(job.folder)
      if (names.some((name) => sameName(name, job.name))) throw new ApiError(409, 'Already in this folder')
      const progress = (done: number) => {
        job.done = Math.min(done, job.size)
        show()
      }
      for (let tries = 0; ; tries++) {
        try {
          await upload(join(job.folder, job.name), job.file, progress, job.stop.signal)
          names.push(job.name)
          return
        } catch (error) {
          if (!(error instanceof ApiError && error.status === BUSY) || tries > 30) throw error // another device is sending
          await sleep(2000)
          if (job.stop.signal.aborted) throw new ApiError(-1)
        }
      }
    }

    for (let job; (job = jobs.current.find((j) => j.state === 'queued')); ) {
      job.state = 'moving'
      show()
      try {
        await send(job)
        job.state = 'done'
        saved.current()
      } catch (error) {
        job.state = 'failed'
        job.note = messageOf(error)
      }
      show()
    }
    working.current = false
  }, [show])

  const add = useCallback(
    (picked: Picked[], into: string) => {
      const ofFolders = picked.some((p) => p.folder)
      for (const { file, folder } of picked) {
        if (ofFolders && !isEpub(file.name)) continue // covers and notes that lie beside the books
        const inner = folder.split('/').filter(Boolean).map(cleanName)
        const target = [...into.split('/').filter(Boolean), ...inner].slice(0, DEEPEST).join('/')
        const good = isEpub(file.name)
        jobs.current.push({
          id: nextId.current++, name: cleanName(file.name), folder: target, size: file.size, done: 0, file,
          state: good ? 'queued' : 'failed', note: good ? '' : 'Only .epub files can be added', stop: new AbortController(),
        })
      }
      show()
      work()
    },
    [show, work],
  )
  const stop = useCallback(
    (id: number) => {
      const job = jobs.current.find((j) => j.id === id)
      if (job?.state === 'moving') job.stop.abort()
      else jobs.current = jobs.current.filter((j) => j.id !== id)
      show()
    },
    [show],
  )
  const clear = useCallback(() => {
    jobs.current = jobs.current.filter((j) => !isOver(j))
    show()
  }, [show])

  const active = list.some((job) => !isOver(job))
  useEffect(() => {
    if (!active) return
    const warn = (e: BeforeUnloadEvent) => e.preventDefault()
    addEventListener('beforeunload', warn)
    return () => removeEventListener('beforeunload', warn)
  }, [active])

  return { list, add, stop, clear }
}
