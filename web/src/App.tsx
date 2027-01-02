import { useEffect, useState } from 'preact/hooks'
import { api, ApiError, getCode, setCode, type State } from './api'
import { sizeText } from './books'
import { Library } from './Library'
import { Uploads } from './Uploads'
import { useUploads } from './useUploads'

const POLL_MS = 5000

/** Asks the Cardputer now and then whether it is still there. Wi-Fi goes off when no page has asked for a while. */
function useCardputer(ready: boolean, version: number, onRefused: () => void) {
  const [state, setState] = useState<State | null>(null)
  const [lost, setLost] = useState(false)
  useEffect(() => {
    if (!ready) return
    let current = true
    const ask = async () => {
      if (document.visibilityState !== 'visible') return
      try {
        const next = await api.state()
        if (!current) return
        setState(next)
        setLost(false)
      } catch (error) {
        if (!current) return
        if (error instanceof ApiError && error.status === 403) onRefused()
        else setLost(true)
      }
    }
    ask()
    const timer = setInterval(ask, POLL_MS)
    document.addEventListener('visibilitychange', ask)
    return () => {
      current = false
      clearInterval(timer)
      document.removeEventListener('visibilitychange', ask)
    }
  }, [ready, version])
  return { state, lost }
}

export function App() {
  const [ready, setReady] = useState(getCode().length === 6)
  const [wrong, setWrong] = useState(false)
  const [version, setVersion] = useState(0)
  const uploads = useUploads(() => setVersion((v) => v + 1))
  const { state, lost } = useCardputer(ready, version, () => {
    setWrong(true)
    setReady(false)
  })

  useEffect(() => {
    // A file dropped beside the list must not replace the page.
    const ignore = (e: DragEvent) => e.preventDefault()
    addEventListener('dragover', ignore)
    addEventListener('drop', ignore)
  }, [])

  if (!ready)
    return (
      <CodeForm
        wrong={wrong}
        onCode={(code) => {
          setCode(code)
          setReady(true)
        }}
      />
    )
  return (
    <main>
      <header>
        <h1>SG-NightReader</h1>
        <p>{state ? `${sizeText(state.free)} free` : 'Connecting…'}</p>
      </header>
      {lost && (
        <p class="alert" role="alert">
          The Cardputer does not answer. Is its Wi-Fi screen still open, and are you on the same Wi-Fi?
        </p>
      )}
      {uploads.list.length > 0 && <Uploads {...uploads} />}
      {state && <Library root={state.books} version={version} onAdd={uploads.add} />}
    </main>
  )
}

function CodeForm({ wrong, onCode }: { wrong: boolean; onCode: (code: string) => void }) {
  const [text, setText] = useState('')
  const digits = text.replace(/\D/g, '').slice(0, 6)
  return (
    <main class="code">
      <h1>SG-NightReader</h1>
      <form
        onSubmit={(e) => {
          e.preventDefault()
          if (digits.length === 6) onCode(digits)
        }}
      >
        <label for="code">Type the 6 digits on the Cardputer's screen</label>
        <input id="code" inputMode="numeric" autocomplete="off" autofocus placeholder="000 000" value={text} onInput={(e) => setText(e.currentTarget.value)} />
        {wrong && <p class="alert" role="alert">That code is not right. There is a new one each time Wi-Fi starts.</p>}
        <button class="main" disabled={digits.length !== 6}>Open</button>
      </form>
    </main>
  )
}
