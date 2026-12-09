import { useCallback, useEffect, useRef, useState } from 'react'

import {
  criarExperimento,
  ehExperimento,
  type Experiment,
  CURRENT_STUDY_ID,
  listarExperimentos,
  salvarExperimento,
} from '@/data/experimentos-locais'
import {
  carregarExperimentoPublicado,
  carregarIndicePublicado,
  type EntradaPublicada,
} from '@/data/publicados'
import {
  type DeviceFrame,
  isAckFrame,
  isErrorFrame,
  isJobErrorFrame,
  isJobResultFrame,
  isStatusFrame,
  isTelemetryFrame,
  type JobResultFrame,
  type JsonValue,
  type StatusFrame,
  type TelemetryFrame,
} from '@/lib/protocolo'
import { connectSerial, type SerialSession } from '@/lib/serial'
import { navegar, urlDetalheExperimento, useRotaExperimento } from '@/routes'

type Phase =
  | 'idle'
  | 'stabilizing'
  | 'collecting'
  | 'fitting'
  | 'model'
  | 'designing'
  | 'design'
  | 'discretized'
  | 'simulating'
  | 'simulated'
  | 'applied'
  | 'running'
  | 'complete'
type Pending = { resolve: () => void; reject: (error: Error) => void; timer: number }
function message(error: unknown) {
  return error instanceof Error ? error.message : String(error)
}

