import { metrica } from '@/components/metrica'
import { Button } from '@/components/ui/button'
import { Input } from '@/components/ui/input'
import { Label } from '@/components/ui/label'
import type { Laboratorio } from '@/hooks/use-laboratorio'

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
    phase,
    calculateDesign,
    design,
  } = lab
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
        disabled={!connected || busy || !model || phase === 'designing'}
        onClick={() => void calculateDesign()}
      >
        {phase === 'designing' ? 'Calculando…' : 'Calcular lugar das raízes'}
      </Button>
      {design ? (
        <>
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
