/*
 * Implementação USB CDC ACM com buffers estáticos.
 * A escrita devolve falha quando não há espaço, para que telemetria e resultados não bloqueiem a malha.
 */
#include "usb_cdc.h"

#ifdef TARGET_STM32H723

#include "stm32h723_regs.h"

#define USB_RX_RING_SIZE 2048U
#define USB_TX_RING_SIZE 2048U

/* Registradores Synopsys DWC2 OTG_HS em modo FS interno (0x40040000) */
#define USB_REG(off)   (*((__IO uint32_t *)(USB1_OTG_HS_BASE + (off))))
#define USB_FIFO(ep)   (*((__IO uint32_t *)(USB1_OTG_HS_BASE + 0x1000UL + ((uint32_t)(ep) * 0x1000UL))))

#define USB_GOTGCTL    USB_REG(0x000UL)
#define USB_GOTGINT    USB_REG(0x004UL)
#define USB_GAHBCFG    USB_REG(0x008UL)
#define USB_GUSBCFG    USB_REG(0x00CUL)
#define USB_GRSTCTL    USB_REG(0x010UL)
#define USB_GINTSTS    USB_REG(0x014UL)
#define USB_GINTMSK    USB_REG(0x018UL)
#define USB_GRXSTSP    USB_REG(0x020UL)
#define USB_GRXFSIZ    USB_REG(0x024UL)
#define USB_DIEPTXF0   USB_REG(0x028UL)
#define USB_GCCFG      USB_REG(0x038UL)
#define USB_DIEPTXF(n) USB_REG(0x100UL + (4UL * (uint32_t)(n)))

#define USB_DCFG       USB_REG(0x800UL)
#define USB_DCTL       USB_REG(0x804UL)
#define USB_DSTS       USB_REG(0x808UL)
#define USB_DIEPMSK    USB_REG(0x810UL)
#define USB_DOEPMSK    USB_REG(0x814UL)
#define USB_DAINT      USB_REG(0x818UL)
#define USB_DAINTMSK   USB_REG(0x81CUL)
#define USB_PCGCCTL    USB_REG(0xE00UL)

#define USB_DIEPCTL(i)  USB_REG(0x900UL + (0x20UL * (uint32_t)(i)))
#define USB_DIEPINT(i)  USB_REG(0x908UL + (0x20UL * (uint32_t)(i)))
#define USB_DIEPTSIZ(i) USB_REG(0x910UL + (0x20UL * (uint32_t)(i)))

#define USB_DOEPCTL(i)  USB_REG(0xB00UL + (0x20UL * (uint32_t)(i)))
#define USB_DOEPINT(i)  USB_REG(0xB08UL + (0x20UL * (uint32_t)(i)))
#define USB_DOEPTSIZ(i) USB_REG(0xB10UL + (0x20UL * (uint32_t)(i)))

/* Bits principais */
#define GINT_RXFLVL   (1UL << 4)
#define GINT_USBRST   (1UL << 12)
#define GINT_ENUMDNE  (1UL << 13)
#define GINT_IEPINT   (1UL << 18)
#define GINT_OEPINT   (1UL << 19)

#define EPCTL_EPENA   (1UL << 31)
#define EPCTL_EPDIS   (1UL << 30)
#define EPCTL_SD0PID  (1UL << 28)
#define EPCTL_SNAK    (1UL << 27)
#define EPCTL_CNAK    (1UL << 26)
#define EPCTL_STALL   (1UL << 21)
#define EPCTL_USBAEP  (1UL << 15)

#define EPINT_XFRC    (1UL << 0)
#define EPINT_STUP    (1UL << 3)

typedef struct {
    uint8_t bmRequestType;
    uint8_t bRequest;
    uint16_t wValue;
    uint16_t wIndex;
    uint16_t wLength;
} UsbSetup;

static volatile uint8_t g_usb_rx_ring[USB_RX_RING_SIZE];
static volatile uint16_t g_usb_rx_head = 0U;
static volatile uint16_t g_usb_rx_tail = 0U;

static volatile uint8_t g_usb_tx_ring[USB_TX_RING_SIZE];
static volatile uint16_t g_usb_tx_head = 0U;
static volatile uint16_t g_usb_tx_tail = 0U;

static volatile bool g_usb_configured = false;
static volatile bool g_usb_dtr = false;
static volatile bool g_ep1_tx_busy = false;
static volatile bool g_ep1_need_zlp = false;

