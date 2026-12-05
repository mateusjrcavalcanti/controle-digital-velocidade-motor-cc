#include "tasks.h"

#ifdef USE_FREERTOS
#include "FreeRTOS.h"
#include "task.h"
#endif

static ControllerApp *g_rtos_app = NULL;

void rtos_tasks_init(ControllerApp *app) {
    g_rtos_app = app;
}

void rtos_on_tim2_capture_isr(ControllerApp *app, uint32_t timer_ticks_u32) {
    /* Short deterministic ISR: no printf, USB, or dynamic allocation */
    ControllerApp *target = (app != NULL) ? app : g_rtos_app;
    if (target != NULL) {
        app_on_ic_edge(target, timer_ticks_u32);
    }
}

void rtos_on_tim6_tick_isr(void) {
#ifdef USE_FREERTOS
    /* Direct task notification to ControlTask using FromISR API within syscall limit */
    BaseType_t higher_woken = pdFALSE;
    extern TaskHandle_t xControlTaskHandle;
    if (xControlTaskHandle != NULL) {
        vTaskNotifyGiveFromISR(xControlTaskHandle, &higher_woken);
        portYIELD_FROM_ISR(higher_woken);
    }
#else
    if (g_rtos_app != NULL) {
        app_control_tick(g_rtos_app, (float)RTOS_CONTROL_PERIOD_MS * 0.001f);
    }
#endif
}

void rtos_on_usb_rx_isr(const char *line, uint16_t len) {
    /*
     * In full FreeRTOS target build, ISR copies frame into static ring buffer
     * and wakes UsbTask; standalone host/bare binding forwards directly.
     */
#ifndef USE_FREERTOS
    if (g_rtos_app != NULL && line != NULL) {
        app_process_rx_line(g_rtos_app, line, (size_t)len);
    }
#else
    (void)line;
    (void)len;
#endif
}
