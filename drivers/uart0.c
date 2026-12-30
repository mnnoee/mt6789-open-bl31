/* SPDX-License-Identifier: BSD-3-Clause */
#include "uart0.h"
#include "platform_mt6789.h"
#include "mmio.h"

/* UART0 is already configured by the loader. */
static void transmit(uint8_t byte)
{
    while (!(mmio_read32(UART_LSR) & UART_LSR_THRE))
        __asm__ volatile("yield");
    mmio_write32(UART_THR, byte);
}

void uart_putc(char byte)
{
    if (byte == '\n')
        transmit('\r');
    transmit((uint8_t)byte);
}

void uart_puts(const char *text)
{
    for (; *text; ++text)
        uart_putc(*text);
}

/* At most 20 decimal digits or 16 hexadecimal digits. */
static void number(uint64_t value, unsigned radix, unsigned width)
{
    char digits[20];
    unsigned used = 0;

    do {
        digits[used++] = "0123456789abcdef"[value % radix];
        value /= radix;
    } while (value || used < width);

    while (used)
        transmit(digits[--used]);
}

void uart_puthex32(uint32_t value)
{
    uart_puts("0x");
    number(value, 16, 8);
}

void uart_puthex64(uint64_t value)
{
    uart_puts("0x");
    number(value, 16, 16);
}

void uart_putdec(uint64_t value)
{
    number(value, 10, 1);
}
