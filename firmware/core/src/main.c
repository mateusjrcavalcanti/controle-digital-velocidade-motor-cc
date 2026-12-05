#include "board_config.h"
#include "bsp_stm32h723.h"
#include "main.h"
#include "protocol.h"
#include "supervisor.h"
#include "tasks.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static ControllerApp g_app;
static char g_rx_line[PROTOCOL_MAX_FRAME_BYTES + 1U];

int main(void) {
    bsp_stm32h723_init_hw();

    BoardHal hal = {0};
    bsp_stm32h723_bind_hal(&hal);

    app_init(&g_app, &hal);
    rtos_tasks_init(&g_app);

    uint32_t last_telem_ms = bsp_stm32h723_millis();
    uint32_t last_led_ms = last_telem_ms;

    while (1) {
        /* 1. Processa comandos seriais recebidos (STOP/ESTOP prioritários) */
        size_t rx_len = 0U;
        while (bsp_stm32h723_poll_rx_line(g_rx_line, sizeof(g_rx_line), &rx_len)) {
            app_process_rx_line(&g_app, g_rx_line, rx_len);
        }

        /* 2. Captura de bordas do encoder (TIM2 Input Capture) */
        uint32_t ic_ticks = 0U;
        while (bsp_stm32h723_pop_ic_edge(&ic_ticks)) {
            rtos_on_tim2_capture_isr(&g_app, ic_ticks);
        }

        /* 3. Tick determinístico da malha de controle e segurança (TIM6 @ 50 Hz) */
        if (bsp_stm32h723_consume_ctrl_tick()) {
            app_control_tick(&g_app, 1.0f / (float)BOARD_CTRL_FREQ_HZ);
            app_safety_tick(&g_app);
        }

        /* 4. Telemetria periódica (20 Hz) */
        uint32_t now_ms = bsp_stm32h723_millis();
        if ((now_ms - last_telem_ms) >= BOARD_TELEM_PERIOD_MS) {
            last_telem_ms = now_ms;
            app_telemetry_tick(&g_app);
        }

        /* 5. Processamento matemático sob demanda (somente com motor desabilitado) */
        (void)app_math_step(&g_app);

        /* 6. Indicação visual de estado no LED PE3 da WeAct Studio */
        uint32_t led_period_ms = (g_app.safety.state == SAFETY_FAULT) ? 100U
                                 : safety_is_motor_allowed(&g_app.safety) ? 200U
                                                                          : 500U;
        if ((now_ms - last_led_ms) >= led_period_ms) {
            last_led_ms = now_ms;
            bsp_stm32h723_led_toggle();
        }
    }
}