static uint8_t g_ep0_rx_buf[64];
static UsbSetup g_setup;
static uint8_t g_line_coding[7] = {0x00U, 0xC2U, 0x01U, 0x00U, 0x00U, 0x00U, 0x08U}; /* 115200 8N1 */
static const uint8_t *g_ep0_tx_ptr = (const uint8_t *)0;
static uint16_t g_ep0_tx_rem = 0U;
static bool g_ep0_expect_line_coding = false;
static uint8_t g_usb_cfg_val = 0U;

static const uint8_t g_dev_desc[18] = {
    18U, 0x01U, 0x00U, 0x02U,
    0x02U, 0x02U, 0x00U, 64U,
    0x83U, 0x04U, 0x40U, 0x57U, /* VID 0x0483, PID 0x5740 */
    0x00U, 0x02U,
    1U, 2U, 3U, 1U
};

static const uint8_t g_cfg_desc[67] = {
    /* Configuration Descriptor */
    9U, 0x02U, 67U, 0U, 2U, 1U, 0U, 0x80U, 50U,
    /* Interface 0: CDC Control */
    9U, 0x04U, 0U, 0U, 1U, 0x02U, 0x02U, 0x01U, 0U,
    /* Header Functional */
    5U, 0x24U, 0x00U, 0x10U, 0x01U,
    /* Call Management */
    5U, 0x24U, 0x01U, 0x00U, 0x01U,
    /* ACM Functional */
    4U, 0x24U, 0x02U, 0x02U,
    /* Union Functional */
    5U, 0x24U, 0x06U, 0x00U, 0x01U,
    /* Endpoint 2 IN (Interrupt, 8 bytes) */
    7U, 0x05U, 0x82U, 0x03U, 8U, 0U, 16U,
    /* Interface 1: CDC Data */
    9U, 0x04U, 1U, 0U, 2U, 0x0AU, 0x00U, 0x00U, 0U,
    /* Endpoint 1 OUT (Bulk, 64 bytes) */
    7U, 0x05U, 0x01U, 0x02U, 64U, 0U, 0U,
    /* Endpoint 1 IN (Bulk, 64 bytes) */
    7U, 0x05U, 0x81U, 0x02U, 64U, 0U, 0U
};

static const uint8_t g_str0_desc[4] = {4U, 0x03U, 0x09U, 0x04U};

static const uint8_t g_str1_desc[26] = {
    26U, 0x03U,
    'W', 0, 'e', 0, 'A', 0, 'c', 0, 't', 0, ' ', 0,
    'S', 0, 't', 0, 'u', 0, 'd', 0, 'i', 0, 'o', 0
};

static const uint8_t g_str2_desc[38] = {
    38U, 0x03U,
    'S', 0, 'T', 0, 'M', 0, '3', 0, '2', 0, 'H', 0, '7', 0, '2', 0, '3', 0,
    ' ', 0, 'C', 0, 'D', 0, 'C', 0, ' ', 0, 'P', 0, 'I', 0, 'D', 0, ' ', 0
};

static const uint8_t g_str3_desc[24] = {
    24U, 0x03U,
    'H', 0, '7', 0, '2', 0, '3', 0, '-', 0,
    'P', 0, 'I', 0, 'D', 0, '-', 0, '0', 0, '1', 0
};

static void fifo_write(uint8_t ep, const uint8_t *buf, uint16_t len) {
    uint32_t words = ((uint32_t)len + 3U) / 4U;
    for (uint32_t w = 0U; w < words; w++) {
        uint32_t val = 0U;
        uint32_t base = w * 4U;
        for (uint32_t b = 0U; b < 4U; b++) {
            if ((base + b) < len) {
                val |= ((uint32_t)buf[base + b]) << (b * 8U);
            }
        }
        USB_FIFO(ep) = val;
    }
}

static void fifo_read(uint8_t *buf, uint16_t len) {
    uint32_t words = ((uint32_t)len + 3U) / 4U;
    for (uint32_t w = 0U; w < words; w++) {
        uint32_t val = USB_FIFO(0U);
        uint32_t base = w * 4U;
        for (uint32_t b = 0U; b < 4U; b++) {
            if ((base + b) < len && buf != (uint8_t *)0) {
                buf[base + b] = (uint8_t)((val >> (b * 8U)) & 0xFFU);
            }
        }
    }
}

