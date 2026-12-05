import { ArrowLeft, Download } from 'lucide-react'

import { Badge } from '@/components/ui/badge'
import { Button } from '@/components/ui/button'
import { Card, CardContent, CardDescription, CardHeader, CardTitle } from '@/components/ui/card'
import { type Experiment } from '@/data/experimentos-locais'
import { baixarTexto, gerarCsvTelemetria } from '@/data/exportacao'
import { GraficoExperimento } from '@/pages/experimentos/grafico-experimento'
import { navegar, rotaListaPadrao, urlListaExperimentos } from '@/routes'

function Metrica({ label, value, unit = '' }: { label: string; value: unknown; unit?: string }) {
  const formatted =
    typeof value === 'number' && Number.isFinite(value)
      ? value.toLocaleString('pt-BR', { maximumFractionDigits: 3 })
      : '—'
  return (
    <div className="rounded-lg border bg-muted/30 p-4">
      <div className="text-xs text-muted-foreground">{label}</div>
      <div className="mt-1 font-mono text-base font-semibold">
        {formatted}
        {unit}
      </div>
    </div>
  )
}

export function PaginaDetalheExperimento({
  experiment,
  title,
  returnTo,
}: {
  experiment: Experiment
  title?: string
  returnTo?: string
}) {
  const telemetry = experiment.events.filter((event) => event.frame?.type === 'TELEMETRY')
  const latest = telemetry.at(-1)?.frame
  return (
    <section className="space-y-6" aria-labelledby="titulo-experimento">
      <Button
        variant="ghost"
        size="sm"
        className="-ml-2"
        onClick={() => navegar(returnTo ?? urlListaExperimentos(rotaListaPadrao))}
      >
        <ArrowLeft />
        Experimentos
      </Button>
      <Card>
        <CardHeader className="gap-2">
          <div className="flex flex-wrap items-center gap-2">
            <CardTitle id="titulo-experimento" className="text-xl">
              {title ?? `Experimento ${experiment.id.slice(0, 8)}`}
            </CardTitle>
            <Badge variant="outline">{experiment.origin}</Badge>
            <Badge variant="secondary">{experiment.state}</Badge>
          </div>
          <CardDescription>
            {new Date(experiment.startedAt).toLocaleString('pt-BR')} · ID: {experiment.id}
          </CardDescription>
        </CardHeader>
        <CardContent className="space-y-6">
          <p className="text-sm text-muted-foreground">{experiment.board}</p>
          <div className="grid grid-cols-2 gap-3 sm:grid-cols-4">
            <Metrica label="K" value={experiment.model?.k} />
            <Metrica label="τ" value={experiment.model?.tau} unit=" s" />
            <Metrica label="Kp" value={experiment.design?.kp} />
            <Metrica label="Ki" value={experiment.design?.ki} />
            <Metrica label="Ts" value={experiment.tustin?.ts_s} unit=" s" />
            <Metrica label="Última RPM" value={latest?.rpm_filtered} unit=" RPM" />
            <Metrica label="Amostras" value={telemetry.length} />
          </div>
          <GraficoExperimento experiment={experiment} />
          <div className="flex flex-wrap gap-2">
            <Button
              variant="outline"
              onClick={() =>
                baixarTexto(
                  `experimento-${experiment.id}.json`,
                  JSON.stringify({ version: 1, ...experiment }, null, 2),
                  'application/json',
                )
              }
            >
              <Download />
              Exportar JSON
            </Button>
            <Button
              variant="outline"
              onClick={() =>
                baixarTexto(
                  `experimento-${experiment.id}.csv`,
                  gerarCsvTelemetria(experiment),
                  'text/csv',
                )
              }
            >
              <Download />
              Exportar CSV
            </Button>
          </div>
        </CardContent>
      </Card>
    </section>
  )
}
