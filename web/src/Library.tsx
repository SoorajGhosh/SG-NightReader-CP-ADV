import { useCallback, useEffect, useMemo, useRef, useState } from 'preact/hooks'
import { api, messageOf, type Item } from './api'
import { count, findSeries, folderOf, inOrder, join, sizeText, titleOf, type Series } from './books'
import { MoveDialog, NameDialog } from './Dialogs'
import { Icon } from './Icon'
import { fromDrop, fromInput, type Picked } from './picked'

type Props = { root: string; version: number; onAdd: (picked: Picked[], folder: string) => void }

/** The folders and books on the card: adding, moving, and putting a series together. */
export function Library({ root, version, onAdd }: Props) {
  const [path, setPath] = useState('')
  const [items, setItems] = useState<Item[] | null>(null)
  const [categories, setCategories] = useState<string[]>([])
  const [problem, setProblem] = useState('')
  const [working, setWorking] = useState('')
  const [selecting, setSelecting] = useState(false)
  const [chosen, setChosen] = useState<string[]>([])
  const [dialog, setDialog] = useState<'' | 'new' | 'move' | 'rename'>('')
  const [ignored, setIgnored] = useState<string[]>([])

  const load = useCallback(() => {
    let wanted = true
    api.list(path).then(
      (found) => {
        if (!wanted) return
        setItems(inOrder(found))
        if (!path) setCategories(found.filter((i) => i.category).map((i) => i.name))
      },
      (error) => wanted && setProblem(messageOf(error)),
    )
    return () => {
      wanted = false
    }
  }, [path])
  useEffect(load, [load, version])

  // Inside a series the books belong together already.
  const sorting = !path || categories.includes(path)
  const series = useMemo(
    () => (sorting && items ? findSeries(items).filter((s) => !ignored.includes(join(path, s.name))) : []),
    [items, sorting, ignored, path],
  )
  const picked = items?.filter((i) => chosen.includes(i.name)) ?? []

  const open = (next: string) => {
    setItems(next === path ? items : null)
    setProblem('')
    setChosen([])
    setPath(next)
  }
  const toggle = (name: string) => setChosen(chosen.includes(name) ? chosen.filter((n) => n !== name) : [...chosen, name])

  /** Does one change after the other, and tells about those that did not work. */
  const run = async (names: string[], change: (name: string) => Promise<unknown>, first?: () => Promise<unknown>) => {
    const problems: string[] = []
    setDialog('')
    setProblem('')
    setWorking('Working…')
    try {
      await first?.()
      for (const [i, name] of names.entries()) {
        if (names.length > 1) setWorking(`Working: ${i + 1} of ${names.length}…`)
        await change(name).catch((error) => problems.push(`${titleOf(name)}: ${messageOf(error)}`))
      }
    } catch (error) {
      problems.push(messageOf(error))
    }
    const more = problems.length > 3 ? `, and ${problems.length - 3} more` : ''
    setProblem(problems.slice(0, 3).join('. ') + more)
    setWorking('')
    setChosen([])
    load()
  }
  const moveTo = (folder: string, names: string[]) =>
    run(names, (name) => api.move(join(path, name), join(folder, name)), folder ? () => api.makeFolder(folder) : undefined)
  const moveSeries = (s: Series) => moveTo(join(path, s.name), s.books)

  return (
    <DropBox onPicked={(files) => onAdd(files, path)}>
      <nav class="crumbs" aria-label="Folder">
        {['', ...path.split('/').filter(Boolean)].map((name, i, all) => {
          const last = i + 1 === all.length
          return last ? <b key={i}>{name || root}</b> : <button key={i} onClick={() => open(all.slice(1, i + 1).join('/'))}>{name || root}</button>
        })}
      </nav>
      <div class="actions">
        <AddButtons onPicked={(files) => onAdd(files, path)} />
        <button onClick={() => setDialog('new')}>
          <Icon name="plus" /> New folder
        </button>
        {!!items?.length && (
          <button
            aria-pressed={selecting}
            onClick={() => {
              setChosen([])
              setSelecting(!selecting)
            }}
          >
            {selecting ? 'Done' : 'Organise'}
          </button>
        )}
      </div>

      {problem && <p class="alert" role="alert">{problem}</p>}
      {working && <p class="note" role="status">{working}</p>}
      {!working && series.map((s) => (
        <div key={s.name} class="note">
          <p>
            <b>{s.name}</b> {s.exists ? `has a folder. ${count(s.books.length, 'book')} of it ${s.books.length === 1 ? 'is' : 'are'} outside` : `looks like a series of ${s.books.length} books`}.
          </p>
          <button class="main" onClick={() => moveSeries(s)}>{s.exists ? 'Move in' : 'Put in one folder'}</button>
          <button class="round" aria-label={`Leave ${s.name} as it is`} onClick={() => setIgnored([...ignored, join(path, s.name)])}>
            <Icon name="close" />
          </button>
        </div>
      ))}
      {selecting && !working && (
        <div class="note">
          <p>{picked.length ? `${picked.length} selected` : 'Select books or folders'}</p>
          <button disabled={!picked.length} onClick={() => setDialog('move')}>Move to…</button>
          <button disabled={picked.length !== 1 || !picked[0].folder} onClick={() => setDialog('rename')}>Rename folder</button>
          <button
            disabled={!picked.length || picked.some((i) => !i.folder || i.books)}
            onClick={() => run(chosen, (name) => api.deleteFolder(join(path, name)))}
          >
            Delete empty folder
          </button>
        </div>
      )}

      {!items && !problem && <p class="empty">Reading…</p>}
      {items && !items.length && <p class="empty">No books here yet. Add some, or drop them anywhere in this box.</p>}
      <ul>
        {items?.map((item) => (
          <li key={item.name} class={chosen.includes(item.name) ? 'chosen' : ''}>
            {selecting && (
              <input type="checkbox" aria-label={`Select ${titleOf(item.name)}`} checked={chosen.includes(item.name)} onChange={() => toggle(item.name)} />
            )}
            <Row item={item} onClick={item.folder ? () => open(join(path, item.name)) : selecting ? () => toggle(item.name) : undefined} />
          </li>
        ))}
      </ul>

      {dialog === 'new' && (
        <NameDialog
          title="New folder" label="Name, such as a series" action="Create" onClose={() => setDialog('')}
          onName={(name) => run([], async () => {}, () => api.makeFolder(join(path, name)))}
        />
      )}
      {dialog === 'rename' && (
        <NameDialog
          title={`Rename ${picked[0].name}`} label="New name" action="Rename" initial={picked[0].name} onClose={() => setDialog('')}
          onName={(to) => run(chosen, (name) => api.move(join(path, name), join(path, to)))}
        />
      )}
      {dialog === 'move' && (
        <MoveDialog
          title={`Move ${picked.length === 1 ? titleOf(picked[0].name) : `${picked.length} items`} to`}
          root={root} here={path} moving={picked.filter((i) => i.folder).map((i) => join(path, i.name))}
          onClose={() => setDialog('')} onMove={(folder) => moveTo(folder, chosen)}
        />
      )}
      {path && <button class="back" onClick={() => open(folderOf(path))}>Back</button>}
    </DropBox>
  )
}

