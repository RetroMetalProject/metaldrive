// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) Pierpaolo Prazzoli, Grazvydas Ignotas, Fabio Priuli
// Changes: Copyright (c) 2026 David Crespo Tascón
/*
 * Samsung's SSP1601 DSP and the SVP's memory controller, from MAME (src/devices/cpu/ssp1601/ssp1601.cpp, Copyright 2008
 * Grazvydas Ignotas; src/devices/bus/megadrive/svp.cpp, Grazvydas Ignotas, based on reverse engineering by Tasco Deluxe).
 * As there, what Virtua Racing doesn't use is left out: of the flags only Z and N, no other conditions, some modifiers.
 *
 * Changed: C in place of MAME's devices; the registers in locals while it runs, the flags worked out when they are read;
 * the program (instruction RAM, then the ROM) in one array, each word with the number of the code that runs it (KINDS:
 * the 60 forms that are nine tenths of a race have their own, the others a switch); and a loop that waits for the 68000
 * is noticed (wait_test).
 */
#include <string.h>
#include "svp.h"
#include "svp_core.h"

int svp_on;
int svp_line = SVP_LINE;
svp_state_t svp;
static uint32_t s_program[65536];       // the DSP's view: 0x0000 the instruction RAM, 0x0400 the ROM; above the word, its kind
static uint8_t s_kind[65536];           // each instruction's
static const uint16_t *s_rom;
static uint32_t s_words;

#define R (svp.regs)
#define FLAG_Z 0x2000u
#define FLAG_N 0x8000u
#define DECODED(op) ((uint32_t)s_kind[(uint16_t)(op)] << 16 | (uint16_t)(op))
enum { PMC_ADDRESS = 1, PMC_SET = 2 };  // PMC: an address written, its mode to come; both, a PMx to be programmed

/* ---- the memory controller */

static int step(uint32_t mode)          // what an access adds to the address
{
    int n = mode >> 11 & 7;
    if (n == 0) return 0;
    if (n != 7) n--;
    n = 1 << n;
    return mode & 0x8000 ? -n : n;
}

static void put(uint16_t *p, uint32_t d, int over)      // over: the nibbles that aren't 0, a transparent pixel each
{
    if (over) {
        uint32_t m = 0;
        for (uint32_t k = 0xF; k <= 0xF000; k <<= 4) if (d & k) m |= k;
        d = (*p & ~m) | (d & m);
    }
    *p = (uint16_t)d;
}

#define NOT_PM 0xFFFFFFFFu              // the register isn't a memory port now

static int s_dirty;                     // some memory written since the last wait_test

static uint32_t port_read(int n)
{
    if (R.status & PMC_SET) {
        R.pmac_read[n] = R.pmc;
        R.status &= ~(uint32_t)PMC_SET;
        return 0;
    }
    R.status &= ~(uint32_t)PMC_ADDRESS;
    if (n != 4 && !(R.st & 0x60)) return NOT_PM;
    const uint32_t mode = R.pmac_read[n] >> 16, address = R.pmac_read[n] & 0xFFFF;
    uint32_t d = 0;
    if ((mode & 0xFFF0) == 0x0800) {
        const uint32_t at = address | (mode & 0xF) << 16;
        d = at < s_words ? s_rom[at] : 0;
        R.pmac_read[n]++;
    } else if ((mode & 0x47FF) == 0x0018) {
        d = svp.dram[address];
        R.pmac_read[n] += (uint32_t)step(mode);
    }
    R.pmc = R.pmac_read[n];
    return d;
}

