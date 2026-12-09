# Metodologia de controle

## 1. Identificação da planta

A STM32 registra a resposta do motor a um degrau de duty em malha aberta. O modelo contínuo adotado para o ensaio é de primeira ordem com atraso:

$$G(s)=\frac{K}{\tau s+1}e^{-\theta s}$$

`K` relaciona variação de RPM e variação de duty; `τ` e `θ` são expressos em segundos. O PPR do sensor deve ser medido antes da identificação. Os dados do degrau e as métricas de ajuste precisam acompanhar os parâmetros usados no projeto.

## 2. Projeto contínuo

O controlador é escolhido no domínio contínuo pelo método do lugar das raízes. A análise relaciona polos e zeros de malha aberta, equação característica, polos desejados, condição de ângulo e condição de módulo. O firmware calcula candidatos de controlador a partir do modelo identificado e das metas informadas.

## 3. Discretização

Para o período de amostragem $T_s$, a transformação de Tustin substitui:

$$s=\frac{2}{T_s}\frac{1-z^{-1}}{1+z^{-1}}$$

O firmware calcula os coeficientes normalizados de $C(z)$. A configuração atual do TIM6 fixa $T_s=20\,\mathrm{ms}$; usar outro período exige alterar o temporizador e verificar o período real. A malha executa um PID posicional com derivada na medição, saturação e anti-windup. A equivalência com a transferência linear nominal $C(z)$ vale para referência constante, sem saturação e com histórico inicial consistente; o teste nativo verifica essa condição. Degraus de referência, saturação e anti-windup introduzem diferenças que devem constar no relatório.

## 4. Validação

O experimento compara referência e RPM medida, registra a telemetria e distingue resultados `MEDIDO` e `SIMULADO`. O histórico preserva as amostras e os parâmetros de cada sessão para permitir repetição e comparação. Dados de bancada devem ser apresentados como medidos somente após a execução física.
