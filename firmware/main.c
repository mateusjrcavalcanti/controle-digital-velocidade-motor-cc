/*
 * Orquestração sem RTOS: atende primeiro o prazo do controle, depois limita o trabalho de USB, captura, telemetria e cálculos por passagem.
 */
#include "board_config.h"
#include "bsp_stm32h723.h"
#include "protocol.h"
#include "supervisor.h"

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

    uint32_t last_telem_ms = bsp_stm32h723_millis();
    uint32_t last_led_ms = last_telem_ms;

    while (1) {
        /* A ISR já cortou a saída; a falha fica travada se havia atuação. */
        if (bsp_stm32h723_take_ctrl_overrun()) {
            bsp_stm32h723_emergency_safe();
            if (safety_is_motor_allowed(&g_app.safety)) {
                safety_trigger_fault(&g_app.safety, FAULT_CONTROL_OVERRUN);
            }
        }
        /* Atende primeiro o prazo da malha, antes de comandos e cálculos. */
        if (bsp_stm32h723_consume_ctrl_tick()) {
            app_control_tick(&g_app, 1.0f / (float)BOARD_CTRL_FREQ_HZ);
            app_safety_tick(&g_app);
        }
        /* Limita a quantidade de quadros para preservar a próxima amostra. */
        size_t rx_len = 0U;
        for (unsigned int budget = 0U;
             budget < 4U && bsp_stm32h723_poll_rx_line(g_rx_line, sizeof(g_rx_line), &rx_len);
             budget++) {
            app_process_rx_line(&g_app, g_rx_line, rx_len);
        }

        /* Consome as capturas da ISR sem esvaziar indefinidamente o anel. */
        uint32_t ic_ticks = 0U;
        for (unsigned int budget = 0U;
             budget < 32U && bsp_stm32h723_pop_ic_edge(&ic_ticks);
             budget++) {
            app_on_ic_edge(&g_app, ic_ticks);
        }

        /* Telemetria periódica de 20 Hz. */
        uint32_t now_ms = bsp_stm32h723_millis();
        if ((now_ms - last_telem_ms) >= BOARD_TELEM_PERIOD_MS) {
            last_telem_ms = now_ms;
            app_telemetry_tick(&g_app);
        }

        /* Jobs só calculam com motor desabilitado; o USB envia um bloco por vez. */
        (void)app_math_step(&g_app);
        app_result_tx_tick(&g_app);

        /* O ritmo do LED diferencia operação, repouso e falha. */
        uint32_t led_period_ms = (g_app.safety.state == SAFETY_FAULT) ? 100U
                                 : safety_is_motor_allowed(&g_app.safety) ? 200U
                                                                          : 500U;
        if ((now_ms - last_led_ms) >= led_period_ms) {
            last_led_ms = now_ms;
            bsp_stm32h723_led_toggle();
        }
    }
}
