export function formatarNumero(value: unknown, digits = 3): string {
  return typeof value === 'number' && Number.isFinite(value)
    ? value.toLocaleString('pt-BR', { maximumFractionDigits: digits })
    : '—'
}

export function metrica(label: string, value: unknown, unit = '') {
  return (
    <div className="rounded-lg border bg-muted/20 p-3">
      <div className="text-xs text-muted-foreground">{label}</div>
      <div className="mt-1 font-mono text-base font-semibold">
        {formatarNumero(value)}
        {unit}
      </div>
    </div>
  )
}