static uint32_t port_write(int n, uint32_t d)
{
    if (R.status & PMC_SET) {
        R.pmac_write[n] = R.pmc;
        R.status &= ~(uint32_t)PMC_SET;
        return 0;
    }
    R.status &= ~(uint32_t)PMC_ADDRESS;
    if (n != 4 && !(R.st & 0x60)) return NOT_PM;
    const uint32_t mode = R.pmac_write[n] >> 16, address = R.pmac_write[n] & 0xFFFF;
    s_dirty = 1;
    if ((mode & 0x43FF) == 0x0018) {
        put(&svp.dram[address], d, mode & 0x0400);
        R.pmac_write[n] += (uint32_t)step(mode);
    } else if ((mode & 0xFBFF) == 0x4018) {             // by cells: two words, then the next line of the cell
        put(&svp.dram[address], d, mode & 0x0400);
        R.pmac_write[n] += address & 1 ? 31 : 1;
    } else if ((mode & 0x47FF) == 0x001C) {
        svp.iram[address & 0x3FF] = (uint16_t)d;
        s_program[address & 0x3FF] = DECODED(d);
        R.pmac_write[n] += (uint32_t)step(mode);
    }
    R.pmc = R.pmac_write[n];
    return d;
}

static uint32_t ext_read(int n)         // PM0, PM1, PM2, XST, PM4, -, PMC, AL
{
    uint32_t d;
    switch (n & 7) {
    case 0:
        d = port_read(0);
        if (d == NOT_PM) {
            d = R.xst2;
            R.xst2 &= (uint16_t)~2u;
        }
        return d & 0xFFFF;
    case 1:
    case 2:
        d = port_read(n & 7);
        return d == NOT_PM ? 0 : d & 0xFFFF;
    case 3:
        d = port_read(3);
        return d == NOT_PM ? R.xst : d & 0xFFFF;
    case 4:
        return port_read(4) & 0xFFFF;
    case 6:
        if (R.status & PMC_ADDRESS) {
            R.status = (R.status | PMC_SET) & ~(uint32_t)PMC_ADDRESS;
            return (R.pmc << 4 & 0xFFF0) | (R.pmc >> 4 & 0xF);
        }
        R.status |= PMC_ADDRESS;
        return R.pmc & 0xFFFF;
    case 7:                             // AL: only the bus access counts
        R.status &= ~(uint32_t)(PMC_SET | PMC_ADDRESS);
        return 0;
    }
    return 0;
}

static void ext_write(int n, uint32_t d)
{
    d &= 0xFFFF;
    switch (n & 7) {
    case 0:
        if (port_write(0, d) == NOT_PM) R.xst2 = (uint16_t)d;
        break;
    case 1:
    case 2:
        port_write(n & 7, d);
        break;
    case 3:
        if (port_write(3, d) == NOT_PM) {
            R.xst2 |= 1;
            R.xst = (uint16_t)d;
        }
        break;
    case 4:
        port_write(4, d);
        break;
    case 6:
        if (R.status & PMC_ADDRESS) {
            R.status = (R.status | PMC_SET) & ~(uint32_t)PMC_ADDRESS;
            R.pmc = (R.pmc & 0xFFFF) | d << 16;
        } else {
            R.status |= PMC_ADDRESS;
            R.pmc = (R.pmc & 0xFFFF0000u) | d;
        }
        break;
    }
}

/* ---- the DSP */

static uint32_t general_read(int n)     // the registers not held in locals
{
    if (n == 5) {
        R.sp = R.sp == 0 || R.sp > 6 ? 5 : R.sp - 1;
        return R.stack[R.sp];
    }
    return n >= 8 ? ext_read(n) : 0;
}

static void push(uint32_t d)
{
    if (R.sp >= 6) R.sp = 0;
    R.stack[R.sp++] = (uint16_t)d;
}

#define INLINE static inline __attribute__((always_inline))

