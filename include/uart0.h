/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef MT6789_SERIAL_H
#define MT6789_SERIAL_H
#include <stdint.h>

void uart_puts(const char *text);
void uart_putc(char byte);
void uart_putdec(uint64_t number);
void uart_puthex32(uint32_t number);
void uart_puthex64(uint64_t number);
#endif
