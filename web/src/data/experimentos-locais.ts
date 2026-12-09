import type { DeviceFrame, JsonValue } from '@/lib/protocolo'

const DATABASE = 'controle-motor-experimentos'
const SESSIONS = 'sessions'
const EVENTS = 'events'
const VERSION = 2
export const CURRENT_STUDY_ID = 'controle-velocidade-serie-2026-12-08'

export interface ExperimentEvent {
  at: string
  direction: 'tx' | 'rx'
  command?: string
  args?: Record<string, JsonValue>
  frame?: DeviceFrame
}

// A análise documenta a decisão de projeto; os eventos preservam a medição original.
export interface ExperimentAnalysis {
  studyId: string
  attempt: number
  previousExperimentId?: string
  objective: string
  hypothesis: string
  choices: Array<{ parameter: string; value: number | string; unit?: string; reason: string }>
  targets: { referenceRpm: number; maxOvershootPct: number; settlingS: number }
  results: {
    simulatedOvershootPct?: number
    measuredOvershootPct?: number
    finalRpm?: number
    validationRmse?: number
    settling5PctS?: number
  }
  assessment: {
    conclusion: string
    decision: 'test_again' | 'accept' | 'stop'
    nextChange?: string
  }
}

export interface Experiment {
  id: string
  studyId?: string
  startedAt: string
  endedAt?: string
  state: 'em andamento' | 'concluída' | 'interrompida'
  origin: 'MEDIDO' | 'SIMULADO'
  board: string
  model?: Record<string, unknown>
  modelValidation?: Record<string, unknown>
  design?: Record<string, unknown>
  simulation?: Record<string, unknown>
  tustin?: Record<string, unknown>
  analysis?: ExperimentAnalysis
  events: ExperimentEvent[]
}

function openDatabase(): Promise<IDBDatabase> {
  return new Promise((resolve, reject) => {
    const request = indexedDB.open(DATABASE, VERSION)
    request.onupgradeneeded = () => {
      if (!request.result.objectStoreNames.contains(SESSIONS))
        request.result.createObjectStore(SESSIONS, { keyPath: 'id' })
      if (!request.result.objectStoreNames.contains(EVENTS)) {
        const store = request.result.createObjectStore(EVENTS, { keyPath: ['sessionId', 'index'] })
        store.createIndex('sessionId', 'sessionId')
      }
    }
    request.onsuccess = () => resolve(request.result)
    request.onerror = () => reject(request.error)
  })
}

const savedCounts = new Map<string, number>()
const pendingWrites = new Map<string, Promise<void>>()

async function writeExperiment(experiment: Experiment): Promise<void> {
  const db = await openDatabase()
  try {
    await new Promise<void>((resolve, reject) => {
      const tx = db.transaction([SESSIONS, EVENTS], 'readwrite')
      const from = savedCounts.get(experiment.id) ?? 0
      tx.objectStore(SESSIONS).put({ ...experiment, events: [] })
      for (let index = from; index < experiment.events.length; index++) {
        tx.objectStore(EVENTS).put({
          sessionId: experiment.id,
          index,
          event: experiment.events[index],
        })
      }
      tx.oncomplete = () => {
        savedCounts.set(experiment.id, experiment.events.length)
        resolve()
      }
      tx.onerror = () => reject(tx.error)
      tx.onabort = () => reject(tx.error)
    })
  } finally {
    db.close()
  }
}

export function salvarExperimento(experiment: Experiment): Promise<void> {
  const previous = pendingWrites.get(experiment.id) ?? Promise.resolve()
  const next = previous.catch(() => {}).then(() => writeExperiment(experiment))
  pendingWrites.set(experiment.id, next)
  void next
    .finally(() => {
      if (pendingWrites.get(experiment.id) === next) pendingWrites.delete(experiment.id)
    })
    .catch(() => {})
  return next
}

export async function listarExperimentos(): Promise<Experiment[]> {
  const db = await openDatabase()
  try {
    return await new Promise<Experiment[]>((resolve, reject) => {
      const tx = db.transaction([SESSIONS, EVENTS], 'readonly')
      const sessionsRequest = tx.objectStore(SESSIONS).getAll()
      const eventsRequest = tx.objectStore(EVENTS).getAll()
      tx.oncomplete = () => {
        const grouped = new Map<string, Array<{ index: number; event: ExperimentEvent }>>()
        for (const row of eventsRequest.result as Array<{
          sessionId: string
          index: number
          event: ExperimentEvent
        }>) {
          const group = grouped.get(row.sessionId) ?? []
          group.push(row)
          grouped.set(row.sessionId, group)
        }
        const sessions = (sessionsRequest.result as Experiment[]).map((session) => ({
          ...session,
          events: grouped.has(session.id)
            ? grouped
                .get(session.id)!
                .sort((a, b) => a.index - b.index)
                .map((row) => row.event)
            : (session.events ?? []),
        }))
        resolve(
          sessions
            .filter((item) => item.studyId === CURRENT_STUDY_ID)
            .sort((a, b) => b.startedAt.localeCompare(a.startedAt)),
        )
      }
      tx.onerror = () => reject(tx.error)
      tx.onabort = () => reject(tx.error)
    })
  } finally {
    db.close()
  }
}

export function criarExperimento(): Experiment {
  return {
    id: crypto.randomUUID(),
    studyId: CURRENT_STUDY_ID,
    startedAt: new Date().toISOString(),
    state: 'em andamento',
    origin: 'MEDIDO',
    board: 'WeAct STM32H723VGT6 · PICDEM DM163029',
    events: [],
  }
}

export function ehExperimento(value: unknown): value is Experiment {
  if (!value || typeof value !== 'object') return false
  const item = value as Partial<Experiment>
  return (
    typeof item.id === 'string' &&
    item.id.length > 0 &&
    typeof item.startedAt === 'string' &&
    !Number.isNaN(Date.parse(item.startedAt)) &&
    Array.isArray(item.events) &&
    item.events.length <= 100000 &&
    item.events.every(
      (event) =>
        event &&
        typeof event === 'object' &&
        typeof event.at === 'string' &&
        (event.direction === 'tx' || event.direction === 'rx') &&
        (event.frame === undefined || (event.frame && event.frame.v === 1)),
    ) &&
    (item.origin === 'MEDIDO' || item.origin === 'SIMULADO')
  )
}
