import { formatarNumero } from '@/components/metrica'
import { Badge } from '@/components/ui/badge'
import { Button } from '@/components/ui/button'
import { Card, CardContent, CardDescription, CardHeader, CardTitle } from '@/components/ui/card'
import { baixarTexto } from '@/data/exportacao'
import type { Laboratorio } from '@/hooks/use-laboratorio'
import { navegar, rotaListaPadrao, urlDetalheExperimento, urlListaExperimentos } from '@/routes'

import { ETAPAS_LABORATORIO, type StageId } from './etapas'
import { Identificacao } from './identificacao'
import { LugarDasRaizes } from './lugar-das-raizes'
import { Tustin } from './tustin'
import { Validacao } from './validacao'

export function PaginaEnsaio({ lab }: { lab: Laboratorio }) {
  const { route, experiment, phase, model, modelValidation, design, status, telemetry } = lab
  if (!experiment || route.kind !== 'detail') return null
  const etapa: StageId = route.stage
  const indice = ETAPAS_LABORATORIO.findIndex((item) => item.id === etapa)
  const podeAvancar =
    etapa === '01'
      ? !!model && !!modelValidation
      : etapa === '02'
        ? !!design
        : etapa === '03'
          ? ['applied', 'running', 'complete'].includes(phase)
          : false
  const origem = model?.origin === 'SIMULADO' ? 'SIMULADO' : 'MEDIDO'
  const selecionarEtapa = (proxima: StageId) =>
    navegar(urlDetalheExperimento('local', experiment.id, proxima, route.returnTo), true)

  return (
    <section className="space-y-5" aria-label="Ensaio em andamento">
      <Button
        size="sm"
        variant="outline"
        onClick={() => navegar(route.returnTo ?? urlListaExperimentos(rotaListaPadrao))}
      >
        ← Experimentos
      </Button>
      <div className="flex flex-wrap items-center justify-between gap-2 text-sm">
        <span>
          Sessão de {new Date(experiment.startedAt).toLocaleString('pt-BR')} · {experiment.state}
        </span>
        <Badge variant="outline">{origem}</Badge>
      </div>
      <nav aria-label="Etapas" className="grid grid-cols-2 gap-3 sm:grid-cols-4">
        {ETAPAS_LABORATORIO.map((item, index) => (
          <button
            type="button"
            key={item.id}
            onClick={() => selecionarEtapa(item.id)}
            aria-current={etapa === item.id ? 'step' : undefined}
            className={`rounded-lg border p-3 text-left text-sm ${etapa === item.id ? 'border-primary bg-primary/10 font-semibold' : 'hover:bg-muted'}`}
          >
            <span className="block text-xs text-muted-foreground">0{index + 1} / 04</span>
            {item.shortTitle}
          </button>
        ))}
      </nav>
      <Card>
        <CardHeader>
          <CardTitle>{ETAPAS_LABORATORIO[indice].title}</CardTitle>
          <CardDescription>{ETAPAS_LABORATORIO[indice].subtitle}</CardDescription>
        </CardHeader>
        <CardContent className="space-y-5">
          {etapa === '01' && <Identificacao lab={lab} />}
          {etapa === '02' && <LugarDasRaizes lab={lab} />}
          {etapa === '03' && <Tustin lab={lab} />}
          {etapa === '04' && <Validacao lab={lab} />}
          <div className="flex justify-between gap-3 border-t pt-5">
            <Button
              variant="outline"
              disabled={indice === 0}
              onClick={() => selecionarEtapa(ETAPAS_LABORATORIO[indice - 1].id)}
            >
              Voltar
            </Button>
            <Button
              disabled={!podeAvancar}
              onClick={() => selecionarEtapa(ETAPAS_LABORATORIO[indice + 1].id)}
            >
              Continuar
            </Button>
          </div>
        </CardContent>
      </Card>
      <details className="rounded-lg border p-3 text-sm">
        <summary className="cursor-pointer font-medium">Detalhes do experimento</summary>
        <div className="mt-3 space-y-3">
          <p>
            Estado da placa: {status?.state ?? 'desconhecido'} · RPM atual:{' '}
            {formatarNumero(telemetry?.rpm_filtered, 1)} · Eventos salvos:{' '}
            {experiment.events.length}
          </p>
          <p>
            Maior duração da malha: {formatarNumero(telemetry?.control_duration_us, 0)} µs · maior
            variação do período: {formatarNumero(telemetry?.control_jitter_us, 0)} µs.
          </p>
          <p>O comando STOP pela USB não substitui o corte físico da alimentação.</p>
          <Button
            size="sm"
            variant="outline"
            onClick={() =>
              baixarTexto(
                `experimento-${experiment.id}.json`,
                JSON.stringify({ version: 1, ...experiment }, null, 2),
                'application/json',
              )
            }
          >
            Exportar JSON
          </Button>
        </div>
      </details>
    </section>
  )
}
