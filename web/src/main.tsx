import './index.css'

import { StrictMode } from 'react'
import { createRoot } from 'react-dom/client'

import App from './App.tsx'
import { navegar, rotaListaPadrao, urlListaExperimentos } from './routes'

const legado = window.location.hash.match(/^#(\/experimentos(?:\/[^?]+)?(?:\?.*)?)$/)
if (legado) {
  const caminho = legado[1].replace(/^\/experimentos(?=\?|$)/, '/')
  navegar(`${import.meta.env.BASE_URL.replace(/\/$/, '')}${caminho}`, true)
} else if (window.location.pathname === `${import.meta.env.BASE_URL}experimentos`) {
  navegar(`${urlListaExperimentos(rotaListaPadrao)}${window.location.search}`, true)
}

createRoot(document.getElementById('root')!).render(
  <StrictMode>
    <App />
  </StrictMode>,
)

if ('serviceWorker' in navigator && import.meta.env.PROD) {
  void navigator.serviceWorker.register(`${import.meta.env.BASE_URL}service-worker.js`)
}