// (ri) and its pointer moved after: modifier 0 to 3; direct: the pointer is 3, one of the bank's first four words
INLINE uint32_t bank_read(uint32_t i, uint32_t bank, uint32_t modifier, int direct)
{
    uint16_t *const ram = svp.ram + 256 * bank;
    if (direct) return ram[modifier];
    uint8_t *const p = &R.r[4 * bank + i];
    const uint32_t at = *p, d = ram[at];
    if (modifier == 1) {
        *p = (uint8_t)(at + 1);
    } else if (modifier != 0) {
        const uint32_t next = modifier == 3 ? at + 1 : at - 1, size = R.st & 7;
        if (__builtin_expect(size == 0, 1)) {
            *p = (uint8_t)next;
        } else {
            const uint32_t mask = (1u << size) - 1;
            *p = (uint8_t)((at & ~mask) | (next & mask));
        }
    }
    return d;
}

INLINE void bank_write(uint32_t i, uint32_t bank, uint32_t modifier, int direct, uint32_t d)
{
    uint16_t *const ram = svp.ram + 256 * bank;
    s_dirty = 1;
    if (direct) {
        ram[modifier] = (uint16_t)d;
        return;
    }
    uint8_t *const p = &R.r[4 * bank + i];
    ram[*p] = (uint16_t)d;
    if (modifier) *p = (uint8_t)(*p + (modifier == 2 ? 255 : 1));
}

static uint32_t pointer_read(uint32_t op) { return bank_read(op & 3, op >> 8 & 1, op >> 2 & 3, (op & 3) == 3); }
static void pointer_write(uint32_t op, uint32_t d) { bank_write(op & 3, op >> 8 & 1, op >> 2 & 3, (op & 3) == 3, d); }

static uint32_t pointed_read(uint32_t op)       // ((ri)): the program's word at the address there, which goes up
{
    const uint32_t i = op & 3, bank = op >> 8 & 1, modifier = op >> 2 & 3;
    uint16_t *const ram = svp.ram + 256 * bank;
    if (i != 3 && modifier) return 0;
    s_dirty = 1;
    return (uint16_t)s_program[ram[i == 3 ? modifier : R.r[4 * bank + i]]++];
}

// At a short jump back: the same registers as the last time, and no memory written in between, means that the loop
// goes round until the 68000 writes something. Its writes, and its reads that change a register, end the waiting.
static svp_regs_t s_last;
static int s_compare;                   // s_last holds the last jump's

static int wait_test(void)
{
    if (s_dirty) {                      // a loop that works: nothing kept
        s_dirty = s_compare = 0;
        return 0;
    }
    if (s_compare && memcmp(&s_last, &R, sizeof(s_last)) == 0) return 1;
    s_last = R;
    s_compare = 1;
    return 0;
}

#define WAIT_LOOP 48                    // words back, at most

