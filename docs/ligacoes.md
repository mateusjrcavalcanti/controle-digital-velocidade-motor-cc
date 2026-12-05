# Ligações entre STM32 e PICDEM

Esta montagem usa a WeAct Studio STM32H723VGT6 para comandar o motor da PICDEM Mechatronics DM163029. Os sinais de saída da STM32 passam por dois conversores de nível lógico na protoboard; o sinal do sensor óptico passa por um divisor de tensão. A pinagem segue a configuração do [firmware](../firmware/core/inc/board_config.h).

## Mapa de conexões

| WeAct STM32H723VGT6 | Função | Interface na protoboard | PICDEM DM163029 |
|---|---|---|---|
| `PA2` (`A2`, `TIM15_CH1`, AF4) | PWM de 1 kHz | Conversor Q1–Q2, 3,3 V para 5 V | `J1 N2` |
| `PA1` (`A1`, GPIO) | Controle da ponte | Conversor Q3–Q4, 3,3 V para 5 V | `J1 P1` |
| `PA0` (`A0`, `TIM2_CH1`, AF1) | Captura dos pulsos de velocidade | Divisor R1–R2 | `J7 Optical` |
| `GND` | Referência comum | Barramento negativo | `GND` |
| — | Alimentação dos conversores | Barramento positivo de 5 V | `VDD` de 5 V |

```text
STM32                  PROTOBOARD                     PICDEM
PA2  ────────────────► Q1 e Q2 ─────────────────────► J1 N2
PA1  ────────────────► Q3 e Q4 ─────────────────────► J1 P1
PA0  ◄──────────────── divisor R1/R2 ◄────────────── J7 Optical
GND  ───────────────── barramento GND ────────────── GND
                       barramento +5 V ◄──────────── VDD +5 V
USB-C: alimentação e comunicação da STM32            fonte própria
```

## Conversores de nível lógico

Cada canal tem **dois estágios inversores** com BC547 em cascata. O conjunto conserva a polaridade lógica: `LOW` na entrada produz `LOW` na saída; `HIGH` de 3,3 V produz `HIGH` próximo de 5 V.

| Origem | Componente | Destino |
|---|---|---|
| `PA2` | 4,7 kΩ | Base Q1 |
| Base Q1 | 10 kΩ | GND |
| +5 V | 1 kΩ | Coletor Q1 |
| Coletor Q1 | 4,7 kΩ | Base Q2 |
| +5 V | 1 kΩ | Coletor Q2 |
| Coletor Q2 | Fio | `J1 N2` |
| `PA1` | 4,7 kΩ | Base Q3 |
| Base Q3 | 10 kΩ | GND |
| +5 V | 1 kΩ | Coletor Q3 |
| Coletor Q3 | 4,7 kΩ | Base Q4 |
| +5 V | 1 kΩ | Coletor Q4 |
| Coletor Q4 | Fio | `J1 P1` |
| Emissores Q1–Q4 | Fio | GND |

O resistor entre os transistores liga o **coletor do primeiro à base do segundo**. Antes de inserir os BC547, confirme a posição de coletor, base e emissor no datasheet do fabricante dos componentes usados.

## Entrada do sensor óptico

O sinal de `J7 Optical` foi medido entre **4,9 e 5,0 V**. Para adequá-lo à entrada `PA0`, usar R1 de 4,7 kΩ em série com o sinal e R2 de 7,5 kΩ entre `PA0` e GND:

```text
J7 Optical ── R1 4,7 kΩ ──┬── PA0
                          │
                       R2 7,5 kΩ
                          │
                         GND
```

Sem carga significativa, a faixa de `J7` corresponde a aproximadamente **3,01 a 3,07 V** em `PA0`, pela relação $V_{PA0}=V_{J7}\times 7{,}5/(4{,}7+7{,}5)$.

## Alimentação e gravação

A PICDEM usa sua própria fonte, conforme a seleção de alimentação da placa. O barramento de 5 V dos conversores vem de `VDD` da PICDEM, e os terras das placas são comuns. Com `JP8` na posição `+5 V`, use a entrada de alimentação correspondente da PICDEM. **Não aplique 9–12 V ao barramento de 5 V.**

A STM32 é alimentada pela USB-C, usada também para gravação em DFU e comunicação USB CDC. O ST-LINK/V2 via SWD é uma opção de depuração; consulte [firmware/README.md](../firmware/README.md). As saídas positivas das fontes das duas placas não são interligadas.

O botão **Parar** e o comando `ESTOP` atuam pelo firmware e não substituem o corte físico da alimentação do motor.
