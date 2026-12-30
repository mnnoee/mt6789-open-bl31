/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef MT6789_IO_H
#define MT6789_IO_H

#include <stdint.h>

/* Device registers are 32-bit. Keep compiler ordering around each access.
 * Hardware completion is explicit at the transaction boundary. */
static inline void compiler_fence(void)
{
    __asm__ volatile("" ::: "memory");
}

static inline uint32_t mmio_read32(uintptr_t port)
{
    compiler_fence();
    uint32_t data = *(volatile uint32_t *)port;
    compiler_fence();
    return data;
}

static inline void mmio_write32(uintptr_t port, uint32_t data)
{
    compiler_fence();
    *(volatile uint32_t *)port = data;
    compiler_fence();
}

static inline void mmio_update(uintptr_t port, uint32_t clear, uint32_t set)
{
    mmio_write32(port, (mmio_read32(port) & ~clear) | set);
}

static inline void mmio_setbits32(uintptr_t port, uint32_t bits)
{
    mmio_update(port, 0, bits);
}

static inline void mmio_clrbits32(uintptr_t port, uint32_t bits)
{
    mmio_update(port, bits, 0);
}

static inline void dsb_sy(void) { __asm__ volatile("dsb sy" ::: "memory"); }
static inline void isb(void) { __asm__ volatile("isb" ::: "memory"); }

#endif
