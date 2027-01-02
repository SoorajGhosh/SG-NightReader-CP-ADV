import { count, nameOf, sizeText, titleOf } from './books'
import { Icon } from './Icon'
import type { Upload } from './useUploads'

type Props = { list: Upload[]; stop: (id: number) => void; clear: () => void }

export function Uploads({ list, stop, clear }: Props) {
  const done = list.filter((u) => u.state === 'done').length
  const failed = list.filter((u) => u.state === 'failed').length
  const over = done + failed === list.length
  const title = over ? `${count(done, 'book')} added${failed ? `, ${failed} not` : ''}` : `Adding ${done + failed + 1} of ${list.length}`
  const noteOf = (u: Upload) => {
    if (u.state === 'moving') return `${sizeText(u.done)} of ${sizeText(u.size)}`
    return u.note || [u.state === 'done' ? 'Added' : 'Waiting', u.folder && `in ${nameOf(u.folder)}`].filter(Boolean).join(' ')
  }
  return (
    <section>
      <div class="title">
        <h2 aria-live="polite">{title}</h2>
        {over && <button onClick={clear}>Clear</button>}
      </div>
      <ul class="uploads">
        {list.map((u) => (
          <li key={u.id} class={u.state}>
            <div>
              <b>{titleOf(u.name)}</b>
              <small>{noteOf(u)}</small>
              {u.state === 'moving' && <progress max={u.size || 1} value={u.done} aria-label={`Sending ${titleOf(u.name)}`} />}
            </div>
            {u.state !== 'done' && (
              <button class="round" aria-label={`${u.state === 'failed' ? 'Hide' : 'Stop'} ${titleOf(u.name)}`} onClick={() => stop(u.id)}>
                <Icon name="close" />
              </button>
            )}
          </li>
        ))}
      </ul>
    </section>
  )
}
