import fs from 'node:fs'
import path from 'node:path'

import tailwindcss from '@tailwindcss/vite'
import react from '@vitejs/plugin-react'
import { defineConfig } from 'vitest/config'

const caminhoPublicados = path.resolve(import.meta.dirname, '../data/publicados.json')

function pluginExperimentosPublicados() {
  return {
    name: 'experimentos-publicados-local',
    configureServer(server: {
      middlewares: {
        use: (
          route: string,
          handler: (
            req: unknown,
            res: {
              setHeader: (key: string, value: string) => void
              end: (body?: string | Buffer) => void
            },
            next: () => void,
          ) => void,
        ) => void
      }
    }) {
      server.middlewares.use('/experimentos.json', (_req, res) => {
        res.setHeader('Content-Type', 'application/json')
        res.end(fs.readFileSync(caminhoPublicados))
      })
    },
    closeBundle() {
      fs.copyFileSync(
        caminhoPublicados,
        path.resolve(import.meta.dirname, 'dist/experimentos.json'),
      )
      fs.copyFileSync(
        path.resolve(import.meta.dirname, 'dist/index.html'),
        path.resolve(import.meta.dirname, 'dist/404.html'),
      )
      const dist = path.resolve(import.meta.dirname, 'dist')
      const files = fs.readdirSync(path.join(dist, 'assets')).map((file) => `assets/${file}`)
      const base = process.env.GITHUB_ACTIONS ? '/controle-digital-velocidade-motor-cc/' : '/'
      const precache = [
        'index.html',
        '404.html',
        'experimentos.json',
        'manifest.webmanifest',
        'icon.svg',
        ...files,
      ].map((file) => `${base}${file}`)
      const cacheName = `controle-motor-${Date.now()}`
      fs.writeFileSync(
        path.join(dist, 'service-worker.js'),
        `const CACHE = ${JSON.stringify(cacheName)};
const FILES = ${JSON.stringify(precache)};
self.addEventListener('install', event => {
  event.waitUntil(caches.open(CACHE).then(cache => cache.addAll(FILES)).then(() => self.skipWaiting()));
});
self.addEventListener('activate', event => {
  event.waitUntil(caches.keys().then(keys => Promise.all(keys.filter(key => key.startsWith('controle-motor-') && key !== CACHE).map(key => caches.delete(key)))).then(() => self.clients.claim()));
});
self.addEventListener('fetch', event => {
  if (event.request.method !== 'GET') return;
  const url = new URL(event.request.url);
  if (url.origin !== self.location.origin || !url.pathname.startsWith(${JSON.stringify(base)})) return;
  event.respondWith(fetch(event.request).then(response => {
    if (response.ok) {
      const copy = response.clone();
      caches.open(CACHE).then(cache => cache.put(event.request, copy));
    }
    return response;
  }).catch(() => caches.match(event.request).then(cached => cached || (event.request.mode === 'navigate' ? caches.match(${JSON.stringify(`${base}index.html`)}) : Response.error()))));
});
`,
      )
    },
  }
}

export default defineConfig({
  plugins: [react(), tailwindcss(), pluginExperimentosPublicados()],
  base: process.env.GITHUB_ACTIONS ? '/controle-digital-velocidade-motor-cc/' : '/',
  resolve: { alias: { '@': path.resolve(import.meta.dirname, './src') } },
})
