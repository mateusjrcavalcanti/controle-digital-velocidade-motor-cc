#ifndef FIRMWARE_RTOS_TASKS_H
#define FIRMWARE_RTOS_TASKS_H

#include "supervisor.h"

#include <stdint.h>

/*
 * Relative FreeRTOS priorities (higher value = higher priority).
 * Numeric values must be verified against configMAX_PRIORITIES and
 * configMAX_SYSCALL_INTERRUPT_PRIORITY once CubeMX FreeRTOS is generated.
 */
#define RTOS_PRIO_CONTROL_TASK 5U
#define RTOS_PRIO_SAFETY_TASK 5U
#define RTOS_PRIO_USB_TASK 3U
#define RTOS_PRIO_TELEMETRY_TASK 2U
#define RTOS_PRIO_DISPLAY_TASK 1U
#define RTOS_PRIO_MATH_TASK 1U

#define RTOS_CONTROL_PERIOD_MS 20U   /* 50 Hz */
#define RTOS_SAFETY_PERIOD_MS 10U    /* 100 Hz */
#define RTOS_TELEMETRY_PERIOD_MS 50U /* 20 Hz */
#define RTOS_DISPLAY_PERIOD_MS 200U  /* 5 Hz */

void rtos_tasks_init(ControllerApp *app);
void rtos_on_tim2_capture_isr(ControllerApp *app, uint32_t timer_ticks_u32);
void rtos_on_tim6_tick_isr(void);
void rtos_on_usb_rx_isr(const char *line, uint16_t len);

#endif /* FIRMWARE_RTOS_TASKS_H */
