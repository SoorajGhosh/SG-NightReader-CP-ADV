export type Item = { name: string; size?: number; folder?: boolean; category?: boolean; books?: number }
export type State = { free: number; books: string }

/** `message` can be shown as it is. Status 0: no answer, -1: stopped by the user. */
export class ApiError extends Error {
  constructor(public status: number, message = '') {
    super(message || (status === -1 ? 'Stopped' : status ? 'The Cardputer could not do it' : 'The connection was lost'))
  }
}
export const messageOf = (error: unknown) => (error instanceof ApiError ? error.message : new ApiError(0).message)

let code = location.hash.slice(1)
export const getCode = () => code
export const setCode = (value: string) => {
  code = value
  history.replaceState(null, '', `#${value}`)
}

type Query = Record<string, string>
const url = (path: string, query: Query = {}) => `/api/${path}?${new URLSearchParams({ ...query, code })}`

const reasonIn = (text: string): string | undefined => {
  try {
    return JSON.parse(text).error
  } catch {
    return undefined
  }
}

async function call<T>(method: string, path: string, query?: Query, seconds = 20): Promise<T> {
  const answer = await fetch(url(path, query), { method, signal: AbortSignal.timeout(seconds * 1000) })
  if (!answer.ok) throw new ApiError(answer.status, reasonIn(await answer.text()))
  return answer.json()
}

export const api = {
  state: () => call<State>('GET', 'state'),
  list: (path: string) => call<{ items: Item[] }>('GET', 'files', { path }).then((r) => r.items),
  folders: () => call<{ folders: string[] }>('GET', 'folders').then((r) => r.folders),
  makeFolder: (path: string) => call('POST', 'folder', { path }),
  deleteFolder: (path: string) => call('DELETE', 'folder', { path }),
  move: (from: string, to: string) => call('POST', 'move', { from, to }, 60),
}

/** XMLHttpRequest, because fetch does not report progress. */
export function upload(path: string, file: File, onProgress: (done: number) => void, signal: AbortSignal) {
  return new Promise<void>((resolve, reject) => {
    const request = new XMLHttpRequest()
    request.open('PUT', url('book', { path }))
    request.setRequestHeader('Content-Type', 'application/octet-stream')
    request.upload.onprogress = (e) => onProgress(e.loaded)
    request.onerror = () => reject(new ApiError(0))
    request.onabort = () => reject(new ApiError(-1))
    request.onload = () =>
      request.status === 200 ? resolve() : reject(new ApiError(request.status, reasonIn(request.responseText)))
    signal.addEventListener('abort', () => request.abort())
    request.send(file)
  })
}
