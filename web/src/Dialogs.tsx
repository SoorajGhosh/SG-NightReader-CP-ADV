import type { ComponentChildren } from 'preact'
import { useEffect, useRef, useState } from 'preact/hooks'
import { api } from './api'
import { byName, folderOf, join } from './books'

function Dialog({ title, onClose, children }: { title: string; onClose: () => void; children: ComponentChildren }) {
  const box = useRef<HTMLDialogElement>(null)
  useEffect(() => box.current?.showModal(), [])
  return (
    <dialog ref={box} aria-label={title} onClose={onClose}>
      <h2>{title}</h2>
      {children}
      <button onClick={onClose}>Cancel</button>
    </dialog>
  )
}

type NameProps = { label: string; action: string; initial?: string; onName: (name: string) => void }

export function NameForm({ label, action, initial, onName }: NameProps) {
  return (
    <form
      class="naming"
      onSubmit={(e) => {
        e.preventDefault()
        const name = String(new FormData(e.currentTarget).get('name')).trim()
        if (name) onName(name)
      }}
    >
      <input name="name" aria-label={label} placeholder={label} defaultValue={initial} maxLength={60} autocomplete="off" />
      <button class="main">{action}</button>
    </form>
  )
}

export const NameDialog = ({ title, onClose, ...form }: NameProps & { title: string; onClose: () => void }) => (
  <Dialog title={title} onClose={onClose}>
    <NameForm {...form} />
  </Dialog>
)

type MoveProps = {
  title: string
  root: string
  here: string
  /** The chosen folders, which cannot go into themselves. */
  moving: string[]
  onClose: () => void
  onMove: (folder: string) => void
}

export function MoveDialog({ title, root, here, moving, onClose, onMove }: MoveProps) {
  const [folders, setFolders] = useState<string[] | null>(null)
  useEffect(() => {
    api.folders().then((found) => setFolders(found.sort(byName)), () => setFolders([]))
  }, [])
  const inside = (folder: string) => moving.some((m) => `${folder}/`.startsWith(`${m}/`))
  const places = folders?.filter((f) => f !== here && !inside(f)) ?? []
  return (
    <Dialog title={title} onClose={onClose}>
      <NameForm label="New folder, such as a series" action="Create and move" onName={(name) => onMove(join(here, name))} />
      <div class="places">
        {here && <button onClick={() => onMove('')}>{root}</button>}
        {places.map((folder) => (
          <button key={folder} onClick={() => onMove(folder)}>
            {folderOf(folder) && <small>{folderOf(folder)} / </small>}
            {folder.split('/').pop()}
          </button>
        ))}
        {!folders && <p>Reading…</p>}
      </div>
    </Dialog>
  )
}
