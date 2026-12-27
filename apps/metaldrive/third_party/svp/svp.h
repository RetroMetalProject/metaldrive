// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) Pierpaolo Prazzoli, Grazvydas Ignotas, Fabio Priuli
// Changes: Copyright (c) 2026 David Crespo Tascón
/*
 * The SVP, Virtua Racing's cartridge chip: Samsung's SSP1601 DSP and its memory controller, from MAME's (svp.c says what
 * is changed). One chip: its state is svp's.
 */
#ifndef SVP_H
#define SVP_H

#include <stddef.h>
#include <stdint.h>

typedef struct {                        // the DSP and the controller, without the memories: compared by the waiting loops' test
    uint32_t a, zn;                     // the accumulator; the last result, for the Z and N flags
    uint32_t pmac_read[6], pmac_write[6], pmc, status;
    uint16_t x, y, st, pc, sp, xst, xst2, stack[6];
    uint8_t r[8];                       // the pointer registers: 0-2 bank 0's, 4-6 bank 1's
} svp_regs_t;

typedef struct {
    svp_regs_t regs;
    int32_t cycles, waiting;            // waiting: in a loop only the 68000 can end
    uint16_t ram[512], iram[1024], dram[65536];
} svp_state_t;

// Instructions, about, a scanline. The game asks for 15 pictures a second at most, the console's; with fewer than some 1000 it
// slows down; at one a clock (23 MHz: 1464) it goes no faster
#ifndef SVP_LINE
#define SVP_LINE 1000
#endif
#ifndef SVP_LINE_CORE
#define SVP_LINE_CORE SVP_LINE          // on a core of its own (machine/svp_core.h)
#endif

extern int svp_line;                    // the one in use
extern int svp_on;                      // a game with the chip is loaded
extern svp_state_t svp;

int svp_wanted(const uint8_t *rom, size_t size);                // the cartridge's header asks for it
void svp_start(const uint16_t *rom, uint32_t words);            // the ROM in 16-bit words, kept by the caller
void svp_reset(void);
void svp_loaded(void);                  // svp was written over (a save state)
void svp_run(int cycles);               // a line: here, or given to the second core
void svp_work(int cycles);              // the DSP itself
void svp_sync(void);                    // svp at rest: before it is saved or its ROM freed

uint16_t svp_read(uint32_t address, int dma);                   // the 68000's side: the cartridge, 0 to 0x3FFFFF
void svp_write(uint32_t address, uint16_t value, int high, int low);
uint16_t svp_read_register(uint32_t address);                   // 0xA15000 to 0xA1500E
void svp_write_register(uint32_t address, uint16_t value);

#endif
