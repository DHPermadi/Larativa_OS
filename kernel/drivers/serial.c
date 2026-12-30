#include "larativa_kernel.h"
#include "../arch/x86_64/cpu.h"

#define COM1 0x3F8u
#define COM1_DATA (COM1 + 0u)
#define COM1_IER  (COM1 + 1u)
#define COM1_FCR  (COM1 + 2u)
#define COM1_LCR  (COM1 + 3u)
#define COM1_MCR  (COM1 + 4u)
#define COM1_LSR  (COM1 + 5u)

static bool g_serial_available;

void larativa_serial_init(void) {
    g_serial_available = false;

    /* 16550 UART, 115200 baud, 8 data bits, no parity, one stop bit. */
    larativa_out8(COM1_IER, 0x00);
    larativa_out8(COM1_LCR, 0x80);
    larativa_out8(COM1_DATA, 0x01);
    larativa_out8(COM1_IER, 0x00);
    larativa_out8(COM1_LCR, 0x03);
    larativa_out8(COM1_FCR, 0xC7);
    larativa_out8(COM1_MCR, 0x0B);

    if (larativa_in8(COM1_LSR) != 0xFFu) {
        g_serial_available = true;
    }
}

static void serial_putc(char ch) {
    if (!g_serial_available) return;
    for (uint32_t timeout = 0; timeout < 100000u; ++timeout) {
        uint8_t status = larativa_in8(COM1_LSR);
        if (status == 0xFFu) {
            g_serial_available = false;
            return;
        }
        if ((status & 0x20u) != 0u) {
            larativa_out8(COM1_DATA, (uint8_t)ch);
            return;
        }
    }
}

void larativa_serial_write(const char *text) {
    if (!text) return;
    while (*text) {
        if (*text == '\n') serial_putc('\r');
        serial_putc(*text++);
    }
}

void larativa_serial_write_hex64(uint64_t value) {
    static const char digits[] = "0123456789ABCDEF";
    larativa_serial_write("0x");
    for (int shift = 60; shift >= 0; shift -= 4) {
        serial_putc(digits[(value >> (uint32_t)shift) & 0x0Fu]);
    }
}

void larativa_serial_write_u64(uint64_t value) {
    char buffer[21];
    uint32_t index = 0;
    if (value == 0) {
        serial_putc('0');
        return;
    }
    while (value != 0 && index < sizeof(buffer)) {
        buffer[index++] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    while (index > 0) serial_putc(buffer[--index]);
}
