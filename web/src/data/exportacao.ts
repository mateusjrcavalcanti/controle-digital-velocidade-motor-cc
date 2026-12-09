import type { Experiment } from './experimentos-locais'

export function baixarTexto(name: string, content: string, type: string) {
  const url = URL.createObjectURL(new Blob([content], { type }))
  const link = document.createElement('a')
  link.href = url
  link.download = name
  link.click()
  window.setTimeout(() => URL.revokeObjectURL(url), 1000)
}

export function gerarCsvTelemetria(experiment: Experiment): string {
  const columns = [
    'at',
    'seq',
    't_us',
    'state',
    'mode',
    'r_rpm',
    'rpm_filtered',
    'duty_applied',
    'error',
    'dropped',
    'control_duration_us',
    'control_jitter_us',
  ]
  const rows = experiment.events.filter(
    (event) => event.direction === 'rx' && event.frame?.type === 'TELEMETRY',
  )
  const escape = (value: unknown) => `"${String(value ?? '').replaceAll('"', '""')}"`
  return (
    [
      columns.join(','),
      ...rows.map((event) =>
        columns
          .map((column) => escape(column === 'at' ? event.at : event.frame?.[column]))
          .join(','),
      ),
    ].join('\n') + '\n'
  )
}
