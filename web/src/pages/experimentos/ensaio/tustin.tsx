import { formatarNumero, metrica } from '@/components/metrica'
import { Badge } from '@/components/ui/badge'
import { Button } from '@/components/ui/button'
import { Input } from '@/components/ui/input'
import { Label } from '@/components/ui/label'
import type { Laboratorio } from '@/hooks/use-laboratorio'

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
  const acao = phase === 'discretized' ? simulate : phase === 'simulated' ? apply : discretize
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