// The kinds: name, the instruction's bits that count, their value; the first that fits. Pointers: _I the plain (ri), _U
// "+!", _D "-", _S one of the bank's first words
#define KINDS(X) \
    X(NOP, 0xFFFF, 0x0000) X(LD_A_P, 0xFFFF, 0x0037) X(RET, 0xFFFF, 0x0065) X(LD_A_PM0, 0xFFFF, 0x0038) \
    X(LD_A_PM4, 0xFFFF, 0x003C) X(LD_PM4_0, 0xFFFF, 0x00C0) X(LD_PM4_A, 0xFFFF, 0x00C3) X(LD_0_PMC, 0xFFFF, 0x000E) \
    X(LD_PMC_A, 0xFFFF, 0x00E3) X(LD_X_A, 0xFFFF, 0x0013) X(LD_Y_A, 0xFFFF, 0x0023) X(LD_A_X, 0xFFFF, 0x0031) \
    X(LDP_A_S, 0xFEF3, 0x0233) X(LDP_PM4_S, 0xFEF3, 0x02C3) X(LDP_PMC_S, 0xFEF3, 0x02E3) X(LDP_GENERAL_S, 0xFE03, 0x0203) \
    X(LDP_A_U, 0xFEFC, 0x0234) X(LDP_A_I, 0xFEFC, 0x0230) X(LDP_A_D, 0xFEFC, 0x0238) X(LDP_X_U, 0xFEFC, 0x0214) \
    X(LDP_Y_D, 0xFEFC, 0x0228) X(LDP_Y_U, 0xFEFC, 0x0224) X(LDP_0_U, 0xFEFC, 0x0204) X(LDP_AL_I, 0xFEFC, 0x02F0) \
    X(STP_S_A, 0xFEF3, 0x0433) X(STP_S_PM0, 0xFEF3, 0x0483) X(STP_GENERAL_S, 0xFE03, 0x0403) \
    X(STP_U_A, 0xFEFC, 0x0434) X(STP_D_A, 0xFEFC, 0x0438) X(STP_U_AL, 0xFEFC, 0x04F4) \
    X(LD_A_ADR, 0xFE00, 0x0600) X(LD_ADR_A, 0xFE00, 0x0E00) X(LD_A_R, 0xFEF0, 0x1230) X(LD_R_A, 0xFEF0, 0x1430) \
    X(LDI_R, 0xF800, 0x1800) X(LDI_P, 0xFE00, 0x0C00) X(LDA_X, 0xFEF0, 0x4A10) \
    X(CALL, 0xFE00, 0x4800) X(BRA, 0xFEF0, 0x4C00) X(BRA_Z, 0xFEF0, 0x4C50) X(BRA_N, 0xFEF0, 0x4C70) \
    X(SHL, 0xFFFF, 0x9003) X(SHR, 0xFFFF, 0x9002) X(ABS, 0xFFFF, 0x9007) \
    X(MPYA_S, 0xFE03, 0x9603) X(MLD_S, 0xFE03, 0xB603) \
    X(MPYA_US, 0xFE3C, 0x9634) X(MPYA_IS, 0xFE3C, 0x9630) X(MLD_US, 0xFE3C, 0xB634) \
    X(SUB_ADR, 0xFE00, 0x2600) X(CMP_ADR, 0xFE00, 0x6600) X(ADD_ADR, 0xFE00, 0x8600) X(AND_ADR, 0xFE00, 0xA600) \
    X(SUB_I, 0xFE00, 0x3800) X(CMP_I, 0xFE00, 0x7800) X(ADD_I, 0xFE00, 0x9800) X(AND_I, 0xFE00, 0xB800) \
    X(ADD_P, 0xFE0F, 0x8007) X(ADD_Y, 0xFE0F, 0x8002) X(SUB_X, 0xFE0F, 0x2001) \
    X(OTHER, 0x0000, 0x0000)

#define NUMBER(name, bits, value) K_##name,
enum { KINDS(NUMBER) };

static void make_kinds(void)
{
#define PATTERN(name, bits, value) { bits, value },
    static const uint16_t P_[][2] = { KINDS(PATTERN) };
    if (s_kind[0xFFFF]) return;         // OTHER, once made
    for (uint32_t op = 0; op < 65536; op++) {
        int k = 0;
        while ((op & P_[k][0]) != P_[k][1]) k++;
        s_kind[op] = (uint8_t)k;
    }
}

void svp_work(int budget)
{
#define LABEL(name, bits, value) &&L_##name,
    static const void *const L_[] = { KINDS(LABEL) };
    if (svp.waiting) return;
    uint32_t a = R.a, zn = R.zn, x = R.x, y = R.y, pc = R.pc, op, v;
    int cycles = svp.cycles + budget;

#define P() ((uint32_t)((int32_t)(int16_t)x * (int16_t)y * 2))
#define ST() ((R.st & ~(FLAG_Z | FLAG_N)) | (zn == 0 ? FLAG_Z : zn >> 16 & FLAG_N))
#define FETCH() ((uint16_t)s_program[pc++ & 0xFFFF])
#define READ(n, to) switch (n) { \
        case 0: to = 0xFFFF; break; \
        case 1: to = x; break; \
        case 2: to = y; break; \
        case 3: to = a >> 16; break; \
        case 4: to = ST(); break; \
        case 6: to = pc & 0xFFFF; break; \
        case 7: to = P() >> 16; break; \
        case 15: ext_read(7); to = a & 0xFFFF; break; \
        default: to = general_read(n); break; }
