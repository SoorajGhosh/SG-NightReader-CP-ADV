import { defineConfig } from 'vite'

// `npm run dev` passes requests on to the simulator (SERVE=1 sim/out/sim ...).
export default defineConfig({
  build: { target: 'es2020', modulePreload: false, assetsInlineLimit: 0 },
  server: { proxy: { '/api': 'http://localhost:8080' } },
})
