// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
/*
 * Virtua Racing's chip on a second ARM core (the Pi 3's: SVP_CORE in the Makefile). Each line's work is given to core 1 and
 * core 0 goes on with the 68000; before the 68000 touches the chip's memory or registers, and before the next line's work,
 * core 0 waits for it (svp_core_join). So the chip and the 68000 see each other's writes in the same order as on one core:
 * the result is the same, bit for bit.
 *
 * Only svp_work runs on core 1: no Circle, no memory allocated, no interrupts. Without SVP_CORE all this is nothing.
 */
#ifndef SVP_CORE_H
#define SVP_CORE_H

#ifdef SVP_CORE
extern int svp_core_on;                 // core 1 is there
extern int svp_core_busy;               // core 0's: work given and not waited for yet
int svp_core_start(void);               // once; 1: it answers
void svp_core_give(int budget);
void svp_core_wait(void);               // too long without an answer: core 1 is given up, core 0 does the work from then on
static inline void svp_core_join(void) { if (svp_core_busy) svp_core_wait(); }
#else
enum { svp_core_on = 0 };
static inline int svp_core_start(void) { return 0; }
static inline void svp_core_give(int budget) { (void)budget; }
static inline void svp_core_join(void) { }
#endif

#endif
