import { describe, expect, it } from 'vitest'

import {
  createCommandFrame,
  isStatusFrame,
  isTelemetryFrame,
  MAX_FRAME_BYTES,
  parseDeviceFrame,
} from './protocolo'
import { consumeFrameLines } from './serial'

describe('protocolo serial', () => {
  it('aceita quadros JSON versionados e identifica a mensagem', () => {
    const frame = parseDeviceFrame('{"v":1,"id":7,"type":"STATUS","state":"IDLE","mode":"IDLE"}')
    expect(frame).toEqual({
      v: 1,
      id: 7,
      type: 'STATUS',
      state: 'IDLE',
      mode: 'IDLE',
    })
    expect(isStatusFrame(frame)).toBe(true)
    expect(isTelemetryFrame(frame)).toBe(false)
  })

  it('rejeita versão, JSON ou id inválidos', () => {
    expect(() => parseDeviceFrame('{"v":2}')).toThrow(/versão/)
    expect(() => parseDeviceFrame('{')).toThrow(/JSON válido/)
    expect(() => parseDeviceFrame('{"v":1,"id":-1}')).toThrow(/id/)
  })

  it('limita o tamanho do quadro e valida os comandos enviados', () => {
    expect(() => parseDeviceFrame(`{"v":1,"data":"${'x'.repeat(MAX_FRAME_BYTES)}"}`)).toThrow(
      /excede/,
    )
    expect(createCommandFrame('STOP', 4)).toEqual({ v: 1, id: 4, cmd: 'STOP' })
    expect(
      createCommandFrame('DESIGN_LR', 42, {
        model_id: 'm1',
        overshoot_pct: 10,
        settling_s: 1.5,
      }),
    ).toEqual({
      v: 1,
      id: 42,
      cmd: 'DESIGN_LR',
      args: { model_id: 'm1', overshoot_pct: 10, settling_s: 1.5 },
    })
    expect(() => createCommandFrame('', 4)).toThrow(/vazio/)
    expect(() => createCommandFrame('STOP', -1)).toThrow(/inteiro/)
  })

  it('recompõe quadros fragmentados e informa linhas malformadas', () => {
    const frames: unknown[] = []
    const errors: Error[] = []
    const onFrame = (frame: unknown) => frames.push(frame)
    const onError = (error: Error) => errors.push(error)

    const partial = consumeFrameLines('{"v":1,"id":9', onFrame, onError)
    expect(partial).toBe('{"v":1,"id":9')
    expect(consumeFrameLines(`${partial},"type":"STATUS"}\n`, onFrame, onError)).toBe('')
    expect(frames).toEqual([{ v: 1, id: 9, type: 'STATUS' }])

    consumeFrameLines('not-json\n', onFrame, onError)
    expect(errors).toHaveLength(1)
  })
})
