#ifndef FIRMWARE_BSP_USB_CDC_H
#define FIRMWARE_BSP_USB_CDC_H

/* USB CDC sem bloqueio: a escrita pode falhar quando o buffer estiver cheio;
 * a leitura retorna false quando não houver byte disponível. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void usb_cdc_init(void);
bool usb_cdc_is_ready(void);
bool usb_cdc_write(const char *data, size_t len);
bool usb_cdc_read_byte(uint8_t *out_byte);

#endif /* FIRMWARE_BSP_USB_CDC_H */
