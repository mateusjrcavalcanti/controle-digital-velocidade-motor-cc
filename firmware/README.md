# Firmware — Controle Digital de Velocidade de Motor CC

Firmware embarcado do projeto **Controle Digital de Velocidade de Motor CC**, desenvolvido para **Sistemas de Controle II** da **UNIVASF**. Implementado em **C11 puro** (zero alocação dinâmica), organiza hardware e controle para a placa **WeAct Studio STM32H723VGT6**, com gravação via **USB-C DFU (`0483:df11`, `dfu-util`)**. A equipe está no [README principal](../README.md).

## Organização de diretórios

- `STM32H723VGTx_FLASH.ld`: linker script do `STM32H723VGT6` (1 MB Flash em `0x08000000`, 128 KB DTCM para pilha em `0x20000000` e 320 KB AXI SRAM `RAM_D1` em `0x24000000`).
- `board_config.h`, `stm32h723_regs.h`: configuração da placa e registros do STM32H723.
- `startup_stm32h723vgtx.c`: tabela de vetores Cortex-M7, inicialização de `.data`/`.bss`, habilitação da FPU (`CPACR`) e tratamento seguro de faltas.
- `main.c`: boot seguro, laço de `50 Hz` (`TIM6`), captura `TIM2`, telemetria `20 Hz`, cálculo com motor desabilitado e LED `PE3`.
- `bsp/`: *Board Support Package* (hardware WeAct H723 + PICDEM DM163029):
  - `bsp_hal.h`: fronteira de abstração para testes no host e alvo real.
  - `bsp_stm32h723.c/.h`: driver RM0468 (`PA1` seguro no boot, `PA2`/`TIM15_CH1` PWM 1 kHz com `MOE=0` inicial, `PA0`/`TIM2_CH1` IC 1 MHz, `TIM6` 50 Hz, `SysTick` e `PE3`).
  - `encoder.c/.h`: estimativa de RPM com subtração modular `uint32_t`, rejeição de *glitches*, timeout e filtro IIR.
- `control/`: núcleo matemático de controle (100% independente de HAL):
  - `pid_controller.c/.h`, `tustin.c/.h`, `identification.c/.h`, `root_locus.c/.h`, `simulation.c/.h`.
- `safety/`: supervisão operacional e segurança:
  - `safety_fsm.c/.h`: máquina de estados (`BOOT → IDLE → MANUAL / IDENTIFICATION / DESIGN / PID`, `* → FAULT` travado).
  - `supervisor.c/.h`: estado da aplicação e malha periódica.
  - `commands.c`: validação e despacho dos comandos USB CDC.
  - `jobs.c`: identificação, projeto, simulação e transmissão paginada dos resultados.
- `comm/`: comunicação JSON Lines (`v: 1`, `protocol.c/.h`).
- O alvo usa laço principal com buffers estáticos e interrupções curtas; não usa FreeRTOS. Os módulos pequenos continuam separados quando têm responsabilidades distintas, como a abstração de hardware e a discretização.
- `tests/`: suíte unitária e de integração no host (`test_firmware.c`).

## Compilação e gravação

```bash
make test-native   # Compila e executa os testes no host (GCC estrito)
make test-cmake    # Executa os testes via CMake + Ninja + CTest
make firmware      # Compila e gera build/firmware.elf e build/firmware.bin
make flash         # Grava build/firmware.bin via USB-C DFU (0483:df11) com dfu-util
```

### Procedimento de gravação via USB-C DFU e execução serial

1. Conecte a placa **WeAct Studio STM32H723VGT6** diretamente a uma porta USB do computador pelo cabo USB-C.
2. Coloque o microcontrolador em modo DFU:
   - **Segure** o botão `BOOT0`;
   - **Aperte e solte** o botão `NR` (reset);
   - **Solte** o botão `BOOT0`.
   - *(Se o `dfu-util` reportar `LIBUSB_ERROR_OTHER`, desconecte o cabo USB-C, segure `BOOT0`, reconecte o USB-C direto no PC e solte `BOOT0`.)*
   - Opcionalmente confira com `lsusb` a presença de `0483:df11 STMicroelectronics STM Device in DFU Mode`.
3. Execute `make flash` na pasta `controle-motor-stm32/`:
   - O `Makefile` verifica `0483:df11` via `lsusb` e grava `build/firmware.bin` em `0x08000000:leave` com `dfu-util` (usando `sudo` / `sudo -A` quando necessário).
   - Ao final do `:leave`, o STM32H723 reinicia imediatamente fora do modo DFU (o `dfu-util` retorna código `74` em `get_status`, tratado automaticamente pelo `Makefile` confirmando a saída de `0483:df11` no `lsusb`).
4. **Enumeração USB CDC (`/dev/ttyACM*`) e permissão no Linux:**
   - Após reiniciar, o firmware enumera no mesmo cabo USB-C como **USB CDC ACM (`0483:5740`)** em `/dev/ttyACM0` (ou `/dev/ttyACM1` caso a porta anterior ainda esteja aberta no navegador).
   - Caso o navegador exiba `Failed to execute 'open' on 'SerialPort'`, libere acesso ao grupo `dialout`:
     - Permanente: `sudo usermod -aG dialout $USER` (e refazer login);
     - Imediato: `sudo chmod 666 /dev/ttyACM0` (ou `/dev/ttyACM1`).
5. **Indicação visual no LED azul (`PE3`):**
   - `1 Hz` (`0,5 s` aceso / `0,5 s` apagado): modo seguro `IDLE` (saídas `PA1` em LOW e `TIM15` `MOE=0`).
   - `2,5 Hz`: malha armada/em execução.
   - `5 Hz`: estado `SAFETY_FAULT`.
   - `2` pulsos + pausa (`HardFault_Handler`) ou `3` pulsos + pausa (`Default_Handler`).

> **Comunicação e segurança:** O protocolo JSON Lines (`v: 1`) opera via **USB-C CDC** (`usb_cdc.c`, `PA11`/`PA12`). A partida exige `HEARTBEAT` recente. Nunca conecte ou energize o motor antes de validar os conversores `BC547`, a ponte da PICDEM DM163029 e o corte físico de alimentação.

Após `FIT_MODEL`, faça uma segunda coleta em `IDENTIFICATION` e invoque `VALIDATE_MODEL` com o `model_id` retornado. O ajuste e a validação usam o duty realmente aplicado, inclusive a rampa de segurança. O firmware exige pelo menos `5τ` de dados após o degrau e aceita o modelo quando RMSE e viés absoluto são, cada um, no máximo o maior entre 25 RPM e 10% da variação prevista. `DESIGN_LR` exige esse modelo validado. Resultados de lugar das raízes e séries de simulação contínua/discreta são emitidos em blocos `JOB_RESULT`; o site recupera blocos ausentes via `GET_RESULT`.
