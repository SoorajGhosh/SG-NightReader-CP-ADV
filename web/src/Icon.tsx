const PATHS = {
  folder: 'M3 6.5A1.5 1.5 0 0 1 4.5 5h4.700l2 2.500h8.300A1.5 1.5 0 0 1 21 9v9a1.5 1.5 0 0 1-1.5 1.500h-15A1.5 1.5 0 0 1 3 18z',
  category: 'M3.5 4.500h8l9 9-7 7-10-10zM7.500 8.500h.01',
  book: 'M6.5 3h11A1.5 1.5 0 0 1 19 4.500v16H7a2 2 0 0 1-2-2v-14A1.5 1.5 0 0 1 6.500 3zM5 18.500a2 2 0 0 1 2-2h12',
  up: 'M12 16V5M7.5 9L12 4.500 16.500 9M5 20h14',
  plus: 'M12 5v14M5 12h14',
  close: 'M6 6l12 12M18 6L6 18',
}
export type IconName = keyof typeof PATHS

export const Icon = ({ name }: { name: IconName }) => (
  <svg class="icon" viewBox="0 0 24 24" aria-hidden="true">
    <path d={PATHS[name]} />
  </svg>
)
