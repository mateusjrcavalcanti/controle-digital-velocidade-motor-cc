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
    },
  }
}

export default defineConfig({
  plugins: [react(), tailwindcss(), pluginExperimentosPublicados()],
  base: process.env.GITHUB_ACTIONS ? '/controle-digital-velocidade-motor-cc/' : '/',
  resolve: { alias: { '@': path.resolve(import.meta.dirname, './src') } },
})
