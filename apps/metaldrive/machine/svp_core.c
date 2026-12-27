// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
/*
 * svp_core.h on the Pi 3: core 1 started from the firmware's spin table with core 0's own page tables (Circle's, shared
 * between the cores already), left asleep (wfe) when there is no work. Leaving the app resets the whole board.
 */
#include "svp_core.h"
#ifdef SVP_CORE
#include <stdint.h>
#include "svp/svp.h"

#define SPIN_TABLE_CORE1 ((volatile uint64_t *)0xE0)
#define LINE 64

typedef struct {                        // read by core 1 with its caches off: svp_core_start.S knows the order
    uint64_t ttbr0, tcr, mair, cpacr, sctlr, stack;
} __attribute__((aligned(LINE))) registers_t;

registers_t svp_core_registers;
static uint8_t s_stack[16384] __attribute__((aligned(LINE)));

int svp_core_on, svp_core_busy;
static struct { uint32_t given; int budget; } s_work __attribute__((aligned(LINE)));    // core 0 writes, core 1 reads
static struct { uint32_t done; } s_answer __attribute__((aligned(LINE)));               // core 1 writes, core 0 reads

extern void svp_core_entry(void);       // svp_core_start.S

static inline uint64_t ticks(void)      // 19.2 MHz
{
    uint64_t t;
    __asm__ volatile("mrs %0, cntpct_el0" : "=r"(t));
    return t;
}

static void to_memory(const volatile void *p)   // past the caches, for a core that has them off
{
    __asm__ volatile("dc civac, %0\n dsb sy" : : "r"(p) : "memory");
}

void svp_core_main(void)                // core 1's, for good
{
    uint32_t seen = 0;
    __atomic_store_n(&s_answer.done, 0x80000000u, __ATOMIC_RELEASE);    // here
    for (;;) {
        uint32_t given;
        while ((given = __atomic_load_n(&s_work.given, __ATOMIC_ACQUIRE)) == seen) __asm__ volatile("wfe");
        seen = given;
        svp_work(s_work.budget);
        __atomic_store_n(&s_answer.done, seen, __ATOMIC_RELEASE);
    }
}

int svp_core_start(void)
{
    static int tried;
    if (tried) return svp_core_on;
    tried = 1;
    __asm__ volatile("mrs %0, ttbr0_el1" : "=r"(svp_core_registers.ttbr0));
    __asm__ volatile("mrs %0, tcr_el1" : "=r"(svp_core_registers.tcr));
    __asm__ volatile("mrs %0, mair_el1" : "=r"(svp_core_registers.mair));
    __asm__ volatile("mrs %0, cpacr_el1" : "=r"(svp_core_registers.cpacr));
    __asm__ volatile("mrs %0, sctlr_el1" : "=r"(svp_core_registers.sctlr));
    svp_core_registers.stack = (uint64_t)(uintptr_t)(s_stack + sizeof(s_stack));
    to_memory(&svp_core_registers);
    *SPIN_TABLE_CORE1 = (uint64_t)(uintptr_t)svp_core_entry;
    to_memory(SPIN_TABLE_CORE1);
    __asm__ volatile("sev");
    for (const uint64_t t = ticks(); ticks() - t < 19200000 / 10;) {
        if (__atomic_load_n(&s_answer.done, __ATOMIC_ACQUIRE) == 0x80000000u) return svp_core_on = 1;
    }
    return 0;
}

void svp_core_give(int budget)
{
    s_work.budget = budget;
    svp_core_busy = 1;
    __atomic_store_n(&s_work.given, (s_work.given + 1) & 0x7FFFFFFF, __ATOMIC_RELEASE);
    __asm__ volatile("dsb ish\n sev");
}

void svp_core_wait(void)
{
    svp_core_busy = 0;
    if (__atomic_load_n(&s_answer.done, __ATOMIC_ACQUIRE) == s_work.given) return;
    const uint64_t t = ticks();
    while (__atomic_load_n(&s_answer.done, __ATOMIC_ACQUIRE) != s_work.given) {
        if (ticks() - t > 19200000 / 20) {      // 50 ms for a line's 0.03
            svp_core_on = 0;
            return;
        }
    }
}
#endif
