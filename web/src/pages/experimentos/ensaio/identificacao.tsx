import { metrica } from '@/components/metrica'
import { Button } from '@/components/ui/button'
import { Input } from '@/components/ui/input'
import { Label } from '@/components/ui/label'
import type { Laboratorio } from '@/hooks/use-laboratorio'
import { GraficoExperimento } from '@/pages/experimentos/grafico-experimento'

export function Identificacao({ lab }: { lab: Laboratorio }) {
  const {
    ppr,
    setPpr,
    u0,
    setU0,
    u1,
    setU1,
    phase,
    checklist,
    setChecklist,
    connected,
    busy,
    startIdentification,
    applyStep,
    finishIdentification,
    experiment,
    model,
    modelValidation,
  } = lab
  const acao =
    phase === 'collecting'
      ? finishIdentification
      : phase === 'stabilizing'
        ? applyStep
        : startIdentification
  const rotulo =
    phase === 'collecting'
      ? 'Encerrar ensaio e ajustar modelo'
      : phase === 'stabilizing'
        ? 'Aplicar degrau'
        : phase === 'idle'
          ? 'Iniciar ensaio'
          : phase === 'model' && !modelValidation
            ? 'Iniciar curva independente de validação'
            : phase === 'fitting'
              ? 'Aguardando modelo…'
              : 'Ensaio concluído'

  return (
    <>
      <div className="max-w-xs space-y-2">
        <Label htmlFor="ppr">Pulsos por volta do sensor (PPR medido)</Label>
        <Input
          id="ppr"
          type="number"
          min="1"
          step="1"
          disabled={phase !== 'idle'}
          placeholder="Informe o valor medido"
          value={ppr}
          onChange={(event) => setPpr(event.target.value)}
        />
      </div>
      <div className="grid gap-4 sm:grid-cols-2">
        <div className="space-y-2">
          <Label htmlFor="u0">Duty inicial (0–1)</Label>
          <Input
            id="u0"
            type="number"
            min="0"
            max="0.85"
            step="0.05"
            value={u0}
            onChange={(event) => setU0(event.target.value)}
          />
        </div>
        <div className="space-y-2">
          <Label htmlFor="u1">Duty final (0–1)</Label>
          <Input
            id="u1"
            type="number"
            min="0"
            max="0.85"
            step="0.05"
            value={u1}
            onChange={(event) => setU1(event.target.value)}
          />
        </div>
      </div>
      <p className="text-sm text-muted-foreground">
        Valores iniciais desta bancada: disco com 2 fendas e duty de 0,05 a 0,50. Confira esses
        valores se trocar o motor ou o sensor.
      </p>
      {phase === 'idle' && (
        <label className="flex items-start gap-2 text-sm">
          <input
            type="checkbox"
            checked={checklist}
            onChange={(event) => setChecklist(event.target.checked)}
          />
          Bancada validada, motor supervisionado e corte físico acessível.
        </label>
      )}
      <Button
        disabled={
          !connected ||
          busy ||
          !['idle', 'model', 'stabilizing', 'collecting'].includes(phase) ||
          (phase === 'model' && !!modelValidation) ||
          (phase === 'idle' && !checklist)
        }
        onClick={() => void acao()}
      >
        {rotulo}
      </Button>
      {phase === 'stabilizing' && (
        <p className="text-sm text-muted-foreground">
          Aguarde a RPM estabilizar no duty inicial; depois aplique o degrau.
        </p>
      )}
      {phase === 'collecting' && (
        <p className="text-sm text-muted-foreground">
          Mantenha o patamar final até estabilizar. Na curva de validação, registre pelo menos 5τ
          após o degrau.
        </p>
      )}
      {experiment && (
        <GraficoExperimento experiment={experiment} title="Resposta ao degrau (telemetria)" />
      )}
      {model ? (
        <div className="grid grid-cols-2 gap-3 sm:grid-cols-4">
          {metrica('K', model.data.k)}
          {metrica('τ', model.data.tau, ' s')}
          {metrica('θ', model.data.theta, ' s')}
          {metrica('RMSE', model.data.rmse, ' RPM')}
        </div>
      ) : (
        <p className="text-sm text-muted-foreground">
          Aguardando dados do motor para identificar G(s).
        </p>
      )}
      {modelValidation && (
        <p className="text-sm">
          Modelo validado em curva separada: RMSE {String(modelValidation.data.rmse)} RPM, MAE{' '}
          {String(modelValidation.data.mae)} RPM.
        </p>
      )}
    </>
  )
}
