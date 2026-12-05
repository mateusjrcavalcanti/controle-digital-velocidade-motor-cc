# Interface web — Controle Digital de Velocidade de Motor CC

Interface React/TypeScript do projeto **Controle Digital de Velocidade de Motor CC**, desenvolvido para **Sistemas de Controle II** da **UNIVASF**. Ela acompanha as quatro etapas do trabalho: identificação do motor CC, projeto contínuo pelo lugar das raízes, discretização por Tustin e validação. A tela mostra uma ação principal por vez. O navegador envia comandos JSON Lines ao STM32 pela USB CDC; os cálculos de identificação, controlador e Tustin são feitos no firmware. A equipe está no [README principal](../README.md).

Requer Node.js 22.12+ e pnpm 11.

```bash
pnpm install --frozen-lockfile
pnpm dev
pnpm test
pnpm lint
pnpm format
pnpm build
```

## Qualidade do código

`pnpm lint` executa oxlint, ESLint, verificação do Prettier e validação da ordem do `package.json`. `pnpm format` formata os arquivos web, ordena imports e classes Tailwind e organiza os pacotes. O ESLint verifica regras de React e Tailwind CSS 4; o Prettier usa `src/index.css` para reconhecer as classes e os tokens do tema.

O workflow do GitHub Pages executa instalação com o lockfile, lint, testes e build antes da publicação.

## Organização do código

- `src/pages/experimentos/`: listagem, detalhes e ensaio. As quatro etapas ficam ao lado de `ensaio/index.tsx`.
- `src/components/`: componentes compartilhados e elementos `ui/` do shadcn.
- `src/data/`: histórico local, resultados publicados e exportação.
- `src/hooks/use-laboratorio.ts`: estado do ensaio e comandos enviados à placa.
- `src/contexts/`, `src/layouts/` e `src/routes.ts`: conexão USB global, layout e navegação. Arquivos de Context/Provider e o hook de tema seguem a nomenclatura do React em inglês.
- `src/lib/`: protocolo JSON Lines e transporte serial.

Web Serial requer navegador compatível em `localhost` ou HTTPS. A escolha da porta USB exige ação do usuário. A página não arma o motor ao conectar. O período de amostragem da implementação atual está fixado em 20 ms pelo TIM6; a interface não permite escolher outro valor até que o temporizador seja configurável e medido. A etapa de identificação pede o PPR medido do sensor. O ensaio físico requer montagem validada, supervisão presencial e corte físico disponível; STOP/ESTOP por software não substituem esse corte.

## Histórico

Cada novo experimento cria uma sessão separada no IndexedDB do navegador. Quadros recebidos, comandos, modelo, projeto e telemetria são registrados ao longo do ensaio. A tabela inicial permite abrir sessões locais após reabrir a página, sem placa conectada, e baixar JSON/CSV. Sessões interrompidas são preservadas. Esses dados pertencem ao perfil do navegador; exporte o JSON para cópia ou publicação.

`Experimentos publicados` lê os arquivos estáticos de `data/publicados.json` incluídos no build. A página do GitHub Pages não grava no Git: a publicação ocorre depois que um arquivo validado é adicionado ao projeto e enviado por commit/push. Consulte `../README.md` para o comando de preparação.

O firmware atual envia parâmetros e métricas de identificação/LR/simulação, mas ainda não transmite séries completas dessas simulações nem todos os pontos do lugar das raízes. A interface exibe a curva de RPM obtida da telemetria e somente resumos efetivamente recebidos para os demais resultados.

Os coeficientes C(z) apresentados são os da transferência linear nominal. A malha em execução usa PID posicional com derivada na medição e anti-windup; essa diferença deve ser explicada na análise acadêmica.

A página inicial (`/`) mostra uma tabela com busca, fonte, ordem e paginação; esses filtros ficam na URL. `Visualizar` abre uma URL própria para o ID da sessão. Os detalhes usam caminhos (`/experimentos/...`) e parâmetros de consulta em português. O build inclui `404.html` para abrir URLs diretas no GitHub Pages.
