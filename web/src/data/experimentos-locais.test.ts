import { describe, expect, it } from 'vitest'

import { ehExperimento, type Experiment } from '@/data/experimentos-locais'

import { gerarCsvTelemetria } from './exportacao'

describe('exportação e importação de experimentos', () => {
  const experiment: Experiment = {
    id: 'ensaio-12345678',
    startedAt: '2026-12-08T12:00:00.000Z',
    state: 'concluída',
    origin: 'MEDIDO',
    board: 'STM32',
    events: [
      { at: '2026-12-08T12:00:01.000Z', direction: 'tx', command: 'START' },
      {
        at: '2026-12-08T12:00:02.000Z',
        direction: 'rx',
        frame: { v: 1, type: 'TELEMETRY', seq: 1, t_us: 2000000, rpm_filtered: 123.4, r_rpm: 150 },
      },
    ],
  }

  it('valida um pacote exportado e rejeita eventos sem protocolo', () => {
    expect(ehExperimento(JSON.parse(JSON.stringify(experiment)))).toBe(true)
    expect(
      ehExperimento({ ...experiment, events: [{ at: 'x', direction: 'rx', frame: { v: 2 } }] }),
    ).toBe(false)
  })

  it('exporta somente amostras de telemetria com cabeçalho', () => {
    const csv = gerarCsvTelemetria(experiment)
    expect(csv.split('\n')).toHaveLength(3)
    expect(csv).toContain('"123.4"')
    expect(csv).not.toContain('START')
  })
})
