// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
/*
 * What some cartridges have besides their ROM and that clownmdemu doesn't emulate: a serial EEPROM (I2C, 24Cxx)
 * for the saves, and Codemasters' J-Cart, two more pad ports. The core's bus asks here first for 0x200000-0x3FFFFF
 * (bus-main-m68k.c, marked raspmetal:) when the game has either. The EEPROM's bytes are the first of the core's
 * external RAM buffer, so the battery save and the save states hold them.
 */
#ifndef DRIVE_CART_H
#define DRIVE_CART_H

#include <stddef.h>
#include <stdint.h>

typedef struct {                        // in ClownMDEmu_State: saved with it
    uint32_t address;
    uint8_t phase, bits, latch, out;    // the EEPROM's side of the bus
    uint8_t sda, scl;                   // the console's
    uint8_t jcart_th;
} drive_cart_state_t;

typedef struct {
    uint32_t first, last;               // where the EEPROM's lines are written
    uint32_t read_first, read_last;     // where SDA is read
    uint16_t bytes;                     // its size; 0: no EEPROM
    uint8_t scl, sda_in, sda_out;       // the data bus's bits: the clock, SDA written, SDA read
    uint32_t jcart_first, jcart_last;   // the J-Cart's port; 0: none
    uint8_t any_half;                   // 1: a byte written to either half of the bus counts (Codemasters: their games
                                        // write to the even address what the board takes from D0 and D1)
} drive_cart_map_t;

extern const drive_cart_map_t *drive_cart;      // the loaded game's, or NULL

struct ClownMDEmu;

void drive_cart_find(const uint8_t *rom, size_t size);  // sets drive_cart, from the header or the ROM's SHA-1
void drive_cart_reset(drive_cart_state_t *s);
int drive_cart_read(struct ClownMDEmu *md, uint32_t address, uint16_t *value);          // 1: taken
int drive_cart_write(struct ClownMDEmu *md, uint32_t address, uint16_t value, int high, int low);

#endif
