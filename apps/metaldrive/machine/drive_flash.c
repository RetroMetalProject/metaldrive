// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
/*
 * Cartridges of more than 4 MB without bank switching, and their flash chip (drive_flash.h). Written from the S29GL-N's
 * command set: unlock (AA to 555, 55 to 2AA, word addresses), then 90 its identity, 88 the one-time area (left by 90 and 00), A0 a
 * word programmed (bits only go to 0), 80 with a second unlock and 30 a sector erased, 20 the unlock bypass; 98 to 55, the CFI query, its size and
 * layout; F0 back to reading. Each is done at once: a game that polls reads the finished data.
 */
#include <stdio.h>
#include <string.h>
#include "drive_flash.h"

int drive_flat, drive_flash_on;
drive_flash_t drive_flash;

// The games that save in their flash, by the ROM's CRC-32: the first reads its cartridge's one-time area at the start
#define FLASH_CODE 0x48074B89u
#define FLASH_PLAIN 0x46684E68u

static bool s_flat;                     // the game's, while its banks are as at reset
static uint8_t s_otp[256];              // the one-time area: 128 words

enum { READ, IDENTITY, OTP, QUERY };
enum { IDLE, UNLOCK, UNLOCKED, PROGRAM, ERASE, ERASE_UNLOCK, ERASE_UNLOCKED, OTP_EXIT, BYPASS_EXIT };

// The CFI query's answers, from word 0x10: 8 MB, 16 bits, a write buffer of 32 bytes, eight sectors of 8 KB and then 127 of 64
static const uint8_t CFI[] = {
    'Q', 'R', 'Y', 0x02, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00,                      // 10: AMD's commands, its table at 40
    0x27, 0x36, 0x00, 0x00, 0x07, 0x07, 0x0A, 0x00, 0x03, 0x05, 0x04, 0x00,             // 1B: volts, times
    0x17, 0x02, 0x00, 0x05, 0x00, 0x02, 0x07, 0x00, 0x20, 0x00, 0x7E, 0x00, 0x00, 0x01, // 27: 2^23 bytes, the sectors
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    'P', 'R', 'I', '1', '3', 0x00, 0x02, 0x01, 0x00, 0x08, 0x00, 0x00, 0x02, 0xB5, 0xC5, 0x02, 0x01 };     // 40

bool drive_flash_find(const uint8_t *rom, size_t size, uint32_t crc, const char *otp)
{
    drive_flat = drive_flash_on = 0;
    s_flat = false;
    if (size <= 0x400000) return true;
    // Boards with banks of their own: the header says SSF, or Pier Solar's (it looks for a Mega-CD up there)
    s_flat = memcmp(rom + 0x100, "SEGA SSF", 8) != 0 && memcmp(rom + 0x183, "T-5740", 6) != 0;
    drive_flat = s_flat;
    if (size != 0x800000 || (crc != FLASH_CODE && crc != FLASH_PLAIN)) return true;

    drive_flash_on = 1;
    memcpy(drive_flash.save, rom + DRIVE_FLASH_SAVE, DRIVE_FLASH_SIZE);
    drive_flash_reset();
    memset(s_otp, 0xFF, sizeof(s_otp));
    FILE *const f = otp ? fopen(otp, "rb") : NULL;
    const size_t n = f ? fread(s_otp, 1, sizeof(s_otp), f) : 0;
    if (f) fclose(f);
    return crc != FLASH_CODE || n != 0;
}

void drive_flash_banked(const uint8_t banks[8])
{
    drive_flat = s_flat;
    for (int i = 0; i < 8; i++) if (banks[i] != i) drive_flat = 0;
}

void drive_flash_reset(void)
{
    drive_flash.mode = READ;
    drive_flash.step = IDLE;
    drive_flash.bypass = 0;
}

uint16_t drive_flash_read(uint32_t address, uint16_t rom)
{
    const uint32_t word = address / 2;
    if (drive_flash.mode == IDENTITY) {
        switch (word & 0xFF) {
        case 0x00: return 0x0001;       // Spansion
        case 0x01: return 0x227E;       // S29GL064N, 16-bit, model 04
        case 0x0E: return 0x2210;
        case 0x0F: return 0x2200;
        default: return 0;
        }
    }
    if (drive_flash.mode == QUERY) {
        const uint32_t i = (word & 0xFF) - 0x10;
        return i < sizeof(CFI) ? CFI[i] : 0;
    }
    if (drive_flash.mode == OTP && address < 0x10000) {
        const uint32_t i = address & 0xFE;
        return (uint16_t)(s_otp[i] << 8 | s_otp[i + 1]);
    }
    if (address < DRIVE_FLASH_SAVE) return rom;
    const uint32_t i = (address - DRIVE_FLASH_SAVE) & (DRIVE_FLASH_SIZE - 2);
    return (uint16_t)(drive_flash.save[i] << 8 | drive_flash.save[i + 1]);
}

static void program(uint32_t address, uint16_t value)
{
    if (address < DRIVE_FLASH_SAVE) return;             // the game's own sectors: left as they are
    const uint32_t i = (address - DRIVE_FLASH_SAVE) & (DRIVE_FLASH_SIZE - 2);
    drive_flash.save[i] &= value >> 8;
    drive_flash.save[i + 1] &= value & 0xFF;
}

void drive_flash_write(uint32_t address, uint16_t value)
{
    const uint32_t word = address / 2 & 0x7FF;
    const uint8_t d = value & 0xFF;
    drive_flash_t *const s = &drive_flash;
    const int step = s->step;
    s->step = IDLE;
    switch (step) {
    case PROGRAM:
        program(address, value);
        return;
    case OTP_EXIT:                      // 90, then 00
        s->mode = d == 0 ? READ : OTP;
        return;
    case BYPASS_EXIT:
        if (d == 0) s->bypass = 0;
        return;
    }
    if (d == 0xF0 && s->mode != OTP && step == IDLE) {
        s->mode = READ;
        return;
    }
    switch (step) {
    case IDLE:
        if (s->bypass && d == 0xA0) s->step = PROGRAM;
        else if (s->bypass && d == 0x90) s->step = BYPASS_EXIT;
        else if (word == 0x555 && d == 0xAA) s->step = UNLOCK;
        else if ((word & 0xFF) == 0x55 && d == 0x98 && s->mode != OTP) s->mode = QUERY;
        break;
    case UNLOCK:
        if (word == 0x2AA && d == 0x55) s->step = UNLOCKED;
        break;
    case UNLOCKED:
        if (d == 0x90 && s->mode == OTP) s->step = OTP_EXIT;
        else if (d == 0x90) s->mode = IDENTITY;
        else if (d == 0x88) s->mode = OTP;
        else if (d == 0xA0) s->step = PROGRAM;
        else if (d == 0x80) s->step = ERASE;
        else if (d == 0x20) s->bypass = 1;
        break;
    case ERASE:
        if (word == 0x555 && d == 0xAA) s->step = ERASE_UNLOCK;
        break;
    case ERASE_UNLOCK:
        if (word == 0x2AA && d == 0x55) s->step = ERASE_UNLOCKED;
        break;
    case ERASE_UNLOCKED:
        if (d == 0x30 && address >= DRIVE_FLASH_SAVE)
            memset(s->save + ((address - DRIVE_FLASH_SAVE) & 0x10000), 0xFF, 0x10000);
        break;
    }
}
