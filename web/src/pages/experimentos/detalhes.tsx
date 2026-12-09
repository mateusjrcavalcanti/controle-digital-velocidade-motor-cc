import { ArrowLeft, Download } from 'lucide-react'

import { Badge } from '@/components/ui/badge'
import { Button } from '@/components/ui/button'
import { Card, CardContent, CardDescription, CardHeader, CardTitle } from '@/components/ui/card'
import { type Experiment } from '@/data/experimentos-locais'
import { baixarTexto, gerarCsvTelemetria } from '@/data/exportacao'
import { isTelemetryFrame } from '@/lib/protocolo'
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
  const telemetry = experiment.events
    .map((event) => event.frame)
    .filter((frame) => frame !== undefined && isTelemetryFrame(frame))
  const pid = telemetry.filter((frame) => frame.state === 'PID' && frame.r_rpm > 0)
  const lastPid = pid.at(-1)
  const reference = lastPid?.r_rpm ?? 0
  const overshoot =
    reference > 0
      ? Math.max(
          0,
          ((Math.max(...pid.map((frame) => frame.rpm_filtered)) - reference) / reference) * 100,
        )
      : undefined
  const requestedOvershoot = experiment.events.find(
    (event) => event.command === 'DESIGN_LR' && typeof event.args?.overshoot_pct === 'number',
  )?.args?.overshoot_pct
  const analysis = experiment.analysis
  const decisionLabel = {
    test_again: 'Testar novamente',
    accept: 'Aceitar resultado',
    stop: 'Encerrar investigação',
  }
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
          {analysis && (
            <div className="space-y-4 rounded-lg border p-4 text-sm">
              <div>
                <h2 className="font-semibold">
                  Tentativa {analysis.attempt} · {analysis.objective}
                </h2>
                <p className="mt-1 text-muted-foreground">Hipótese: {analysis.hypothesis}</p>
              </div>
              <div>
                <h3 className="font-medium">Escolhas e justificativas</h3>
                <ul className="mt-1 list-disc space-y-1 pl-5">
                  {analysis.choices.map((choice, index) => (
                    <li key={`${choice.parameter}-${index}`}>
                      {choice.parameter}: {choice.value}
                      {choice.unit ? ` ${choice.unit}` : ''} — {choice.reason}
                    </li>
                  ))}
                </ul>
              </div>
              <p>
                Meta: {analysis.targets.referenceRpm} RPM, sobressinal até{' '}
                {analysis.targets.maxOvershootPct}% e acomodação em {analysis.targets.settlingS} s.
              </p>
              <div>
                <h3 className="font-medium">Resultado e decisão</h3>
                <p>
                  Simulação:{' '}
                  {analysis.results.simulatedOvershootPct?.toLocaleString('pt-BR') ?? '—'}% de
                  sobressinal. Medição:{' '}
                  {analysis.results.measuredOvershootPct?.toLocaleString('pt-BR') ?? '—'}% de
                  sobressinal; acomodação na faixa de ±5% em{' '}
                  {analysis.results.settling5PctS?.toLocaleString('pt-BR') ?? '—'} s.
                </p>
                <p>{analysis.assessment.conclusion}</p>
                <p className="mt-1 font-medium">{decisionLabel[analysis.assessment.decision]}</p>
                {analysis.assessment.nextChange && (
                  <p>Próximo passo: {analysis.assessment.nextChange}</p>
                )}
              </div>
              {analysis.previousExperimentId && (
                <Button
                  variant="link"
                  className="h-auto p-0"
                  onClick={() =>
                    navegar(`/experimentos/publicados/${analysis.previousExperimentId}`)
                  }
                >
                  Ver tentativa anterior
                </Button>
              )}
            </div>
          )}
          <div className="grid grid-cols-2 gap-3 sm:grid-cols-4">
            <Metrica label="K" value={experiment.model?.k} />
            <Metrica label="τ" value={experiment.model?.tau} unit=" s" />
            <Metrica label="Kp" value={experiment.design?.kp} />
            <Metrica label="Ki" value={experiment.design?.ki} />
            <Metrica label="Ts" value={experiment.tustin?.ts_s} unit=" s" />
            <Metrica
              label="RMSE da validação"
              value={experiment.modelValidation?.rmse}
              unit=" RPM"
            />
            <Metrica label="RPM final em PID" value={lastPid?.rpm_filtered} unit=" RPM" />
            <Metrica label="Sobressinal medido" value={overshoot} unit="%" />
            <Metrica
              label="Sobressinal simulado"
              value={experiment.simulation?.overshoot_pct}
              unit="%"
            />
            <Metrica label="Amostras" value={telemetry.length} />
          </div>
          {typeof overshoot === 'number' &&
            typeof requestedOvershoot === 'number' &&
            overshoot > requestedOvershoot && (
              <p className="text-sm text-destructive">
                O sobressinal medido excedeu a meta de {requestedOvershoot}% usada no projeto.
              </p>
            )}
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
