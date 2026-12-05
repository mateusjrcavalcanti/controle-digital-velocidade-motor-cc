import { createContext, useContext } from 'react'

import type { StatusFrame } from '@/lib/protocolo'

export interface UsbConnectionState {
  conectado: boolean
  conectando: boolean
  disponivel: boolean
  status: StatusFrame | null
  ensaioAtivo: boolean
  experimentoEmAndamento: string | null
  conectar: () => void
  desconectar: () => void
  parar: () => void
  emergencia: () => void
  voltarAoEnsaio: () => void
}

export const UsbConnectionContext = createContext<UsbConnectionState | null>(null)

export function useUsbConnection(): UsbConnectionState {
  const contexto = useContext(UsbConnectionContext)
  if (!contexto) throw new Error('Conexão USB fora do provedor.')
  return contexto
}
