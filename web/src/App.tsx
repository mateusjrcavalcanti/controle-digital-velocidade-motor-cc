import { AlertTriangle } from 'lucide-react'

import { Alert, AlertDescription, AlertTitle } from '@/components/ui/alert'
import { Button } from '@/components/ui/button'
import { Card, CardContent } from '@/components/ui/card'
import { UsbConnectionProvider } from '@/contexts/usb-connection-provider'
import { useLaboratorio } from '@/hooks/use-laboratorio'
import { LayoutAplicacao } from '@/layouts/layout-aplicacao'
import { PaginaDetalheExperimento } from '@/pages/experimentos/detalhes'
import { PaginaEnsaio } from '@/pages/experimentos/ensaio'
import { PaginaListaExperimentos } from '@/pages/experimentos/lista'
import { navegar, rotaListaPadrao, urlDetalheExperimento, urlListaExperimentos } from '@/routes'

function App() {
  const lab = useLaboratorio()
  const {
    route,
    connected,
    connecting,
    status,
    experiment,
    history,
    published,
    publishedSelected,
    historyReady,
    publishedReady,
    error,
    notice,
  } = lab
  const ensaioAtivo =
    route.kind === 'detail' &&
    route.source === 'local' &&
    experiment?.id === route.id &&
    experiment.state === 'em andamento'
  const detalhe =
    route.kind === 'detail' && route.source === 'local'
      ? (history.find((item) => item.id === route.id) ??
        (experiment?.id === route.id ? experiment : null))
      : route.kind === 'detail' &&
          route.source === 'published' &&
          publishedSelected?.id === route.id
        ? publishedSelected
        : null
  const carregando =
    route.kind === 'detail' && (route.source === 'local' ? !historyReady : !publishedReady)
  const titulo =
    route.kind === 'detail' && route.source === 'published'
      ? published.find((item) => item.id === route.id)?.title
      : undefined
  const serialDisponivel = typeof navigator !== 'undefined' && 'serial' in navigator

  return (
    <UsbConnectionProvider
      value={{
        conectado: connected,
        conectando: connecting,
        disponivel: serialDisponivel,
        status,
        ensaioAtivo,
        experimentoEmAndamento: experiment?.state === 'em andamento' ? experiment.id : null,
        conectar: () => void lab.connect(),
        desconectar: () => void lab.disconnect(),
        parar: () => void lab.stop(),
        emergencia: () =>
          void lab
            .send('ESTOP')
            .catch((cause) => lab.setError(cause instanceof Error ? cause.message : String(cause))),
        voltarAoEnsaio: () => {
          if (experiment) navegar(urlDetalheExperimento('local', experiment.id))
        },
      }}
    >
      <LayoutAplicacao>
        {ensaioAtivo && !serialDisponivel && (
          <Alert>
            <AlertTriangle />
            <AlertTitle>Web Serial indisponível</AlertTitle>
            <AlertDescription>
              Use um navegador compatível em localhost ou HTTPS para conectar a placa. O histórico
              continua disponível.
            </AlertDescription>
          </Alert>
        )}
        {error && (
          <Alert variant="destructive">
            <AlertTriangle />
            <AlertTitle>Atenção</AlertTitle>
            <AlertDescription>{error}</AlertDescription>
          </Alert>
        )}
        {notice && <p className="text-sm text-muted-foreground">{notice}</p>}
        {route.kind === 'list' ? (
          <PaginaListaExperimentos
            local={history}
            published={published}
            route={route}
            onNew={() => void lab.startNew()}
            onImport={(file) => void lab.importFile(file)}
          />
        ) : route.kind === 'not-found' ? (
          <Card>
            <CardContent className="py-8 text-center">
              <p>Página não encontrada.</p>
              <Button
                className="mt-3"
                variant="outline"
                onClick={() => navegar(urlListaExperimentos(rotaListaPadrao))}
              >
                Ver experimentos
              </Button>
            </CardContent>
          </Card>
        ) : ensaioAtivo ? (
          <PaginaEnsaio lab={lab} />
        ) : detalhe ? (
          <PaginaDetalheExperimento experiment={detalhe} title={titulo} returnTo={route.returnTo} />
        ) : carregando ? (
          <Card>
            <CardContent className="py-8 text-center">Carregando experimento…</CardContent>
          </Card>
        ) : (
          <Card>
            <CardContent className="py-8 text-center">
              <p>Experimento não encontrado.</p>
              <Button
                className="mt-3"
                variant="outline"
                onClick={() => navegar(urlListaExperimentos(rotaListaPadrao))}
              >
                Voltar à listagem
              </Button>
            </CardContent>
          </Card>
        )}
      </LayoutAplicacao>
    </UsbConnectionProvider>
  )
}
export default App
