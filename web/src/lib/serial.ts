import {
  createCommandFrame,
  type DeviceFrame,
  type JsonValue,
  MAX_FRAME_BYTES,
  parseDeviceFrame,
} from './protocolo'

interface SerialPortLike {
  readable: ReadableStream<Uint8Array> | null
  writable: WritableStream<Uint8Array> | null
  open(options: { baudRate: number }): Promise<void>
  close(): Promise<void>
}

interface WebSerialLike {
  requestPort(): Promise<SerialPortLike>
}

interface SerialNavigator extends Navigator {
  serial?: WebSerialLike
}

export interface SerialSession {
  send(command: string, id: number, args?: Record<string, JsonValue>): Promise<void>
  close(): Promise<void>
}

function getWebSerial(): WebSerialLike {
  const serial = (navigator as SerialNavigator).serial
  if (!serial) {
    throw new Error('Web Serial não está disponível neste navegador.')
  }
  return serial
}

export function consumeFrameLines(
  text: string,
  onFrame: (frame: DeviceFrame) => void,
  onError: (error: Error) => void,
): string {
  let pending = text
  let newlineIndex = pending.indexOf('\n')

  while (newlineIndex !== -1) {
    const line = pending.slice(0, newlineIndex).replace(/\r$/, '')
    pending = pending.slice(newlineIndex + 1)
    if (line.trim()) {
      try {
        onFrame(parseDeviceFrame(line))
      } catch (error) {
        onError(error instanceof Error ? error : new Error(String(error)))
      }
    }
    newlineIndex = pending.indexOf('\n')
  }

  if (new TextEncoder().encode(pending).byteLength > MAX_FRAME_BYTES) {
    throw new Error(`Quadro serial incompleto excede ${MAX_FRAME_BYTES} bytes.`)
  }
  return pending
}

export async function connectSerial(
  onFrame: (frame: DeviceFrame) => void,
  onError: (error: Error) => void,
  onDisconnect: () => void,
): Promise<SerialSession> {
  const port = await getWebSerial().requestPort()
  await port.open({ baudRate: 115200 })

  if (!port.readable || !port.writable) {
    await port.close()
    throw new Error('A porta serial não disponibilizou os streams de leitura e escrita.')
  }

  const reader = port.readable.getReader()
  const writer = port.writable.getWriter()
  const decoder = new TextDecoder()
  const encoder = new TextEncoder()
  let pending = ''
  let closing = false
  let closed = false
  let closeTask: Promise<void> | null = null

  const readTask = (async () => {
    try {
      while (!closing) {
        const { value, done } = await reader.read()
        if (done) break
        if (value) {
          pending += decoder.decode(value, { stream: true })
          pending = consumeFrameLines(pending, onFrame, onError)
        }
      }
      pending += decoder.decode()
      if (pending.trim()) {
        onError(new Error('Quadro serial final sem terminador de linha; descartado.'))
      }
    } catch (error) {
      if (!closing) {
        onError(error instanceof Error ? error : new Error(String(error)))
      }
    } finally {
      closed = true
      onDisconnect()
    }
  })()

  return {
    async send(command, id, args) {
      if (closing || closed) {
        throw new Error('A conexão serial não está aberta.')
      }
      const frame = createCommandFrame(command, id, args)
      await writer.write(encoder.encode(`${JSON.stringify(frame)}\n`))
    },
    async close() {
      if (closeTask) return closeTask
      closeTask = (async () => {
        closing = true
        let failed = false
        let closeError: unknown

        try {
          await reader.cancel()
        } catch (error) {
          failed = true
          closeError = error
        }

        await readTask

        try {
          reader.releaseLock()
        } catch (error) {
          if (!failed) closeError = error
          failed = true
        }

        try {
          await writer.close()
        } catch (error) {
          if (!failed) closeError = error
          failed = true
        } finally {
          writer.releaseLock()
        }

        try {
          await port.close()
        } catch (error) {
          if (!failed) closeError = error
          failed = true
        }

        if (failed) throw closeError
      })()
      return closeTask
    },
  }
}
