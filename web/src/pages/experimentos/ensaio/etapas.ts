export type StageId = '01' | '02' | '03' | '04'

export interface StageDefinition {
  id: StageId
  shortTitle: string
  title: string
  subtitle: string
  objective: string
}

export const ETAPAS_LABORATORIO: readonly StageDefinition[] = [
  {
    id: '01',
    shortTitle: 'Identificação',
    title: '01 · Identificação Experimental',
    subtitle: 'Degraus em malha aberta e modelo FOPDT',
    objective:
      'Coletar ensaios em degrau no modo Identificação e solicitar ao STM32 o ajuste restrito de G(s) = K / (τs + 1) · e^(-θs) com métricas RMSE, MAE e viés.',
  },
  {
    id: '02',
    shortTitle: 'Lugar das Raízes',
    title: '02 · Projeto por Lugar das Raízes',
    subtitle: 'Projeto do controlador no tempo contínuo',
    objective:
      'Definir sobressinal e tempo de acomodação para o STM32 calcular ramos do Lugar das Raízes, equação característica e ganhos realizáveis (Kc, Kp, Ki, Kd, Tf) com o motor desabilitado.',
  },
  {
    id: '03',
    shortTitle: 'Discretização',
    title: '03 · Discretização por Tustin e Simulação',
    subtitle: 'Transformação de Tustin do controlador contínuo',
    objective:
      'Calcular no MCU os coeficientes por Tustin para Ts, rodar a simulação discreta rotulada como SIMULADO e aplicar o projeto validado em estado Ocioso.',
  },
  {
    id: '04',
    shortTitle: 'Validação',
    title: '04 · Validação e Perturbações',
    subtitle: 'Implementação digital e resposta da planta',
    objective:
      'Executar degraus de referência em RPM, aplicar perturbação aditiva limitada no duty (rotulada como acionamento) e exportar os registros locais.',
  },
] as const