export function useLaboratorio() {
  const port = useRef<SerialSession | null>(null)
  const commandId = useRef(1)
  const pending = useRef(new Map<number, Pending>())
  const jobChunks = useRef(new Map<number, { total: number; received: Set<number> }>())
  const active = useRef<Experiment | null>(null)
  const saveTimer = useRef<number | null>(null)
  const [connected, setConnected] = useState(false)
  const [connecting, setConnecting] = useState(false)
  const [busy, setBusy] = useState(false)
  const [error, setError] = useState('')
  const [notice, setNotice] = useState('')
  const route = useRotaExperimento()
  const [phase, setPhase] = useState<Phase>('idle')
  const [experiment, setExperiment] = useState<Experiment | null>(null)
  const [history, setHistory] = useState<Experiment[]>([])
  const [historyReady, setHistoryReady] = useState(false)
  const [publishedSelected, setPublishedSelected] = useState<Experiment | null>(null)
  const [published, setPublished] = useState<EntradaPublicada[]>([])
  const [publishedReady, setPublishedReady] = useState(false)
  const [status, setStatus] = useState<StatusFrame | null>(null)
  const [telemetry, setTelemetry] = useState<TelemetryFrame | null>(null)
  const [model, setModel] = useState<JobResultFrame | null>(null)
  const [modelValidation, setModelValidation] = useState<JobResultFrame | null>(null)
  const [validatingModel, setValidatingModel] = useState(false)
  const [design, setDesign] = useState<JobResultFrame | null>(null)
  const [simulation, setSimulation] = useState<JobResultFrame | null>(null)
  const [tustinResult, setTustinResult] = useState<JobResultFrame | null>(null)
  const [checklist, setChecklist] = useState(false)
  const [ppr, setPpr] = useState('2')
  const [u0, setU0] = useState('0.05')
  const [u1, setU1] = useState('0.50')
  const [overshoot, setOvershoot] = useState('10')
  const [settling, setSettling] = useState('1.2')
  const [candidateIndex, setCandidateIndex] = useState('0')
  const [ts, setTs] = useState('0.02')
  const [rpm, setRpm] = useState('600')

  const idPublicado = route.kind === 'detail' && route.source === 'published' ? route.id : null
  useEffect(() => {
    if (!idPublicado) return
    const entry = published.find((item) => item.id === idPublicado)
    if (!entry) return
    let cancelled = false
    void carregarExperimentoPublicado(entry)
      .then((item) => {
        if (!cancelled) setPublishedSelected(item)
      })
      .catch((cause) => {
        if (!cancelled) setError(message(cause))
      })
    return () => {
      cancelled = true
    }
  }, [idPublicado, published])
  const refreshHistory = useCallback(async () => {
    try {
      setHistory(await listarExperimentos())
    } catch (cause) {
      setError(`Histórico local: ${message(cause)}`)
    }
  }, [])
  useEffect(() => {
    listarExperimentos()
      .then(async (items) => {
        const interrupted = items.map((item) =>
          item.state === 'em andamento'
            ? { ...item, state: 'interrompida' as const, endedAt: new Date().toISOString() }
            : item,
        )
        await Promise.all(
          interrupted.filter((item, index) => item !== items[index]).map(salvarExperimento),
        )
        setHistory(interrupted)
        setHistoryReady(true)
      })
      .catch(() => setHistoryReady(true))
    carregarIndicePublicado()
      .then(setPublished)
      .catch(() => setPublished([]))
      .finally(() => setPublishedReady(true))
  }, [refreshHistory])

  const persist = useCallback((item: Experiment) => {
    active.current = item
    setExperiment(item)
    if (saveTimer.current !== null) return
    saveTimer.current = window.setTimeout(() => {
      const snapshot = active.current
      if (snapshot)
        void salvarExperimento(snapshot).catch((cause) =>
          setError(`Falha ao salvar sessão: ${message(cause)}`),
        )
      saveTimer.current = null
    }, 250)
  }, [])
  const invalidateDesign = useCallback(() => {
    setDesign(null)
    setTustinResult(null)
    setSimulation(null)
    setPhase('model')
    if (active.current) {
      const next = { ...active.current }
      delete next.design
      delete next.tustin
      delete next.simulation
      persist(next)
    }
  }, [persist])
  const chooseCandidate = (index: string) => {
    setCandidateIndex(index)
    setTustinResult(null)
    setSimulation(null)
    setPhase('design')
    if (active.current) {
      const next = { ...active.current }
      delete next.tustin
      delete next.simulation
      persist(next)
    }
  }
  const flush = useCallback(async () => {
    if (saveTimer.current !== null) {
      window.clearTimeout(saveTimer.current)
      saveTimer.current = null
    }
    if (active.current) await salvarExperimento(active.current)
    await refreshHistory()
  }, [refreshHistory])
  const record = useCallback(
    (event: Experiment['events'][number]) => {
      if (!active.current) return
      const old = active.current
      const next = { ...old, events: [...old.events, event] }
      if (event.frame && isJobResultFrame(event.frame)) {
        if (
          ['branches', 'candidates', 'locus_meta', 'sensitivity'].includes(
            String(event.frame.data.kind),
          )
        )
          next.design = {
            ...next.design,
            [`${event.frame.data.kind}_${String(event.frame.data.start)}`]: event.frame.data,
          }
        else if (event.frame.data.kind === 'series')
          next.simulation = {
            ...next.simulation,
            [`${String(event.frame.data.series)}_${String(event.frame.data.start)}`]:
              event.frame.data,
          }
        else if (event.frame.data.validation === true) next.modelValidation = event.frame.data
        else if ('model_id' in event.frame.data && 'tau' in event.frame.data)
          next.model = event.frame.data
        else if ('design_id' in event.frame.data && 'kp' in event.frame.data)
          next.design = { ...next.design, ...event.frame.data }
        else if ('a1' in event.frame.data && 'b0' in event.frame.data)
          next.tustin = event.frame.data
        else if (event.frame.origin === 'SIMULADO') next.simulation = event.frame.data
      }
      persist(next)
    },
    [persist],
  )

  const incoming = useCallback(
    (frame: DeviceFrame) => {
      record({ at: new Date().toISOString(), direction: 'rx', frame })
      if (isStatusFrame(frame)) setStatus(frame)
      if (isTelemetryFrame(frame)) setTelemetry(frame)
      if (isJobResultFrame(frame)) {
        let complete = true
        if (frame.job_id > 0 && frame.total_chunks > 1) {
          const job = jobChunks.current.get(frame.job_id) ?? {
            total: frame.total_chunks,
            received: new Set<number>(),
          }
          job.received.add(frame.chunk_index)
          jobChunks.current.set(frame.job_id, job)
          complete = job.received.size === job.total
          if (complete) jobChunks.current.delete(frame.job_id)
        }
        if (frame.data.validation === true) {
          setModelValidation(frame)
          setPhase('model')
        } else if ('model_id' in frame.data && 'tau' in frame.data) {
          setModel(frame)
          setModelValidation(null)
          setPhase('model')
        } else if ('design_id' in frame.data && 'kp' in frame.data) {
          setDesign(frame)
          setCandidateIndex(String(frame.data.candidate_index ?? 0))
          if (complete) setPhase('design')
        } else if (
          ['branches', 'candidates', 'locus_meta', 'sensitivity'].includes(String(frame.data.kind))
        ) {
          if (complete) setPhase('design')
        } else if ('a1' in frame.data && 'b0' in frame.data) {
          setTustinResult(frame)
          setPhase('discretized')
        } else if (frame.origin === 'SIMULADO') {
          if (frame.data.kind !== 'series') setSimulation(frame)
          if (complete) setPhase('simulated')
        }
      }
      if (isAckFrame(frame) || isErrorFrame(frame)) {
        const item = typeof frame.id === 'number' ? pending.current.get(frame.id) : undefined
        if (item && typeof frame.id === 'number') {
          window.clearTimeout(item.timer)
          pending.current.delete(frame.id)
          if (isAckFrame(frame)) item.resolve()
          else item.reject(new Error(`${frame.code}: ${frame.message}`))
        }
        if (isErrorFrame(frame)) setError(`${frame.code}: ${frame.message}`)
      }
      if (isJobErrorFrame(frame)) {
        setError(`${frame.code}: ${frame.message}`)
        setBusy(false)
        jobChunks.current.delete(frame.job_id)
        setPhase((current) => {
          if (current === 'designing') return 'model'
          if (current === 'simulating') return 'discretized'
          if (current === 'fitting') return 'idle'
          return current
        })
      }
    },
    [record],
  )

  const send = useCallback(
    (cmd: string, args?: Record<string, JsonValue>): Promise<void> => {
      if (!port.current)
        return Promise.reject(new Error('Conecte a placa USB antes de enviar comandos.'))
      const id = commandId.current++
      record({ at: new Date().toISOString(), direction: 'tx', command: cmd, args })
      return new Promise((resolve, reject) => {
        const timer = window.setTimeout(() => {
          pending.current.delete(id)
          reject(new Error(`Sem confirmação do STM32 para ${cmd}.`))
        }, 5000)
        pending.current.set(id, { resolve, reject, timer })
        port.current!.send(cmd, id, args).catch((cause) => {
          window.clearTimeout(timer)
          pending.current.delete(id)
          reject(cause)
        })
      })
    },
    [record],
  )

  useEffect(() => {
    if (!connected) return
    const timer = window.setInterval(() => {
      if (port.current) void port.current.send('HEARTBEAT', commandId.current++).catch(() => {})
    }, 1000)
    return () => window.clearInterval(timer)
  }, [connected])

  useEffect(() => {
    if (!connected) return
    const timer = window.setInterval(() => {
      for (const [jobId, job] of jobChunks.current) {
        const missing = Array.from({ length: job.total }, (_, index) => index).find(
          (index) => !job.received.has(index),
        )
        if (missing !== undefined && port.current)
          void port.current
            .send('GET_RESULT', commandId.current++, { job_id: jobId, chunk_index: missing })
            .catch(() => {})
      }
    }, 2000)
    return () => window.clearInterval(timer)
  }, [connected])

  const connect = async () => {
    setConnecting(true)
    setError('')
    try {
      port.current = await connectSerial(
        incoming,
        (cause) => setError(message(cause)),
        () => {
          setConnected(false)
          for (const item of pending.current.values()) {
            window.clearTimeout(item.timer)
            item.reject(new Error('Porta desconectada.'))
          }
          pending.current.clear()
          if (active.current?.state === 'em andamento') {
            const interrupted = {
              ...active.current,
              state: 'interrompida' as const,
              endedAt: new Date().toISOString(),
            }
            persist(interrupted)
            void salvarExperimento(interrupted).catch((cause) =>
              setError(`Falha ao salvar sessão: ${message(cause)}`),
            )
          }
        },
      )
      setConnected(true)
      await port.current.send('STATUS', commandId.current++)
    } catch (cause) {
      setError(message(cause))
    } finally {
      setConnecting(false)
    }
  }
  const disconnect = async () => {
    try {
      await port.current?.close()
    } catch (cause) {
      setError(message(cause))
    }
    port.current = null
    setConnected(false)
    try {
      await flush()
    } catch (cause) {
      setError(message(cause))
    }
  }
  const startNew = async () => {
    try {
      if (active.current?.state === 'em andamento') {
        if (connected && ['stabilizing', 'collecting', 'running'].includes(phase))
          await send('STOP')
        persist({ ...active.current, state: 'interrompida', endedAt: new Date().toISOString() })
        await flush()
      }
      const item = criarExperimento()
      persist(item)
      await salvarExperimento(item)
      await refreshHistory()
      setModel(null)
      jobChunks.current.clear()
      setModelValidation(null)
      setValidatingModel(false)
      setDesign(null)
      setCandidateIndex('0')
      setSimulation(null)
      setTustinResult(null)
      setPhase('idle')
      setChecklist(false)
      navegar(urlDetalheExperimento('local', item.id))
      setNotice('Novo experimento criado. Conecte a placa para começar.')
    } catch (cause) {
      setError(message(cause))
    }
  }
  const stop = async () => {
    setError('')
    try {
      await send('STOP')
      setPhase('complete')
      if (active.current)
        persist({ ...active.current, state: 'concluída', endedAt: new Date().toISOString() })
      await flush()
    } catch (cause) {
      setError(message(cause))
    }
  }
  const run = async (action: () => Promise<void>) => {
    setBusy(true)
    setError('')
    setNotice('')
    try {
      await action()
    } catch (cause) {
      setError(message(cause))
    } finally {
      setBusy(false)
    }
  }
  const startIdentification = () =>
    run(async () => {
      if (!checklist) throw new Error('Confirme a preparação e a supervisão da bancada.')
      if (!active.current) throw new Error('Inicie um novo experimento.')
      if (phase !== 'idle' && !(phase === 'model' && model && !modelValidation))
        throw new Error('A identificação já foi concluída nesta sessão.')
      setValidatingModel(phase === 'model')
      if (!Number.isInteger(Number(ppr)) || Number(ppr) < 1)
        throw new Error('Informe o PPR medido do sensor.')
      if (!(Number(u0) >= 0 && Number(u1) > Number(u0) && Number(u1) <= (status?.max_duty ?? 0.85)))
        throw new Error('Escolha patamares válidos dentro do limite de duty.')
      try {
        await send('SET_PPR', { ppr: Number(ppr) })
        await send('MODE', { mode: 'IDENTIFICATION' })
        await send('SET_DUTY', { duty: Number(u0) })
        await send('HEARTBEAT')
        await send('ARM', { checklist_ok: true })
        await send('START')
        await send('IDENTIFY_START', { u0: Number(u0), u1: Number(u1) })
        setPhase('stabilizing')
      } catch (cause) {
        await send('STOP').catch(() => {})
        throw cause
      }
    })
  const applyStep = () =>
    run(async () => {
      await send('SET_DUTY', { duty: Number(u1) })
      setPhase('collecting')
    })
  const finishIdentification = () =>
    run(async () => {
      await send('IDENTIFY_STOP')
      await send('STOP')
      setPhase('fitting')
      if (validatingModel) {
        try {
          await send('VALIDATE_MODEL', { model_id: String(model?.data.model_id) })
        } catch (cause) {
          setPhase('model')
          throw cause
        }
      } else {
        await send('FIT_MODEL')
      }
    })
  const calculateDesign = () =>
    run(async () => {
      if (!model || !modelValidation) throw new Error('Identifique e valide o modelo primeiro.')
      invalidateDesign()
      await send('MODE', { mode: 'DESIGN' })
      setPhase('designing')
      await send('DESIGN_LR', {
        model_id: String(model.data.model_id),
        overshoot_pct: Number(overshoot),
        settling_s: Number(settling),
      })
    })
  const discretize = () =>
    run(async () => {
      if (!design) throw new Error('Calcule primeiro o controlador contínuo.')
      if (!(Number(ts) > 0)) throw new Error('Informe um período de amostragem válido.')
      if (!Number.isInteger(Number(candidateIndex)) || Number(candidateIndex) < 0)
        throw new Error('Selecione um candidato válido.')
      setTustinResult(null)
      await send('SELECT_CANDIDATE', {
        design_id: String(design.data.design_id),
        candidate_index: Number(candidateIndex),
      })
      await send('DISCRETIZE_TUSTIN', {
        design_id: String(design.data.design_id),
        ts_s: Number(ts),
        pi_baseline: false,
      })
    })
  const simulate = () =>
    run(async () => {
      setPhase('simulating')
      await send('SIMULATE', {
        design_id: String(design?.data.design_id),
        rpm: Number(rpm),
        duration_s: 3,
      })
    })
  const apply = () =>
    run(async () => {
      await send('MODE', { mode: 'IDLE' })
      await send('APPLY_DESIGN', { design_id: String(design?.data.design_id) })
      setPhase('applied')
    })
  const startValidation = () =>
    run(async () => {
      if (!checklist) throw new Error('Confirme a preparação e a supervisão da bancada.')
      if (!active.current) throw new Error('Inicie um novo experimento.')
      if (!(Number(rpm) >= 0 && Number(rpm) <= (status?.max_rpm ?? 0)))
        throw new Error('Referência fora do limite informado pela placa.')
      try {
        await send('MODE', { mode: 'PID' })
        await send('HEARTBEAT')
        await send('ARM', { checklist_ok: true })
        await send('SET_RPM', { rpm: Number(rpm) })
        await send('START')
        setPhase('running')
      } catch (cause) {
        await send('STOP').catch(() => {})
        throw cause
      }
    })
  const importFile = async (file: File | undefined) => {
    if (!file) return
    try {
      if (file.size > 20_000_000) throw new Error('Arquivo maior que 20 MB.')
      const item: unknown = JSON.parse(await file.text())
      if (!ehExperimento(item)) throw new Error('Arquivo de experimento inválido.')
      const imported = {
        ...item,
        id: crypto.randomUUID(),
        studyId: CURRENT_STUDY_ID,
        state: 'concluída' as const,
      }
      await salvarExperimento(imported)
      await refreshHistory()
      navegar(urlDetalheExperimento('local', imported.id))
    } catch (cause) {
      setError(message(cause))
    }
  }
  return {
    route,
    connected,
    connecting,
    busy,
    error,
    notice,
    phase,
    experiment,
    history,
    historyReady,
    publishedSelected,
    published,
    publishedReady,
    status,
    telemetry,
    model,
    modelValidation,
    design,
    simulation,
    tustinResult,
    checklist,
    ppr,
    u0,
    u1,
    overshoot,
    settling,
    candidateIndex,
    ts,
    rpm,
    setChecklist,
    setPpr,
    setU0,
    setU1,
    setOvershoot,
    setSettling,
    setCandidateIndex,
    chooseCandidate,
    setTs,
    setRpm,
    setSimulation,
    setTustinResult,
    setPhase,
    setError,
    invalidateDesign,
    connect,
    disconnect,
    startNew,
    stop,
    send,
    startIdentification,
    applyStep,
    finishIdentification,
    calculateDesign,
    discretize,
    simulate,
    apply,
    startValidation,
    importFile,
  }
}
export type Laboratorio = ReturnType<typeof useLaboratorio>
