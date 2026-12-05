import type { Experiment } from '@/data/experimentos-locais'

interface Sample {
  measured: number
  reference: number
}

export function GraficoExperimento({
  experiment,
  title = 'Velocidade medida e referência',
}: {
  experiment: Experiment
  title?: string
}) {
  const samples: Sample[] = experiment.events.flatMap((event) => {
    if (event.frame?.type !== 'TELEMETRY') return []
    const measured = event.frame.rpm_filtered
    const reference = event.frame.r_rpm
    return typeof measured === 'number' && typeof reference === 'number'
      ? [{ measured, reference }]
      : []
  })
  if (samples.length < 2)
    return (
      <p className="text-sm text-muted-foreground">
        Aguardando ao menos duas amostras de telemetria para a curva.
      </p>
    )
  const visible =
    samples.length > 300
      ? samples.filter((_, index) => index % Math.ceil(samples.length / 300) === 0)
      : samples
  const max = Math.max(1, ...visible.map((sample) => Math.max(sample.measured, sample.reference)))
  const points = (key: keyof Sample) =>
    visible
      .map(
        (sample, index) =>
          `${(index / Math.max(1, visible.length - 1)) * 100},${100 - (Math.max(0, sample[key]) / max) * 100}`,
      )
      .join(' ')
  return (
    <figure className="rounded-lg border bg-muted/20 p-3">
      <figcaption className="mb-2 text-sm font-medium">
        {title}{' '}
        <span className="text-xs font-normal text-muted-foreground">
          · {samples.length} amostras · RPM
        </span>
      </figcaption>
      <svg
        role="img"
        aria-label={title}
        viewBox="0 0 100 100"
        preserveAspectRatio="none"
        className="h-44 w-full overflow-visible"
      >
        <line
          x1="0"
          x2="100"
          y1="100"
          y2="100"
          stroke="currentColor"
          opacity="0.2"
          strokeWidth="0.5"
        />
        <polyline
          points={points('reference')}
          fill="none"
          stroke="currentColor"
          opacity="0.45"
          strokeWidth="1.5"
          vectorEffect="non-scaling-stroke"
        />
        <polyline
          points={points('measured')}
          fill="none"
          stroke="var(--primary)"
          strokeWidth="2"
          vectorEffect="non-scaling-stroke"
        />
      </svg>
      <div className="mt-2 flex gap-4 text-xs text-muted-foreground">
        <span>— Referência</span>
        <span className="text-primary">— Medida</span>
      </div>
    </figure>
  )
}
