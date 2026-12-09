import { metrica } from '@/components/metrica'
import { Button } from '@/components/ui/button'
import { Input } from '@/components/ui/input'
import { Label } from '@/components/ui/label'
import type { Laboratorio } from '@/hooks/use-laboratorio'
import { isJobResultFrame } from '@/lib/protocolo'

export function LugarDasRaizes({ lab }: { lab: Laboratorio }) {
  const {
    overshoot,
    setOvershoot,
    settling,
    setSettling,
    invalidateDesign,
    connected,
    busy,
    model,
    modelValidation,
    phase,
    calculateDesign,
    design,
    experiment,
    candidateIndex,
    chooseCandidate,
  } = lab
  const rawCandidates = (experiment?.events ?? []).flatMap((event) => {
    const frame = event.frame
    if (!frame || !isJobResultFrame(frame) || frame.data.kind !== 'candidates') return []
    if (!Array.isArray(frame.data.items)) return []
    return frame.data.items.flatMap((item) =>
      Array.isArray(item) && typeof item[0] === 'number' && item[6] === true
        ? [{ index: item[0] as number, kp: item[2] as number }]
        : [],
    )
  })
  const candidates = [...new Map(rawCandidates.map((item) => [item.index, item])).values()]
  return (
    <>
      <div className="grid gap-4 sm:grid-cols-2">
        <div className="space-y-2">
          <Label htmlFor="overshoot">Sobressinal máximo (%)</Label>
          <Input
            id="overshoot"
            type="number"
            value={overshoot}
            onChange={(event) => {
              setOvershoot(event.target.value)
              invalidateDesign()
            }}
          />
        </div>
        <div className="space-y-2">
          <Label htmlFor="settling">Acomodação (s)</Label>
          <Input
            id="settling"
            type="number"
            value={settling}
            onChange={(event) => {
              setSettling(event.target.value)
              invalidateDesign()
            }}
          />
        </div>
      </div>
      <Button
        disabled={!connected || busy || !model || !modelValidation || phase === 'designing'}
        onClick={() => void calculateDesign()}
      >
        {phase === 'designing' ? 'Calculando…' : 'Calcular lugar das raízes'}
      </Button>
      {design ? (
        <>
          <div className="max-w-xs space-y-2">
            <Label htmlFor="candidate">Candidato válido do lugar das raízes</Label>
            <select
              id="candidate"
              className="h-9 w-full rounded-lg border bg-background px-2 text-sm"
              value={candidateIndex}
              disabled={['applied', 'running', 'complete'].includes(phase)}
              onChange={(event) => chooseCandidate(event.target.value)}
            >
              {candidates.map((candidate) => (
                <option key={candidate.index} value={candidate.index}>
                  Candidato {candidate.index} · Kp {candidate.kp}
                </option>
              ))}
            </select>
          </div>
          <p className="text-sm">
            Controlador contínuo calculado pelo STM32. Candidato{' '}
            {String(design.data.candidate_index ?? '—')} selecionado pelo firmware.
          </p>
          <div className="grid grid-cols-2 gap-3 sm:grid-cols-4">
            {metrica('Kc', design.data.kc)}
            {metrica('Kp', design.data.kp)}
            {metrica('Ki', design.data.ki)}
            {metrica('Kd', design.data.kd)}
          </div>
          <details className="text-sm">
            <summary className="cursor-pointer">Detalhes do controlador</summary>
            <pre className="mt-2 overflow-x-auto rounded border p-3 text-xs">
              {JSON.stringify(design.data, null, 2)}
            </pre>
          </details>
        </>
      ) : (
        <p className="text-sm text-muted-foreground">
          O projeto depende de um modelo identificado.
        </p>
      )}
    </>
  )
}
