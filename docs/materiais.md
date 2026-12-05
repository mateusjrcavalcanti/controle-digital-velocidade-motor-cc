# Materiais do experimento

## Placas e alimentação

| Item | Quantidade | Utilização |
|---|---:|---|
| WeAct Studio STM32H723VGT6 | 1 | Aquisição da velocidade e execução do controlador digital. |
| PICDEM Mechatronics DM163029 | 1 | Motor CC, ponte de acionamento e sensor óptico. |
| Fonte compatível com a PICDEM | 1 | Alimentação da placa e do motor, conforme a posição de `JP8` e a documentação da placa. |
| Cabo USB-C de dados | 1 | Alimentação, gravação DFU e comunicação USB CDC da STM32. |
| Computador com navegador compatível com Web Serial | 1 | Interface dos ensaios, telemetria e armazenamento local. |

## Interface elétrica

| Componente | Quantidade | Utilização |
|---|---:|---|
| Transistor BC547 | 4 | Dois por conversor de nível lógico (`PA2`→`N2` e `PA1`→`P1`). |
| Resistor 1 kΩ | 4 | Pull-up dos coletores dos BC547. |
| Resistor 4,7 kΩ | 5 | Quatro resistores de base/acoplamento e R1 do divisor do sensor. |
| Resistor 10 kΩ | 2 | Pull-down das bases Q1 e Q3. |
| Resistor 7,5 kΩ | 1 | R2 do divisor do sensor óptico. |
| Protoboard | 1 | Montagem dos conversores e do divisor. |
| Jumpers e conectores | Conforme necessário | Interligação entre placas e protoboard. |
| Meio físico de corte da alimentação do motor | 1 | Interrupção independente do software. |

**Total: 4 transistores e 12 resistores.** A [documentação das ligações](ligacoes.md) mostra cada conexão e a tensão de `J7` usada no cálculo do divisor.

## Instrumentos e opção de depuração

| Item | Utilização |
|---|---|
| Multímetro | Conferir alimentação, continuidade, terra comum e níveis do sensor. |
| Osciloscópio, se disponível | Verificar PWM, comutação dos conversores e pulsos do sensor. |
| ST-LINK/V2 e cabos SWD, opcionais | Depuração da STM32; a gravação usual do projeto usa USB-C em modo DFU. |

Antes do ensaio, confira a revisão das placas, a pinagem dos BC547 e os valores reais dos resistores. Meça os pulsos por revolução (PPR) do sensor óptico para converter a captura em RPM.
