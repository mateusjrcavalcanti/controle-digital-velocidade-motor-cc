import { formatarNumero, metrica } from '@/components/metrica'
import { Badge } from '@/components/ui/badge'
import { Button } from '@/components/ui/button'
import { Input } from '@/components/ui/input'
import { Label } from '@/components/ui/label'
import type { Laboratorio } from '@/hooks/use-laboratorio'
import { isJobResultFrame } from '@/lib/protocolo'

function GraficoSimulado({ lab }: { lab: Laboratorio }) {
  const jobId = lab.simulation?.job_id
  const values = (series: string) => {
    const chunks = new Map<number, { t: number; rpm: number }[]>()
    for (const event of lab.experiment?.events ?? []) {
      const frame = event.frame
      if (!frame || !isJobResultFrame(frame) || frame.job_id !== jobId) continue
      if (frame.data.kind !== 'series' || frame.data.series !== series) continue
      if (!Array.isArray(frame.data.points)) continue
      chunks.set(
        frame.chunk_index,
        frame.data.points.flatMap((point) =>
          Array.isArray(point) &&
          point.length >= 3 &&
          typeof point[0] === 'number' &&
          typeof point[2] === 'number'
            ? [{ t: point[0], rpm: point[2] }]
            : [],
        ),
      )
    }
    return [...chunks].sort(([a], [b]) => a - b).flatMap(([, points]) => points)
  }
  const continuous = values('continuous')
  const discrete = values('discrete')
  if (continuous.length < 2 || discrete.length < 2) return null
  const maxT = Math.max(continuous.at(-1)!.t, discrete.at(-1)!.t, 1)
  const maxRpm = Math.max(
    1,
    ...continuous.map((point) => point.rpm),
    ...discrete.map((point) => point.rpm),
  )
  const points = (samples: typeof continuous) =>
    samples
      .map((point) => `${(point.t / maxT) * 100},${100 - (Math.max(0, point.rpm) / maxRpm) * 100}`)
      .join(' ')
  return (
    <figure className="rounded-lg border bg-muted/20 p-3">
      <figcaption className="mb-2 text-sm font-medium">
        Resposta simulada · RPM versus tempo
      </figcaption>
      <svg
        role="img"
        aria-label="Resposta contínua e discreta simuladas"
        viewBox="0 0 100 100"
        preserveAspectRatio="none"
        className="h-44 w-full"
      >
        <polyline
          points={points(continuous)}
          fill="none"
          stroke="currentColor"
          opacity="0.5"
          strokeWidth="1.5"
          vectorEffect="non-scaling-stroke"
        />
        <polyline
          points={points(discrete)}
          fill="none"
          stroke="var(--primary)"
          strokeWidth="2"
          vectorEffect="non-scaling-stroke"
        />
      </svg>
      <p className="mt-2 text-xs text-muted-foreground">
        Cinza: contínua · Cor: discreta · SIMULADO
      </p>
    </figure>
  )
}

export function Tustin({ lab }: { lab: Laboratorio }) {
  const {
    ts,
    phase,
    connected,
    busy,
    design,
    simulate,
    apply,
    discretize,
    tustinResult,
    simulation,
  } = lab
  const acao =
    phase === 'discretized' && tustinResult ? simulate : phase === 'simulated' ? apply : discretize
  const rotulo =
    phase === 'discretized'
      ? 'Simular resposta'
      : phase === 'simulating'
        ? 'Simulando…'
        : phase === 'simulated'
          ? 'Aplicar controlador'
          : ['applied', 'running', 'complete'].includes(phase)
            ? 'Controlador aplicado'
            : 'Calcular C(z) por Tustin'

  return (
    <>
      <div className="max-w-xs space-y-2">
        <Label htmlFor="ts">Período de amostragem Ts (s) · TIM6 fixo em 20 ms</Label>
        <Input id="ts" type="number" disabled value={ts} />
      </div>
      <Button
        disabled={
          !connected ||
          busy ||
          !design ||
          (phase === 'discretized' && !tustinResult) ||
          ['simulating', 'applied', 'running', 'complete'].includes(phase)
        }
        onClick={() => void acao()}
      >
        {rotulo}
      </Button>
      {tustinResult && (
        <>
          <p className="text-sm">
            Coeficientes normalizados de C(z), calculados pelo STM32 para Ts ={' '}
            {formatarNumero(tustinResult.data.ts_s, 4)} s.
          </p>
          <div className="grid grid-cols-2 gap-2 sm:grid-cols-5">
            {metrica('a₁', tustinResult.data.a1)}
            {metrica('a₂', tustinResult.data.a2)}
            {metrica('b₀', tustinResult.data.b0)}
            {metrica('b₁', tustinResult.data.b1)}
            {metrica('b₂', tustinResult.data.b2)}
          </div>
        </>
      )}
      {simulation && (
        <>
          <Badge>SIMULADO</Badge>
          <GraficoSimulado lab={lab} />
          <div className="grid grid-cols-2 gap-3 sm:grid-cols-4">
            {metrica('Pontos', simulation.data.points)}
            {metrica('Sobressinal', simulation.data.overshoot_pct, '%')}
            {metrica('Acomodação', simulation.data.settling_s, ' s')}
            {metrica('IAE', simulation.data.iae)}
          </div>
        </>
      )}
      {!simulation && phase !== 'discretized' && (
        <p className="text-sm text-muted-foreground">Aguardando discretização e simulação.</p>
      )}
    </>
  )
}