#define WRITE(n, d) do { const uint32_t w = (d) & 0xFFFF; switch (n) { \
        case 0: case 7: break; \
        case 1: x = w; break; \
        case 2: y = w; break; \
        case 3: a = (a & 0xFFFF) | w << 16; break; \
        case 4: R.st = (uint16_t)w; zn = w & FLAG_Z ? 0 : w & FLAG_N ? 0x80000000u : 1; break; \
        case 5: push(w); break; \
        case 6: pc = w; cycles--; break; \
        case 15: ext_write(7, w); a = (a & 0xFFFF0000u) | w; break; \
        default: ext_write(n, w); break; } } while (0)
#define TRUE_() ((op & 0xF0) == 0 ? 1 : (op & 0xF0) == 0x50 ? (zn == 0) == (int)(op >> 8 & 1) \
               : (op & 0xF0) == 0x70 ? zn >> 31 == (op >> 8 & 1) : 0)
#define NEXT do { \
        if (cycles <= 0) goto stop; \
        const uint32_t word = s_program[pc & 0xFFFF]; \
        pc++; \
        cycles--; \
        op = (uint16_t)word; \
        goto *L_[word >> 16]; } while (0)
#define BANK (op >> 8 & 1)
#define ADR svp.ram[op & 0x1FF]

    NEXT;
L_NOP: NEXT;
L_LD_A_P: a = P(); NEXT;
L_RET: pc = general_read(5); cycles--; NEXT;
L_LD_A_PM0: v = ext_read(0); WRITE(3, v); NEXT;
L_LD_A_PM4: v = port_read(4); WRITE(3, v); NEXT;
L_LD_PM4_0: port_write(4, 0xFFFF); NEXT;
L_LD_PM4_A: port_write(4, a >> 16); NEXT;
L_LD_0_PMC: ext_read(6); NEXT;
L_LD_PMC_A: ext_write(6, a >> 16); NEXT;
L_LD_X_A: x = a >> 16; NEXT;
L_LD_Y_A: y = a >> 16; NEXT;
L_LD_A_X: WRITE(3, x); NEXT;
L_LDP_A_S: v = bank_read(3, BANK, op >> 2 & 3, 1); WRITE(3, v); NEXT;
L_LDP_PM4_S: port_write(4, bank_read(3, BANK, op >> 2 & 3, 1)); NEXT;
L_LDP_PMC_S: ext_write(6, bank_read(3, BANK, op >> 2 & 3, 1)); NEXT;
L_LDP_GENERAL_S: v = bank_read(3, BANK, op >> 2 & 3, 1); WRITE(op >> 4 & 15, v); NEXT;
L_LDP_A_U: v = bank_read(op & 3, BANK, 1, 0); WRITE(3, v); NEXT;
L_LDP_A_I: v = bank_read(op & 3, BANK, 0, 0); WRITE(3, v); NEXT;
L_LDP_A_D: v = bank_read(op & 3, BANK, 2, 0); WRITE(3, v); NEXT;
L_LDP_X_U: x = bank_read(op & 3, BANK, 1, 0); NEXT;
L_LDP_Y_D: y = bank_read(op & 3, BANK, 2, 0); NEXT;
L_LDP_Y_U: y = bank_read(op & 3, BANK, 1, 0); NEXT;
L_LDP_0_U: bank_read(op & 3, BANK, 1, 0); NEXT;
L_LDP_AL_I: v = bank_read(op & 3, BANK, 0, 0); WRITE(15, v); NEXT;
L_STP_S_A: bank_write(3, BANK, op >> 2 & 3, 1, a >> 16); NEXT;
L_STP_S_PM0: v = ext_read(0); bank_write(3, BANK, op >> 2 & 3, 1, v); NEXT;
L_STP_GENERAL_S: READ(op >> 4 & 15, v); bank_write(3, BANK, op >> 2 & 3, 1, v); NEXT;
L_STP_U_A: bank_write(op & 3, BANK, 1, 0, a >> 16); NEXT;
L_STP_D_A: bank_write(op & 3, BANK, 2, 0, a >> 16); NEXT;
L_STP_U_AL: ext_read(7); bank_write(op & 3, BANK, 1, 0, a); NEXT;
L_LD_A_ADR: WRITE(3, ADR); NEXT;
L_LD_ADR_A: ADR = (uint16_t)(a >> 16); s_dirty = 1; NEXT;
L_LD_A_R: WRITE(3, R.r[(op & 3) | (op >> 6 & 4)]); NEXT;
L_LD_R_A: R.r[(op & 3) | (op >> 6 & 4)] = (uint8_t)(a >> 16); NEXT;
L_LDI_R: R.r[op >> 8 & 7] = (uint8_t)op; NEXT;
L_LDI_P: v = FETCH(); cycles--; pointer_write(op, v); NEXT;
L_LDA_X: x = (uint16_t)s_program[a >> 16]; cycles -= 2; NEXT;
L_CALL:
    v = FETCH();
    cycles--;
    if (TRUE_()) {
        push(pc);
        pc = v;
    }
    NEXT;