static void ep0_prepare_out(void) {
    USB_DOEPTSIZ(0U) = (1UL << 29) | (1UL << 19) | 64U;
    USB_DOEPCTL(0U) |= EPCTL_EPENA | EPCTL_CNAK;
}

static void ep0_send_chunk(void) {
    uint16_t pkt = g_ep0_tx_rem > 64U ? 64U : g_ep0_tx_rem;
    USB_DIEPTSIZ(0U) = (1UL << 19) | (uint32_t)pkt;
    USB_DIEPCTL(0U) |= EPCTL_EPENA | EPCTL_CNAK;
    if (pkt > 0U && g_ep0_tx_ptr != (const uint8_t *)0) {
        fifo_write(0U, g_ep0_tx_ptr, pkt);
        g_ep0_tx_ptr += pkt;
        g_ep0_tx_rem = (uint16_t)(g_ep0_tx_rem - pkt);
    } else {
        g_ep0_tx_rem = 0U;
    }
}

static void ep0_start_in(const uint8_t *data, uint16_t len, uint16_t wlen) {
    if (len > wlen) {
        len = wlen;
    }
    g_ep0_tx_ptr = data;
    g_ep0_tx_rem = len;
    ep0_send_chunk();
}

static void ep0_send_zlp(void) {
    g_ep0_tx_ptr = (const uint8_t *)0;
    g_ep0_tx_rem = 0U;
    ep0_send_chunk();
}

static void ep0_stall(void) {
    USB_DIEPCTL(0U) |= EPCTL_STALL;
    USB_DOEPCTL(0U) |= EPCTL_STALL;
    ep0_prepare_out();
}

static void ep1_arm_out(void) {
    USB_DOEPTSIZ(1U) = (1UL << 19) | 64U;
    USB_DOEPCTL(1U) |= EPCTL_EPENA | EPCTL_CNAK;
}

static void ep1_kick_tx(void) {
    if (!g_usb_configured || g_ep1_tx_busy) {
        return;
    }
    if (g_usb_tx_head == g_usb_tx_tail) {
        if (g_ep1_need_zlp) {
            g_ep1_need_zlp = false;
            g_ep1_tx_busy = true;
            USB_DIEPTSIZ(1U) = (1UL << 19) | 0U;
            USB_DIEPCTL(1U) |= EPCTL_EPENA | EPCTL_CNAK;
        }
        return;
    }

    uint8_t pkt_buf[64];
    uint16_t count = 0U;
    while (count < 64U && g_usb_tx_tail != g_usb_tx_head) {
        pkt_buf[count++] = g_usb_tx_ring[g_usb_tx_tail];
        g_usb_tx_tail = (uint16_t)((g_usb_tx_tail + 1U) % USB_TX_RING_SIZE);
    }

    g_ep1_tx_busy = true;
    g_ep1_need_zlp = (count == 64U);
    USB_DIEPTSIZ(1U) = (1UL << 19) | (uint32_t)count;
    USB_DIEPCTL(1U) |= EPCTL_EPENA | EPCTL_CNAK;
    fifo_write(1U, pkt_buf, count);
}

static void activate_cdc_endpoints(void) {
    /* EP1 IN: Bulk, 64 bytes, TxFIFO #1 */
    USB_DIEPCTL(1U) = EPCTL_USBAEP | EPCTL_SD0PID | (2UL << 18) | (1UL << 22) | EPCTL_SNAK | 64U;
    /* EP1 OUT: Bulk, 64 bytes */
    USB_DOEPCTL(1U) = EPCTL_USBAEP | EPCTL_SD0PID | (2UL << 18) | EPCTL_SNAK | 64U;
    /* EP2 IN: Interrupt, 8 bytes, TxFIFO #2 */
    USB_DIEPCTL(2U) = EPCTL_USBAEP | EPCTL_SD0PID | (3UL << 18) | (2UL << 22) | EPCTL_SNAK | 8U;

    USB_DAINTMSK |= (1UL << 1) | (1UL << 2) | (1UL << (16U + 1U));
    ep1_arm_out();
}

