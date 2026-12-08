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
            className="flex min-w-0 items-center gap-3 text-left"
            onClick={() => navegar(urlListaExperimentos(rotaListaPadrao))}
          >
            <img
              src={`${import.meta.env.BASE_URL}logo.svg`}
              alt=""
              className="size-10 shrink-0 rounded-xl"
              aria-hidden="true"
            />
            <span className="min-w-0">
              <span className="block text-base font-semibold tracking-tight sm:text-lg">
                Controle Digital de Velocidade de Motor CC
              </span>
              <span className="block text-xs text-muted-foreground">
                Sistemas de Controle II · UNIVASF · Lugar das Raízes · Tustin
              </span>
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
            <Button asChild size="icon-sm" variant="ghost">
              <a
                href="https://github.com/mateusjrcavalcanti/controle-digital-velocidade-motor-cc"
                target="_blank"
                rel="noopener noreferrer"
                aria-label="Abrir repositório no GitHub"
                title="Repositório no GitHub"
              >
                <svg viewBox="0 0 24 24" fill="currentColor" aria-hidden="true">
                  <path d="M12 .5C5.65.5.5 5.65.5 12c0 5.08 3.29 9.39 7.86 10.91.58.11.79-.25.79-.56v-2.03c-3.2.69-3.88-1.36-3.88-1.36-.52-1.33-1.27-1.68-1.27-1.68-1.04-.71.08-.7.08-.7 1.15.08 1.75 1.18 1.75 1.18 1.02 1.75 2.68 1.24 3.33.95.1-.74.4-1.24.72-1.53-2.55-.29-5.23-1.27-5.23-5.68 0-1.25.45-2.27 1.18-3.07-.12-.29-.51-1.45.11-3.02 0 0 .96-.31 3.15 1.17A10.96 10.96 0 0 1 12 6.84c.97 0 1.95.13 2.86.39 2.19-1.48 3.15-1.17 3.15-1.17.62 1.57.23 2.73.11 3.02.74.8 1.18 1.82 1.18 3.07 0 4.42-2.69 5.38-5.25 5.67.41.35.77 1.03.77 2.08v2.45c0 .31.21.68.8.56A11.51 11.51 0 0 0 23.5 12C23.5 5.65 18.35.5 12 .5Z" />
                </svg>
              </a>
            </Button>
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