#define BRANCH(condition) \
    v = FETCH(); \
    cycles--; \
    if (condition) { \
        const uint32_t back = pc - v; \
        pc = v; \
        if (back - 1 <= WAIT_LOOP) goto short_jump; \
    } \
    NEXT
L_BRA: BRANCH(1);
L_BRA_Z: BRANCH((zn == 0) == (int)BANK);
L_BRA_N: BRANCH(zn >> 31 == BANK);
L_SHL:                                  // in runs, up to six
    a <<= 1;
    while (s_program[pc & 0xFFFF] == (K_SHL << 16 | 0x9003)) {
        a <<= 1;
        pc++;
        cycles--;
    }
    zn = a;
    NEXT;
L_SHR:
    a = (uint32_t)((int32_t)a >> 1);
    while (s_program[pc & 0xFFFF] == (K_SHR << 16 | 0x9002)) {
        a = (uint32_t)((int32_t)a >> 1);
        pc++;
        cycles--;
    }
    zn = a;
    NEXT;
L_ABS: if (a >> 31) a = 0u - a; zn = a; NEXT;
L_MPYA_US:
    zn = a += P();
    x = bank_read(op & 3, 0, 1, 0);
    y = bank_read(op >> 4 & 3, 1, op >> 6 & 3, (op >> 4 & 3) == 3);
    NEXT;
L_MPYA_IS:
    zn = a += P();
    x = bank_read(op & 3, 0, 0, 0);
    y = bank_read(op >> 4 & 3, 1, op >> 6 & 3, (op >> 4 & 3) == 3);
    NEXT;
L_MLD_US:
    zn = a = 0;
    x = bank_read(op & 3, 0, 1, 0);
    y = bank_read(op >> 4 & 3, 1, op >> 6 & 3, (op >> 4 & 3) == 3);
    NEXT;
L_SUB_ADR: zn = a -= (uint32_t)ADR << 16; NEXT;
L_CMP_ADR: zn = a - ((uint32_t)ADR << 16); NEXT;
L_ADD_ADR: zn = a += (uint32_t)ADR << 16; NEXT;
L_AND_ADR: zn = a &= (uint32_t)ADR << 16; NEXT;
L_SUB_I: zn = a -= (op & 0xFF) << 16; NEXT;
L_CMP_I: zn = a - ((op & 0xFF) << 16); NEXT;
L_ADD_I: zn = a += (op & 0xFF) << 16; NEXT;
L_AND_I: zn = a &= (op & 0xFF) << 16; NEXT;
L_ADD_P: zn = a += P(); NEXT;
L_ADD_Y: zn = a += y << 16; NEXT;
L_SUB_X: zn = a -= x << 16; NEXT;