static void handle_setup(void) {
    uint8_t req_type = g_setup.bmRequestType;
    uint8_t req = g_setup.bRequest;

    if ((req_type & 0x60U) == 0x00U) {
        /* Standard requests */
        if (req == 0x05U) { /* SET_ADDRESS */
            uint32_t addr = (uint32_t)(g_setup.wValue & 0x7FU);
            USB_DCFG = (USB_DCFG & ~(0x7FUL << 4)) | (addr << 4);
            ep0_send_zlp();
            return;
        }
        if (req == 0x06U) { /* GET_DESCRIPTOR */
            uint8_t dtype = (uint8_t)(g_setup.wValue >> 8);
            uint8_t didx = (uint8_t)(g_setup.wValue & 0xFFU);
            if (dtype == 0x01U) {
                ep0_start_in(g_dev_desc, (uint16_t)sizeof(g_dev_desc), g_setup.wLength);
                return;
            }
            if (dtype == 0x02U) {
                ep0_start_in(g_cfg_desc, (uint16_t)sizeof(g_cfg_desc), g_setup.wLength);
                return;
            }
            if (dtype == 0x03U) {
                if (didx == 0U) {
                    ep0_start_in(g_str0_desc, (uint16_t)sizeof(g_str0_desc), g_setup.wLength);
                    return;
                }
                if (didx == 1U) {
                    ep0_start_in(g_str1_desc, (uint16_t)sizeof(g_str1_desc), g_setup.wLength);
                    return;
                }
                if (didx == 2U) {
                    ep0_start_in(g_str2_desc, (uint16_t)sizeof(g_str2_desc), g_setup.wLength);
                    return;
                }
                if (didx == 3U) {
                    ep0_start_in(g_str3_desc, (uint16_t)sizeof(g_str3_desc), g_setup.wLength);
                    return;
                }
            }
            ep0_stall();
            return;
        }
        if (req == 0x09U) { /* SET_CONFIGURATION */
            g_usb_cfg_val = (uint8_t)(g_setup.wValue & 0xFFU);
            g_usb_configured = (g_usb_cfg_val != 0U);
            if (g_usb_configured) {
                activate_cdc_endpoints();
            }
            ep0_send_zlp();
            return;
        }
        if (req == 0x08U) { /* GET_CONFIGURATION */
            ep0_start_in(&g_usb_cfg_val, 1U, g_setup.wLength);
            return;
        }
        if (req == 0x00U) { /* GET_STATUS */
            static const uint8_t zero_status[2] = {0U, 0U};
            ep0_start_in(zero_status, 2U, g_setup.wLength);
            return;
        }
        ep0_stall();
        return;
    }

    if ((req_type & 0x60U) == 0x20U) {
        /* CDC Class requests */
        if (req == 0x20U) { /* SET_LINE_CODING */
            g_ep0_expect_line_coding = true;
            ep0_prepare_out();
            return;
        }
        if (req == 0x21U) { /* GET_LINE_CODING */
            ep0_start_in(g_line_coding, 7U, g_setup.wLength);
            return;
        }
        if (req == 0x22U) { /* SET_CONTROL_LINE_STATE */
            g_usb_dtr = ((g_setup.wValue & 0x01U) != 0U);
            ep0_send_zlp();
            return;
        }
    }

    ep0_stall();
}

static void flush_fifos(void) {
    USB_GRSTCTL = (0x10UL << 6) | (1UL << 5) | (1UL << 4);
    while ((USB_GRSTCTL & ((1UL << 5) | (1UL << 4))) != 0U) {
    }
}

