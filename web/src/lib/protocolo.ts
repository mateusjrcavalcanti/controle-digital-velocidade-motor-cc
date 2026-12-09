export const MAX_FRAME_BYTES = 1024

export type JsonValue =
  string | number | boolean | null | JsonValue[] | { [key: string]: JsonValue }

export interface DeviceFrame {
  v: 1
  type?: string
  id?: number
  [key: string]: unknown
}

export interface CommandFrame {
  v: 1
  id: number
  cmd: string
  args?: Record<string, JsonValue>
}

export interface StatusFrame extends DeviceFrame {
  type: 'STATUS'
  t_us: number
  state: string
  mode: string
  armed: boolean
  fault: number
  ppr: number
  config_id: string
  model_id: string
  design_id: string
  max_rpm: number
  max_duty: number
  dropped: number
}

export interface TelemetryFrame extends DeviceFrame {
  type: 'TELEMETRY'
  session_id: number
  seq: number
  t_us: number
  mode: string
  state: string
  r_rpm: number
  rpm_raw: number
  rpm_filtered: number
  rpm_valid: boolean
  pulse_age_us: number
  pulse_count: number
  duty_command: number
  duty_applied: number
  disturbance: number
  error: number
  p: number
  i: number
  d: number
  saturation: boolean
  config_id: string
  fault: number
  dropped: number
  control_duration_us: number
  control_jitter_us: number
}

export interface JobResultFrame extends DeviceFrame {
  type: 'JOB_RESULT'
  job_id: number
  origin: string
  unit: string
  chunk_index: number
  total_chunks: number
  data: Record<string, unknown>
}

export interface JobProgressFrame extends DeviceFrame {
  type: 'JOB_PROGRESS'
  job_id: number
  progress_pct: number
  stage: string
}

export interface JobErrorFrame extends DeviceFrame {
  type: 'JOB_ERROR'
  job_id: number
  code: string
  message: string
}

export interface AckFrame extends DeviceFrame {
  type: 'ACK'
  cmd: string
  detail: string
}

export interface ErrorFrame extends DeviceFrame {
  type: 'ERR'
  code: string
  message: string
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value)
}

export function isStatusFrame(frame: DeviceFrame): frame is StatusFrame {
  return (
    frame.type === 'STATUS' && typeof frame.state === 'string' && typeof frame.mode === 'string'
  )
}

export function isTelemetryFrame(frame: DeviceFrame): frame is TelemetryFrame {
  return frame.type === 'TELEMETRY' && typeof frame.rpm_filtered === 'number'
}

export function isJobResultFrame(frame: DeviceFrame): frame is JobResultFrame {
  return frame.type === 'JOB_RESULT' && typeof frame.job_id === 'number' && isRecord(frame.data)
}

export function isJobProgressFrame(frame: DeviceFrame): frame is JobProgressFrame {
  return frame.type === 'JOB_PROGRESS' && typeof frame.job_id === 'number'
}

export function isJobErrorFrame(frame: DeviceFrame): frame is JobErrorFrame {
  return frame.type === 'JOB_ERROR' && typeof frame.message === 'string'
}

export function isAckFrame(frame: DeviceFrame): frame is AckFrame {
  return frame.type === 'ACK' && typeof frame.cmd === 'string'
}

export function isErrorFrame(frame: DeviceFrame): frame is ErrorFrame {
  return frame.type === 'ERR' && typeof frame.message === 'string'
}

export function parseDeviceFrame(line: string): DeviceFrame {
  if (new TextEncoder().encode(line).byteLength > MAX_FRAME_BYTES) {
    throw new Error(`Quadro excede o limite de ${MAX_FRAME_BYTES} bytes.`)
  }

  let value: unknown
  try {
    value = JSON.parse(line)
  } catch (error) {
    throw new Error('Quadro serial não contém JSON válido.', { cause: error })
  }

  if (!isRecord(value) || value.v !== 1) {
    throw new Error('Quadro serial inválido: versão de protocolo esperada é 1.')
  }
  if ('id' in value && (!Number.isSafeInteger(value.id) || Number(value.id) < 0)) {
    throw new Error('Quadro serial inválido: id deve ser um inteiro não negativo.')
  }

  return value as DeviceFrame
}

export function createCommandFrame(
  command: string,
  id: number,
  args?: Record<string, JsonValue>,
): CommandFrame {
  if (!command.trim()) {
    throw new Error('Comando serial não pode estar vazio.')
  }
  if (!Number.isSafeInteger(id) || id < 0) {
    throw new Error('Id do comando deve ser um inteiro não negativo.')
  }

  return args ? { v: 1, id, cmd: command, args } : { v: 1, id, cmd: command }
}
