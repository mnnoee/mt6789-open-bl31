/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * open_bl31 — базовый рантайм (core/runtime.c)
 *
 * Инициализация CPU0 (фиксированная ABI-точка 0x48200800, вызывается
 * SPL через трамплин 0x48200800) и диагностика необработанных
 * исключений EL3.
 */

#include <stdint.h>
#include "bl31.h"
#include "mmio.h"
#include "platform_mt6789.h"
#include "uart0.h"

/*
 * void bl31_runtime_setup_cpu0(void)
 * Вызывается SPL один раз до ERET в U-Boot.
 * 1) очищает .bss open_bl31 (linker-границы __bl31_bss_start/end,
 *    оба выровнены на 16 байт);
 * 2) ставит VBAR_EL3 = bl31_vectors = 0x48200000;
 * 3) инициализирует GICR CPU0 и включает ICC_SRE_EL3.
 */
void bl31_runtime_setup_cpu0(void)
{
    uint64_t *p = (uint64_t *)(uintptr_t)__bl31_bss_start;
    uint64_t *e = (uint64_t *)(uintptr_t)__bl31_bss_end;

    for (; p < e; p++)
        *p = 0;

    uint64_t vbar = (uint64_t)(uintptr_t)bl31_vectors;
    __asm__ volatile("msr vbar_el3, %0" : : "r"(vbar) : "memory");
    isb();

    gicr_redist_init(0U);

    uint64_t sre;
    __asm__ volatile("mrs %0, S3_6_C12_C12_5" : "=r"(sre));
    sre |= 0xFUL;
    __asm__ volatile("msr S3_6_C12_C12_5, %0" : : "r"(sre) : "memory");
    isb();
}

/*
 * Диагностика необработанного исключения EL3: ESR_EL3 / FAR_EL3 / ELR_EL3
 * в UART, затем WDT software reset (возврат в asm-заглушку wfe — на случай,
 * если reset не сработал).
 */
void bl31_unhandled_exc(uint64_t vec_id, struct smc_frame *f)
{
    uint64_t esr, far;
    __asm__ volatile("mrs %0, esr_el3" : "=r"(esr));
    __asm__ volatile("mrs %0, far_el3" : "=r"(far));
    uart_puts("\n[BL31] FATAL EXC vec=");
    uart_puthex32((uint32_t)vec_id);
    uart_puts(" ESR=");
    uart_puthex64(esr);
    uart_puts(" FAR=");
    uart_puthex64(far);
    uart_puts(" ELR=");
    uart_puthex64(f->elr_el3);
    uart_puts("\n");
    wdt_sw_reset();
}