void usb_cdc_init(void) {
    /* Habilita regulador USB 3.3V e detector VDD33USB do STM32H7 */
    PWR->CR3 |= (1UL << 24) | (1UL << 25);
    for (volatile uint32_t w = 0U; w < 1000000UL; w++) {
        if ((PWR->CR3 & (1UL << 26)) != 0U) {
            break;
        }
    }

    /* Liga HSI48 e seleciona HSI48 como clock do USB */
    RCC->CR |= (1UL << 12);
    while ((RCC->CR & (1UL << 13)) == 0U) {
    }
    RCC->D2CCIP2R = (RCC->D2CCIP2R & ~(3UL << 20)) | (3UL << 20);

    /* Clock do USB1 OTG_HS (AHB1ENR bit 25) e pinos PA11/PA12 em AF10 */
    RCC->AHB1ENR |= (1UL << 25);
    (void)RCC->AHB1ENR;
    RCC->AHB4ENR |= (1UL << 0);
    (void)RCC->AHB4ENR;

    for (uint32_t pin = 11U; pin <= 12U; pin++) {
        GPIOA->MODER = (GPIOA->MODER & ~(3UL << (pin * 2U))) | (2UL << (pin * 2U));
        GPIOA->OTYPER &= ~(1UL << pin);
        GPIOA->OSPEEDR |= (3UL << (pin * 2U));
        GPIOA->PUPDR &= ~(3UL << (pin * 2U));
        uint32_t shift = (pin - 8U) * 4U;
        GPIOA->AFRH = (GPIOA->AFRH & ~(0xFUL << shift)) | (10UL << shift);
    }

    /* Seleciona PHY FS interno antes do reset do core DWC2 */
    USB_GAHBCFG = 0UL;
    USB_GUSBCFG |= (1UL << 6);
    while ((USB_GRSTCTL & (1UL << 31)) == 0U) {
    }
    USB_GRSTCTL |= 1UL;
    while ((USB_GRSTCTL & 1UL) != 0U) {
    }

    /* PHY FS interno + turnaround + Force Device Mode */
    USB_GUSBCFG = (1UL << 6) | (6UL << 10) | (1UL << 30);
    USB_PCGCCTL = 0UL;

    /* Ativa transceiver FS e força sessão B-valid sem pino VBUS */
    USB_GCCFG = (1UL << 16);
    USB_GOTGCTL |= (1UL << 6) | (1UL << 7);

    /* Modo Device Full-Speed */
    USB_DCFG = (USB_DCFG & ~3UL) | 3UL;
    USB_DCTL |= (1UL << 1); /* Soft disconnect breve */
    for (volatile uint32_t d = 0U; d < 200000U; d++) {
    }

    flush_fifos();
    USB_GRXFSIZ = 128U;
    USB_DIEPTXF0 = (64UL << 16) | 128U;
    USB_DIEPTXF(1U) = (64UL << 16) | 192U;
    USB_DIEPTXF(2U) = (32UL << 16) | 256U;

    USB_GINTSTS = 0xFFFFFFFFUL;
    USB_GINTMSK = GINT_RXFLVL | GINT_USBRST | GINT_ENUMDNE | GINT_IEPINT | GINT_OEPINT;
    USB_GAHBCFG = 1UL; /* GINTMSK */

    USB_DCTL &= ~(1UL << 1); /* Conecta pull-up D+ */
    nvic_enable_irq(OTG_HS_IRQn);
}

bool usb_cdc_is_ready(void) {
    return g_usb_configured;
}

bool usb_cdc_write(const char *data, size_t len) {
    if (!g_usb_configured || data == (const char *)0 || len == 0U || len >= USB_TX_RING_SIZE) {
        return false;
    }

    __asm volatile ("cpsid i");
    uint16_t used = (uint16_t)((g_usb_tx_head - g_usb_tx_tail) & (USB_TX_RING_SIZE - 1U));
    uint16_t free_space = (uint16_t)((USB_TX_RING_SIZE - 1U) - used);
    if (len > free_space) {
        ep1_kick_tx();
        __asm volatile ("cpsie i");
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        g_usb_tx_ring[g_usb_tx_head] = (uint8_t)data[i];
        g_usb_tx_head = (uint16_t)((g_usb_tx_head + 1U) & (USB_TX_RING_SIZE - 1U));
    }
    ep1_kick_tx();
    __asm volatile ("cpsie i");
    return true;
}

bool usb_cdc_read_byte(uint8_t *out_byte) {
    if (out_byte == (uint8_t *)0 || g_usb_rx_tail == g_usb_rx_head) {
        return false;
    }
    *out_byte = g_usb_rx_ring[g_usb_rx_tail];
    g_usb_rx_tail = (uint16_t)((g_usb_rx_tail + 1U) % USB_RX_RING_SIZE);
    return true;
}

