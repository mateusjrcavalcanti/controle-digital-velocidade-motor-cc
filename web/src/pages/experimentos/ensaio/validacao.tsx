import { metrica } from '@/components/metrica'
import { Button } from '@/components/ui/button'
import { Input } from '@/components/ui/input'
import { Label } from '@/components/ui/label'
import type { Laboratorio } from '@/hooks/use-laboratorio'
import { GraficoExperimento } from '@/pages/experimentos/grafico-experimento'

export function Validacao({ lab }: { lab: Laboratorio }) {
  const {
    rpm,
    setRpm,
    checklist,
    setChecklist,
    connected,
    busy,
    phase,
    stop,
    startValidation,
    experiment,
    telemetry,
  } = lab
  return (
    <>
      <div className="max-w-xs space-y-2">
        <Label htmlFor="rpm">Referência de velocidade (RPM)</Label>
        <Input
          id="rpm"
          type="number"
          min="0"
          value={rpm}
          onChange={(event) => setRpm(event.target.value)}
        />
      </div>
      <label className="flex items-start gap-2 text-sm">
        <input
          type="checkbox"
          checked={checklist}
          onChange={(event) => setChecklist(event.target.checked)}
        />
        Bancada validada, motor supervisionado e corte físico acessível.
      </label>
      <Button
        disabled={!connected || busy || !checklist || !['applied', 'running'].includes(phase)}
        onClick={() => void (phase === 'running' ? stop() : startValidation())}
      >
        {phase === 'running' ? 'Parar teste' : 'Iniciar teste'}
      </Button>
      {experiment && <GraficoExperimento experiment={experiment} />}
      {telemetry && (
        <div className="grid grid-cols-2 gap-2 sm:grid-cols-3">
          {metrica('RPM medida', telemetry.rpm_filtered, ' RPM')}
          {metrica('Referência', telemetry.r_rpm, ' RPM')}
          {metrica('Erro', telemetry.error, ' RPM')}
        </div>
      )}
      {phase === 'complete' && (
        <p className="text-sm">Ensaio encerrado. Consulte ou exporte os dados no histórico.</p>
      )}
    </>
  )
}