L_MPYA_S:
L_MLD_S:
L_OTHER:
    switch (op >> 9) {
    case 0x00: READ(op & 15, v); WRITE(op >> 4 & 15, v); break;                         // ld d, s
    case 0x01: v = pointer_read(op); WRITE(op >> 4 & 15, v); break;                     // ld d, (ri)
    case 0x02: READ(op >> 4 & 15, v); pointer_write(op, v); break;                      // ld (ri), s
    case 0x04: v = FETCH(); cycles--; WRITE(op >> 4 & 15, v); break;                    // ldi d, imm
    case 0x05: v = pointed_read(op); cycles -= 2; WRITE(op >> 4 & 15, v); break;        // ld d, ((ri))
    case 0x09: v = R.r[(op & 3) | (op >> 6 & 4)]; WRITE(op >> 4 & 15, v); break;        // ld d, ri
    case 0x0A: READ(op >> 4 & 15, v); R.r[(op & 3) | (op >> 6 & 4)] = (uint8_t)v; break;        // ld ri, s
    case 0x25: {                        // ld d, (a)
        const uint32_t at = pc;
        v = (uint16_t)s_program[a >> 16];
        cycles -= 2;
        WRITE(op >> 4 & 15, v);
        if ((op >> 4 & 15) == 6 && at - v <= WAIT_LOOP) goto short_jump;        // a table of jumps: the DSP's main loop
        break;
    }
    case 0x26: pc++; cycles--; break;   // bra, a condition not known
    case 0x48:                          // mod cond, op
        if (TRUE_()) {
            switch (op & 7) {
            case 2: a = (uint32_t)((int32_t)a >> 1); break;
            case 3: a <<= 1; break;
            case 6: a = 0u - a; break;
            case 7: if (a >> 31) a = 0u - a; break;
            }
            zn = a;
        }
        break;
    case 0x1B:                          // mpys, mpya, mld (rj), (ri)
    case 0x4B:
    case 0x5B:
        zn = a = op >> 13 == 1 ? a - P() : op >> 13 == 4 ? a + P() : 0;
        x = bank_read(op & 3, 0, op >> 2 & 3, (op & 3) == 3);
        y = bank_read(op >> 4 & 3, 1, op >> 6 & 3, (op >> 4 & 3) == 3);
        break;
    // op a, s
    case 0x10: case 0x30: case 0x40: case 0x50: case 0x60: case 0x70:
        if ((op & 15) == 7) v = P();
        else if ((op & 15) == 3) v = a;
        else {
            READ(op & 15, v);
            v <<= 16;
        }
        goto operate;
    case 0x11: case 0x31: case 0x41: case 0x51: case 0x61: case 0x71: v = pointer_read(op) << 16; goto operate; // (ri)
    case 0x63: case 0x73: v = (uint32_t)ADR << 16; goto operate;
    case 0x14: case 0x34: case 0x44: case 0x54: case 0x64: case 0x74: v = (uint32_t)FETCH() << 16; cycles--; goto operate;
    case 0x15: case 0x35: case 0x45: case 0x55: case 0x65: case 0x75: v = pointed_read(op) << 16; cycles -= 2; goto operate;
    case 0x19: case 0x39: case 0x49: case 0x59: case 0x69: case 0x79:
        v = (uint32_t)R.r[(op & 3) | (op >> 6 & 4)] << 16;
        goto operate;
    case 0x6C: case 0x7C:
        v = (op & 0xFF) << 16;
    operate:
        switch (op >> 13) {
        case 1: zn = a -= v; break;
        case 3: zn = a - v; break;
        case 4: zn = a += v; break;
        case 5: zn = a &= v; break;
        case 6: zn = a |= v; break;
        case 7: zn = a ^= v; break;
        }
        break;
    }
    NEXT;

