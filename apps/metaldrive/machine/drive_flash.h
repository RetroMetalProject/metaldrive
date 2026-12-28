// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
/*
 * Cartridges of more than 4 MB without bank switching, and the flash chip some of them save in, which clownmdemu doesn't
 * emulate. drive_flat: the upper 4 MB is read at 0x400000-0x7FFFFF, where the core has the Mega-CD (bus-main-m68k.c, marked
 * raspmetal:). drive_flash_on: the ROM is a parallel flash (S29GL064N: 16-bit AMD commands) and the game saves in its last two
 * 64 KB sectors; they are the battery save.
 */
#ifndef DRIVE_FLASH_H
#define DRIVE_FLASH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DRIVE_FLASH_SAVE 0x7E0000       // the two sectors
#define DRIVE_FLASH_SIZE 0x20000

typedef struct {                        // the save states of a flash game hold it
    uint8_t mode, step, bypass, unused;
    uint8_t save[DRIVE_FLASH_SIZE];
} drive_flash_t;

extern int drive_flat, drive_flash_on;
extern drive_flash_t drive_flash;

// Sets both from the game's header; the file `otp` (or NULL) holds the chip's one-time area, as the 68000 reads it.
// false: this game needs that file and it isn't there
bool drive_flash_find(const uint8_t *rom, size_t size, uint32_t crc, const char *otp);
void drive_flash_banked(const uint8_t banks[8]);        // the bank registers changed (a write, a state)
void drive_flash_reset(void);
// Any address of the cartridge, 0 to 0x7FFFFF; `rom` the word the ROM has there
uint16_t drive_flash_read(uint32_t address, uint16_t rom);
void drive_flash_write(uint32_t address, uint16_t value);

#endif
