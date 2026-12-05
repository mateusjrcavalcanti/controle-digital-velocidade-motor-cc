import type { ReactNode } from 'react'

import { UsbConnectionContext, type UsbConnectionState } from './usb-connection-context'

export function UsbConnectionProvider({
  value,
  children,
}: {
  value: UsbConnectionState
  children: ReactNode
}) {
  return <UsbConnectionContext.Provider value={value}>{children}</UsbConnectionContext.Provider>
}
