import { Eye, Plus, Upload } from 'lucide-react'
import { useMemo } from 'react'

import { Badge } from '@/components/ui/badge'
import { Button } from '@/components/ui/button'
import { Card, CardContent, CardDescription, CardHeader, CardTitle } from '@/components/ui/card'
import { Input } from '@/components/ui/input'
import { Label } from '@/components/ui/label'
import { Separator } from '@/components/ui/separator'
import type { Experiment } from '@/data/experimentos-locais'
import type { EntradaPublicada } from '@/data/publicados'
import { navegar, type RotaLista, urlDetalheExperimento, urlListaExperimentos } from '@/routes'

interface Props {
  local: Experiment[]
  published: EntradaPublicada[]
  route: RotaLista
  onNew: () => void
  onImport: (file: File | undefined) => void
}

type Linha = {
  key: string
  id: string
  title: string
  startedAt: string
  origin: string
  state: string
  source: 'local' | 'published'
}
const TAMANHO_PAGINA = 10
const classeSelecao =
  'flex h-9 w-full rounded-md border border-input bg-transparent px-3 py-1 text-sm shadow-xs outline-none focus-visible:border-ring focus-visible:ring-[3px] focus-visible:ring-ring/50 dark:bg-input/30'

export function PaginaListaExperimentos({ local, published, route, onNew, onImport }: Props) {
  const conclusion = published.find((item) => item.decision === 'accept' && item.summary)
  const linhas = useMemo<Linha[]>(
    () => [
      ...local.map((item) => ({
        key: `local:${item.id}`,
        id: item.id,
        title: `Experimento ${item.id.slice(0, 8)}`,
        startedAt: item.startedAt,
        origin: item.origin,
        state: item.state,
        source: 'local' as const,
      })),
      ...published.map((item) => ({
        key: `publicado:${item.id}`,
        id: item.id,
        title: item.title,
        startedAt: item.startedAt,
        origin: item.origin,
        state: 'publicado',
        source: 'published' as const,
      })),
    ],
    [local, published],
  )
  const filtradas = linhas
    .filter((linha) => {
      if (route.source !== 'all' && linha.source !== route.source) return false
      const termo = route.search.trim().toLocaleLowerCase('pt-BR')
      return (
        !termo ||
        `${linha.title} ${linha.id} ${linha.origin} ${linha.state}`
          .toLocaleLowerCase('pt-BR')
          .includes(termo)
      )
    })
    .sort((a, b) =>
      route.order === 'recent'
        ? b.startedAt.localeCompare(a.startedAt)
        : a.startedAt.localeCompare(b.startedAt),
    )
  const paginas = Math.max(1, Math.ceil(filtradas.length / TAMANHO_PAGINA))
  const pagina = Math.min(route.page, paginas)
  const visiveis = filtradas.slice((pagina - 1) * TAMANHO_PAGINA, pagina * TAMANHO_PAGINA)
  const atualizar = (patch: Partial<RotaLista>) =>
    navegar(urlListaExperimentos({ ...route, ...patch }), true)

  return (
    <section className="space-y-6" aria-labelledby="titulo-experimentos">
      <div className="flex flex-wrap items-end justify-between gap-4">
        <div className="space-y-1">
          <h1 id="titulo-experimentos" className="text-2xl font-semibold tracking-tight">
            Experimentos
          </h1>
          <p className="text-sm text-muted-foreground">
            Ensaios deste navegador e resultados publicados.
          </p>
        </div>
        <Button onClick={onNew}>
          <Plus />
          Novo experimento
        </Button>
      </div>
      {conclusion && (
        <Card>
          <CardHeader className="gap-1">
            <CardTitle className="text-base">Conclusão da série de ensaios</CardTitle>
            <CardDescription>{conclusion.summary}</CardDescription>
          </CardHeader>
          <CardContent>
            <Button
              variant="outline"
              onClick={() => navegar(urlDetalheExperimento('published', conclusion.id))}
            >
              <Eye /> Ver tentativa final
            </Button>
          </CardContent>
        </Card>
      )}
      <Card>
        <CardHeader className="gap-1">
          <CardTitle className="text-base">Histórico</CardTitle>
          <CardDescription>Encontre e abra um ensaio pelo identificador.</CardDescription>
        </CardHeader>
        <CardContent className="space-y-5">
          <div className="grid gap-4 sm:grid-cols-[minmax(0,1fr)_12rem_12rem]">
            <div className="space-y-2">
              <Label htmlFor="busca">Buscar</Label>
              <Input
                id="busca"
                type="search"
                placeholder="Identificador ou título"
                value={route.search}
                onChange={(event) => atualizar({ search: event.target.value, page: 1 })}
              />
            </div>
            <div className="space-y-2">
              <Label htmlFor="origem">Fonte</Label>
              <select
                id="origem"
                className={classeSelecao}
                value={route.source}
                onChange={(event) =>
                  atualizar({ source: event.target.value as RotaLista['source'], page: 1 })
                }
              >
                <option value="all">Todas</option>
                <option value="local">Neste navegador</option>
                <option value="published">Publicadas</option>
              </select>
            </div>
            <div className="space-y-2">
              <Label htmlFor="ordem">Ordem</Label>
              <select
                id="ordem"
                className={classeSelecao}
                value={route.order}
                onChange={(event) =>
                  atualizar({ order: event.target.value as RotaLista['order'], page: 1 })
                }
              >
                <option value="recent">Mais recentes</option>
                <option value="oldest">Mais antigos</option>
              </select>
            </div>
          </div>
          <div className="overflow-x-auto rounded-lg border">
            <table className="w-full min-w-175 text-left text-sm">
              <thead className="bg-muted/50 text-muted-foreground">
                <tr>
                  <th className="px-4 py-3 font-medium">Experimento</th>
                  <th className="px-4 py-3 font-medium">Data</th>
                  <th className="px-4 py-3 font-medium">Origem</th>
                  <th className="px-4 py-3 font-medium">Fonte</th>
                  <th className="px-4 py-3 font-medium">Estado</th>
                  <th className="px-4 py-3 text-right font-medium">Ação</th>
                </tr>
              </thead>
              <tbody>
                {visiveis.map((linha) => (
                  <tr key={linha.key} className="border-t transition-colors hover:bg-muted/30">
                    <td className="px-4 py-3">
                      <span className="block font-medium">{linha.title}</span>
                      <span className="font-mono text-xs text-muted-foreground">{linha.id}</span>
                    </td>
                    <td className="px-4 py-3 whitespace-nowrap">
                      {new Date(linha.startedAt).toLocaleString('pt-BR')}
                    </td>
                    <td className="px-4 py-3">
                      <Badge variant="outline">{linha.origin}</Badge>
                    </td>
                    <td className="px-4 py-3">{linha.source === 'local' ? 'Navegador' : 'Site'}</td>
                    <td className="px-4 py-3">{linha.state}</td>
                    <td className="px-4 py-3 text-right">
                      <Button
                        size="sm"
                        variant="outline"
                        onClick={() =>
                          navegar(
                            urlDetalheExperimento(
                              linha.source,
                              linha.id,
                              '01',
                              urlListaExperimentos(route),
                            ),
                          )
                        }
                      >
                        <Eye />
                        Visualizar
                      </Button>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
            {visiveis.length === 0 && (
              <div className="p-8 text-center text-sm text-muted-foreground">
                Nenhum experimento encontrado.
              </div>
            )}
          </div>
          <Separator />
          <div className="flex flex-wrap items-center justify-between gap-4">
            <Label className="relative inline-flex cursor-pointer items-center gap-2 text-sm text-muted-foreground">
              <Upload className="size-4" />
              Importar JSON
              <Input
                className="sr-only"
                type="file"
                accept="application/json,.json"
                onChange={(event) => onImport(event.target.files?.[0])}
              />
            </Label>
            <div className="flex items-center gap-3 text-sm">
              <Button
                size="sm"
                variant="outline"
                disabled={pagina <= 1}
                onClick={() => atualizar({ page: pagina - 1 })}
              >
                Anterior
              </Button>
              <span className="text-muted-foreground">
                {pagina} de {paginas}
              </span>
              <Button
                size="sm"
                variant="outline"
                disabled={pagina >= paginas}
                onClick={() => atualizar({ page: pagina + 1 })}
              >
                Próxima
              </Button>
            </div>
          </div>
        </CardContent>
      </Card>
    </section>
  )
}
