/** A file that the user chose, and the folders it was in when a whole folder was chosen. */
export type Picked = { file: File; folder: string }

const withoutName = (path: string) => path.split('/').slice(0, -1).join('/')

export const fromInput = (list: FileList | null): Picked[] =>
  [...(list ?? [])].map((file) => ({ file, folder: withoutName(file.webkitRelativePath) }))

async function inside(entry: FileSystemEntry): Promise<Picked[]> {
  if (entry.isFile) {
    const file = await new Promise<File>((resolve, reject) => (entry as FileSystemFileEntry).file(resolve, reject))
    return [{ file, folder: withoutName(entry.fullPath.slice(1)) }]
  }
  const reader = (entry as FileSystemDirectoryEntry).createReader()
  const picked: Picked[] = []
  for (;;) {
    const entries = await new Promise<FileSystemEntry[]>((resolve, reject) => reader.readEntries(resolve, reject)) // 100 at a time
    if (!entries.length) return picked
    for (const next of entries) picked.push(...(await inside(next)))
  }
}

export async function fromDrop(data: DataTransfer | null): Promise<Picked[]> {
  const entries = [...(data?.items ?? [])].map((item) => item.webkitGetAsEntry()).filter((e): e is FileSystemEntry => !!e)
  return (await Promise.all(entries.map(inside))).flat()
}