function Row({ item, onClick }: { item: Item; onClick?: () => void }) {
  const content = (
    <>
      <Icon name={item.category ? 'category' : item.folder ? 'folder' : 'book'} />
      <span>{titleOf(item.name)}</span>
      <small>{item.folder ? (item.books ? count(item.books, 'book') : 'empty') : sizeText(item.size ?? 0)}</small>
    </>
  )
  return onClick ? <button class="row" onClick={onClick}>{content}</button> : <div class="row">{content}</div>
}

function AddButtons({ onPicked }: { onPicked: (picked: Picked[]) => void }) {
  const files = useRef<HTMLInputElement>(null)
  const folder = useRef<HTMLInputElement>(null)
  const take = (e: { currentTarget: HTMLInputElement }) => {
    const picked = fromInput(e.currentTarget.files)
    e.currentTarget.value = ''
    if (picked.length) onPicked(picked)
  }
  const folders = matchMedia('(pointer: fine)').matches // phones cannot pick folders
  return (
    <>
      <button class="main" onClick={() => files.current?.click()}>
        <Icon name="up" /> Add books
      </button>
      {/* No `accept`: some phones then hide .epub files. */}
      <input ref={files} type="file" multiple hidden onChange={take} />
      {folders && <button onClick={() => folder.current?.click()}>Add a folder</button>}
      {folders && <input ref={folder} type="file" hidden {...{ webkitdirectory: true }} onChange={take} />}
    </>
  )
}

function DropBox({ onPicked, children }: { onPicked: (picked: Picked[]) => void; children: preact.ComponentChildren }) {
  const [over, setOver] = useState(0)
  return (
    <section
      class={`library${over ? ' over' : ''}`}
      onDragEnter={() => setOver((n) => n + 1)}
      onDragLeave={() => setOver((n) => Math.max(0, n - 1))}
      onDrop={(e) => {
        setOver(0)
        fromDrop(e.dataTransfer).then((picked) => picked.length && onPicked(picked))
      }}
    >
      {children}
    </section>
  )
}