short_jump:
    R.a = a; R.zn = zn; R.x = (uint16_t)x; R.y = (uint16_t)y; R.pc = (uint16_t)pc;
    if (wait_test()) {
        svp.waiting = 1;
        svp.cycles = 0;
        return;
    }
    NEXT;

stop:
    svp.cycles = cycles;
    R.a = a; R.zn = zn; R.x = (uint16_t)x; R.y = (uint16_t)y; R.pc = (uint16_t)pc;
}

void svp_run(int budget)
{
    svp_core_join();
    if (svp.waiting) return;
    if (svp_core_on) svp_core_give(budget);
    else svp_work(budget);
}

void svp_sync(void) { svp_core_join(); }

/* ---- the 68000's side: each access to what the DSP may be changing waits for its line first */

int svp_wanted(const uint8_t *rom, size_t size)
{
    return size >= 0x1000 && size <= 0x200000 && rom[0x1C8] == 'S' && rom[0x1C9] == 'V';
}

void svp_start(const uint16_t *rom, uint32_t words)
{
    svp_core_join();
    s_rom = rom;
    s_words = words;
    svp_line = svp_core_start() ? SVP_LINE_CORE : SVP_LINE;
    memset(&svp, 0, sizeof(svp));
    svp_reset();
    svp_on = 1;
}

void svp_reset(void)
{
    svp_core_join();
    R.pc = 0x400;
    R.sp = 0;
    R.st = 0;
    R.zn = 1;
    svp_loaded();
}

void svp_loaded(void)
{
    make_kinds();
    for (uint32_t i = 0; i < 0x400; i++) s_program[i] = DECODED(svp.iram[i]);
    for (uint32_t i = 0x400; i < 65536; i++) s_program[i] = i < s_words ? DECODED(s_rom[i]) : 0;
    svp.waiting = 0;
    s_dirty = 1;
}

uint16_t svp_read(uint32_t address, int dma)
{
    uint32_t w = address >> 1;
    if (dma) w--;                       // the VDP takes each word a word late from this cartridge
    if (w < 0x200000 / 2) return w < s_words ? s_rom[w] : 0xFFFF;
    svp_core_join();
    if (w >= 0x300000 / 2 && w < 0x320000 / 2) return svp.dram[w - 0x300000 / 2];
    if (w >= 0x390000 / 2 && w < 0x3A0000 / 2) {        // the same RAM as cells, 32 lines of them
        w -= 0x390000 / 2;
        return svp.dram[(w & 0x7001) | (w & 0x3E) << 6 | (w & 0xFC0) >> 5];
    }
    if (w >= 0x3A0000 / 2 && w < 0x3B0000 / 2) {
        w -= 0x3A0000 / 2;
        return svp.dram[(w & 0x7801) | (w & 0x1E) << 6 | (w & 0x7E0) >> 4];
    }
    return 0xFFFF;
}

void svp_write(uint32_t address, uint16_t value, int high, int low)
{
    if (address < 0x300000 || address >= 0x320000) return;
    svp_core_join();
    uint16_t *const p = &svp.dram[(address - 0x300000) / 2];
    const uint32_t mask = (high ? 0xFF00u : 0) | (low ? 0xFFu : 0);
    *p = (uint16_t)((*p & ~mask) | (value & mask));
    svp.waiting = 0;
    s_dirty = 1;
}

uint16_t svp_read_register(uint32_t address)
{
    svp_core_join();
    switch (address & 0xE) {
    case 0x0:
    case 0x2:
        return R.xst;
    case 0x4: {
        const uint16_t d = R.xst2;
        R.xst2 &= (uint16_t)~1u;
        if (d & 1) svp.waiting = 0;
        return d;
    }
    }
    return 0;
}

void svp_write_register(uint32_t address, uint16_t value)
{
    if ((address & 0xC) != 0) return;
    svp_core_join();
    R.xst = value;
    R.xst2 |= 2;
    svp.waiting = 0;
}