void OTG_HS_IRQHandler(void) {
    uint32_t gint = USB_GINTSTS & USB_GINTMSK;

    if ((gint & GINT_USBRST) != 0U) {
        USB_GINTSTS = GINT_USBRST;
        g_usb_configured = false;
        g_usb_dtr = false;
        g_ep1_tx_busy = false;
        g_ep1_need_zlp = false;
        g_ep0_expect_line_coding = false;
        USB_DCFG &= ~(0x7FUL << 4);
        flush_fifos();
        USB_DIEPMSK = EPINT_XFRC;
        USB_DOEPMSK = EPINT_XFRC | EPINT_STUP;
        USB_DAINTMSK = (1UL << 0) | (1UL << 16);
        ep0_prepare_out();
    }

    if ((gint & GINT_ENUMDNE) != 0U) {
        USB_GINTSTS = GINT_ENUMDNE;
        USB_DIEPCTL(0U) = (USB_DIEPCTL(0U) & ~3UL); /* MPS 64 bytes */
        ep0_prepare_out();
    }

    while ((USB_GINTSTS & GINT_RXFLVL) != 0U) {
        uint32_t grx = USB_GRXSTSP;
        uint8_t ep = (uint8_t)(grx & 0x0FU);
        uint16_t bcnt = (uint16_t)((grx >> 4) & 0x7FFU);
        uint8_t pktsts = (uint8_t)((grx >> 17) & 0x0FU);

        if (pktsts == 6U && ep == 0U && bcnt == 8U) {
            uint8_t raw[8];
            fifo_read(raw, 8U);
            g_setup.bmRequestType = raw[0];
            g_setup.bRequest = raw[1];
            g_setup.wValue = (uint16_t)raw[2] | ((uint16_t)raw[3] << 8);
            g_setup.wIndex = (uint16_t)raw[4] | ((uint16_t)raw[5] << 8);
            g_setup.wLength = (uint16_t)raw[6] | ((uint16_t)raw[7] << 8);
        } else if (pktsts == 2U && ep == 0U) {
            fifo_read(g_ep0_rx_buf, bcnt > 64U ? 64U : bcnt);
            if (g_ep0_expect_line_coding && bcnt >= 7U) {
                for (uint32_t i = 0; i < 7U; i++) {
                    g_line_coding[i] = g_ep0_rx_buf[i];
                }
            }
        } else if (pktsts == 2U && ep == 1U) {
            uint8_t rx_pkt[64];
            uint16_t n = bcnt > 64U ? 64U : bcnt;
            fifo_read(rx_pkt, n);
            for (uint16_t i = 0; i < n; i++) {
                uint16_t next = (uint16_t)((g_usb_rx_head + 1U) % USB_RX_RING_SIZE);
                if (next != g_usb_rx_tail) {
                    g_usb_rx_ring[g_usb_rx_head] = rx_pkt[i];
                    g_usb_rx_head = next;
                }
            }
        } else if (bcnt > 0U) {
            fifo_read((uint8_t *)0, bcnt);
        }
    }

    if ((gint & GINT_OEPINT) != 0U) {
        uint32_t daint = USB_DAINT >> 16;
        if ((daint & (1UL << 0)) != 0U) {
            uint32_t doep = USB_DOEPINT(0U);
            USB_DOEPINT(0U) = doep;
            if ((doep & EPINT_STUP) != 0U) {
                handle_setup();
            } else if ((doep & EPINT_XFRC) != 0U) {
                if (g_ep0_expect_line_coding) {
                    g_ep0_expect_line_coding = false;
                    ep0_send_zlp();
                }
                ep0_prepare_out();
            }
        }
        if ((daint & (1UL << 1)) != 0U) {
            uint32_t doep1 = USB_DOEPINT(1U);
            USB_DOEPINT(1U) = doep1;
            if ((doep1 & EPINT_XFRC) != 0U) {
                ep1_arm_out();
            }
        }
    }

    if ((gint & GINT_IEPINT) != 0U) {
        uint32_t daint = USB_DAINT & 0xFFFFUL;
        if ((daint & (1UL << 0)) != 0U) {
            uint32_t diep0 = USB_DIEPINT(0U);
            USB_DIEPINT(0U) = diep0;
            if ((diep0 & EPINT_XFRC) != 0U) {
                if (g_ep0_tx_rem > 0U) {
                    ep0_send_chunk();
                } else {
                    ep0_prepare_out();
                }
            }
        }
        if ((daint & (1UL << 1)) != 0U) {
            uint32_t diep1 = USB_DIEPINT(1U);
            USB_DIEPINT(1U) = diep1;
            if ((diep1 & EPINT_XFRC) != 0U) {
                g_ep1_tx_busy = false;
                ep1_kick_tx();
            }
        }
    }
}

#else

void usb_cdc_init(void) {}
bool usb_cdc_is_ready(void) { return false; }
bool usb_cdc_write(const char *data, size_t len) {
    (void)data;
    (void)len;
    return false;
}
bool usb_cdc_read_byte(uint8_t *out_byte) {
    (void)out_byte;
    return false;
}

#endif /* TARGET_STM32H723 */
