# Arquitetura do sistema

```text
Sensor óptico ──> TIM2 / medição de RPM ──> controlador na STM32 ──> TIM15 / PWM ──> motor CC
                                      ↑                 │
                                      └── referência ───┘

Navegador <── USB CDC / JSON Lines ──> STM32
   │
   ├── sessões locais: IndexedDB
   └── consulta pública: data/publicados.json no GitHub Pages
```

## Firmware

- `firmware/bsp/`: acesso aos periféricos, captura do sensor, PWM e USB CDC.
- `firmware/control/`: identificação de planta, lugar das raízes, Tustin, simulação e PID.
- `firmware/safety/`: estados operacionais, limites, heartbeat e paradas.
- `firmware/comm/`: quadros JSON Lines de comandos, confirmação, status e telemetria.
- `firmware/core/`: inicialização e laço principal. O TIM6 determina o período atual de controle de 20 ms (50 Hz).
- `firmware/tests/`: testes executáveis no computador sem a placa.

O controlador e as decisões de segurança ficam na STM32. O navegador envia parâmetros e comandos, acompanha respostas e guarda o histórico; ele não calcula os ganhos do controlador.

## Interface web e persistência

A página inicial (`/`) lista os experimentos locais e publicados. Cada sessão possui um identificador e uma URL própria em `/experimentos/...`. O fluxo guiado tem quatro etapas: identificação, projeto contínuo, discretização e validação. O layout mantém o tema e os controles de conexão USB visíveis em todas as páginas; um contexto compartilha o estado da conexão entre elas.

Em `web/src/`, as páginas ficam em `pages/experimentos/`: `lista.tsx`, `detalhes.tsx` e `ensaio/index.tsx`, com uma componente por etapa ao lado do ensaio. `data/` cuida do histórico e da exportação; `components/` contém apenas elementos compartilhados e os componentes shadcn; `lib/` reúne protocolo e transporte serial. O estado operacional do ensaio fica em `hooks/use-laboratorio.ts`.

As sessões do navegador ficam no IndexedDB. Para tornar um ensaio consultável no site do GitHub Pages, exporta-se a sessão e usa-se `tools/publicar_experimento.py` para acrescentar uma versão revisada em `data/publicados.json`. O build da interface inclui esse arquivo estático. O GitHub Pages não recebe gravações diretamente da página.

O console `tools/serial_lab.py` oferece outra forma de enviar os mesmos comandos JSON Lines pela USB CDC, sem usar a interface web. Apenas um cliente deve manter a porta aberta por vez.
