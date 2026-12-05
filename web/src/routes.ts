import { useSyncExternalStore } from 'react'

import type { StageId } from './pages/experimentos/ensaio/etapas'

export type RotaLista = {
  kind: 'list'
  search: string
  source: 'all' | 'local' | 'published'
  order: 'recent' | 'oldest'
  page: number
}
export type RotaDetalhe = {
  kind: 'detail'
  source: 'local' | 'published'
  id: string
  stage: StageId
  returnTo?: string
}
export type RotaExperimento = RotaLista | RotaDetalhe | { kind: 'not-found' }

const base = import.meta.env.BASE_URL.replace(/\/$/, '')
export const rotaListaPadrao: RotaLista = {
  kind: 'list',
  search: '',
  source: 'all',
  order: 'recent',
  page: 1,
}

function caminhoDaAplicacao(caminho: string): string {
  return `${base}${caminho}`
}

export function interpretarRotaExperimento(url: string): RotaExperimento {
  const parsed = new URL(url, 'http://localhost')
  const path = parsed.pathname.startsWith(`${base}/`)
    ? parsed.pathname.slice(base.length)
    : parsed.pathname
  const params = parsed.searchParams
  const match = /^\/experimentos\/(local|publicados)\/([^/]+)$/.exec(path)
  if (match) {
    let id: string
    try {
      id = decodeURIComponent(match[2])
    } catch {
      return rotaListaPadrao
    }
    const requested = params.get('etapa')
    const back = params.get('voltar')
    return {
      kind: 'detail',
      source: match[1] === 'local' ? 'local' : 'published',
      id,
      stage: requested === '02' || requested === '03' || requested === '04' ? requested : '01',
      returnTo: back?.startsWith(caminhoDaAplicacao('/?')) ? back : undefined,
    }
  }
  if (path !== '/experimentos' && path !== '/' && path !== '') return { kind: 'not-found' }
  return {
    kind: 'list',
    search: params.get('busca') ?? '',
    source:
      params.get('origem') === 'local'
        ? 'local'
        : params.get('origem') === 'publicados'
          ? 'published'
          : 'all',
    order: params.get('ordem') === 'antigos' ? 'oldest' : 'recent',
    page: Math.max(1, Number.parseInt(params.get('pagina') ?? '1', 10) || 1),
  }
}

export function urlListaExperimentos(route: RotaLista): string {
  const params = new URLSearchParams()
  if (route.search) params.set('busca', route.search)
  if (route.source !== 'all')
    params.set('origem', route.source === 'published' ? 'publicados' : 'local')
  if (route.order !== 'recent') params.set('ordem', 'antigos')
  if (route.page > 1) params.set('pagina', String(route.page))
  return `${caminhoDaAplicacao('/')}${params.size ? `?${params}` : ''}`
}

export function urlDetalheExperimento(
  source: RotaDetalhe['source'],
  id: string,
  stage: StageId = '01',
  returnTo?: string,
): string {
  const params = new URLSearchParams({ etapa: stage })
  if (returnTo?.startsWith(caminhoDaAplicacao('/?'))) params.set('voltar', returnTo)
  return `${caminhoDaAplicacao(`/experimentos/${source === 'local' ? 'local' : 'publicados'}/${encodeURIComponent(id)}`)}?${params}`
}

export function navegar(url: string, replace = false): void {
  window.history[replace ? 'replaceState' : 'pushState'](null, '', url)
  window.dispatchEvent(new Event('rota-alterada'))
}

function assinarRota(onChange: () => void): () => void {
  window.addEventListener('popstate', onChange)
  window.addEventListener('rota-alterada', onChange)
  return () => {
    window.removeEventListener('popstate', onChange)
    window.removeEventListener('rota-alterada', onChange)
  }
}
function urlAtual(): string {
  return window.location.href
}
export function useRotaExperimento(): RotaExperimento {
  return interpretarRotaExperimento(useSyncExternalStore(assinarRota, urlAtual))
}
