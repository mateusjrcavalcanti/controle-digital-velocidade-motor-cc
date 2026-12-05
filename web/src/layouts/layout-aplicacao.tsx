import { ArrowLeft, Moon, Sun, Unplug, Usb } from 'lucide-react'
import type { ReactNode } from 'react'

import { Badge } from '@/components/ui/badge'
import { Button } from '@/components/ui/button'
import { Separator } from '@/components/ui/separator'
import { useUsbConnection } from '@/contexts/usb-connection-context'
import { useTheme } from '@/hooks/use-theme'
import { navegar, rotaListaPadrao, urlListaExperimentos } from '@/routes'

export function LayoutAplicacao({ children }: { children: ReactNode }) {
  const conexao = useUsbConnection()
  const { theme, toggleTheme } = useTheme()

  return (
    <div className="min-h-screen bg-background text-foreground">
      <header className="border-b bg-card/80">
        <div className="mx-auto flex max-w-6xl flex-wrap items-center justify-between gap-4 p-4 sm:px-6">
          <button
            type="button"
            className="min-w-0 text-left"
            onClick={() => navegar(urlListaExperimentos(rotaListaPadrao))}
          >
            <span className="block text-base font-semibold tracking-tight sm:text-lg">
              Controle Digital de Velocidade de Motor CC
            </span>
            <span className="block text-xs text-muted-foreground">
              Sistemas de Controle II · UNIVASF · Lugar das Raízes · Tustin
            </span>
          </button>
          <div className="flex flex-wrap items-center gap-2">
            <Badge
              variant={conexao.conectado ? 'default' : 'outline'}
              className="gap-1.5"
              aria-live="polite"
            >
              {conexao.conectado ? <Usb className="size-3.5" /> : <Unplug className="size-3.5" />}
              {conexao.conectado
                ? `STM32 · ${conexao.status?.state ?? 'conectada'}`
                : 'STM32 desconectada'}
            </Badge>
            {conexao.conectado ? (
              <Button size="sm" variant="outline" onClick={conexao.desconectar}>
                Desconectar
              </Button>
            ) : (
              <Button
                size="sm"
                disabled={!conexao.disponivel || conexao.conectando}
                onClick={conexao.conectar}
              >
                <Usb />
                {conexao.conectando ? 'Conectando…' : 'Conectar'}
              </Button>
            )}
            {conexao.conectado && (
              <>
                <Separator orientation="vertical" className="mx-1 hidden h-6 sm:block" />
                <Button size="sm" variant="outline" onClick={conexao.parar}>
                  Parar
                </Button>
                <Button size="sm" variant="destructive" onClick={conexao.emergencia}>
                  Emergência
                </Button>
              </>
            )}
            {conexao.conectado && !conexao.ensaioAtivo && conexao.experimentoEmAndamento && (
              <Button size="sm" variant="ghost" onClick={conexao.voltarAoEnsaio}>
                <ArrowLeft />
                Voltar ao ensaio
              </Button>
            )}
            <Separator orientation="vertical" className="mx-1 hidden h-6 sm:block" />
            <Button
              size="icon-sm"
              variant="ghost"
              onClick={toggleTheme}
              aria-label={theme === 'dark' ? 'Ativar tema claro' : 'Ativar tema escuro'}
            >
              {theme === 'dark' ? <Sun /> : <Moon />}
            </Button>
          </div>
        </div>
      </header>
      <main className="mx-auto w-full max-w-6xl space-y-6 px-4 py-6 sm:px-6 sm:py-8">
        {children}
      </main>
    </div>
  )
}
