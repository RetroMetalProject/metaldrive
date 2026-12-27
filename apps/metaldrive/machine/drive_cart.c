// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
/*
 * The cartridges' EEPROM and J-Cart (drive_cart.h). The EEPROM is written from the 24Cxx parts' protocol (the
 * 128-byte X24C01's one-byte address, the 256 to 2048-byte parts' block bits in the device byte, the larger ones'
 * two address bytes). Which game has what, and on which lines, are facts taken from BlastEm's rom.db (Michael
 * Pavone, GPL-3.0-or-later); its code is not used.
 */
#include <stdbool.h>
#include <string.h>
#include "source/clownmdemu.h"          // the core's (its folder is on the include path)

const drive_cart_map_t *drive_cart;

#define ALL 0x200000, 0x3FFFFF, 0x200000, 0x3FFFFF
#define ACCLAIM 0x200000, 0x200001, 0x200000, 0x200001
#define CODEMASTERS 0x300000, 0x37FFFF, 0x380000, 0x387FFF
#define CODEMASTERS_WIDE 0x300000, 0x37FFFF, 0x380000, 0x3FFFFF

static const struct {
    const char *id;                     // the header's product number, or the ROM's SHA-1 (40 digits)
    drive_cart_map_t map;
} GAMES[] = {
    // Sega's board: SDA on D0, the clock on D1
    { "MK-1228",  { ALL, 128, 1, 0, 0, 0, 0 } },        // Greatest Heavyweights
    { "G-5538",   { ALL, 128, 1, 0, 0, 0, 0 } },        // Greatest Heavyweights (Japan)
    { "PR-1993",  { ALL, 128, 1, 0, 0, 0, 0 } },        // Greatest Heavyweights (prototype)
    { "00001211", { ALL, 128, 1, 0, 0, 0, 0 } },        // Sports Talk Baseball
    { "00004076", { ALL, 128, 1, 0, 0, 0, 0 } },        // Honoo no Toukyuuji Dodge Danpei
    { "00054503", { ALL, 128, 1, 0, 0, 0, 0 } },        // Game Toshokan
    { "T-12046",  { ALL, 128, 1, 0, 0, 0, 0 } },        // Mega Man: The Wily Wars
    { "T-12053",  { ALL, 128, 1, 0, 0, 0, 0 } },        // Rockman Mega World
    { "G-4060",   { ALL, 128, 1, 0, 0, 0, 0 } },        // Wonder Boy in Monster World
    { "G-4524",   { ALL, 128, 1, 0, 0, 0, 0 } },        // Ninja Burai Densetsu
    { "MK-1215",  { ALL, 128, 1, 0, 0, 0, 0 } },        // Evander Holyfield's Boxing
    // Electronic Arts' board: SDA on D7, the clock on D6
    { "T-50176",  { ALL, 128, 6, 7, 7, 0, 0 } },        // Rings of Power
    { "T-50396",  { ALL, 128, 6, 7, 7, 0, 0 } },        // NHLPA Hockey 93
    { "T-50446",  { ALL, 128, 6, 7, 7, 0, 0 } },        // John Madden Football 93
    { "T-50516",  { ALL, 128, 6, 7, 7, 0, 0 } },        // John Madden Football 93: Championship Edition
    { "T-50606",  { ALL, 128, 6, 7, 7, 0, 0 } },        // Bill Walsh College Football
    // Acclaim's boards
    { "T-081326", { ALL, 256, 1, 0, 1, 0, 0 } },        // NBA Jam
    { "T-81033",  { ALL, 256, 1, 0, 1, 0, 0 } },        // NBA Jam (Japan)
    { "T-081276", { ACCLAIM, 256, 8, 0, 0, 0, 0 } },    // NFL Quarterback Club
    { "T-81406",  { ACCLAIM, 512, 8, 0, 0, 0, 0 } },    // NBA Jam TE
    { "T-081586", { ACCLAIM, 2048, 8, 0, 0, 0, 0 } },   // NFL Quarterback Club 96
    { "T-81576",  { ACCLAIM, 8192, 8, 0, 0, 0, 0 } },   // College Slam
    { "T-81476",  { ACCLAIM, 8192, 8, 0, 0, 0, 0 } },   // Frank Thomas Big Hurt Baseball
    // Codemasters': SDA written on D0, the clock on D1, SDA read on D7; the J-Cart's port above
    { "T-120106", { CODEMASTERS_WIDE, 1024, 1, 0, 7, 0, 0, 1 } },                  // Brian Lara Cricket
    { "T-120146", { CODEMASTERS_WIDE, 8192, 1, 0, 7, 0, 0, 1 } },                  // Brian Lara Cricket 96
    { "T-120096", { CODEMASTERS, 2048, 1, 0, 7, 0x388000, 0x38FFFF, 1 } },         // Micro Machines 2
    { "e8ff759679a0df2b3f9ece37ef686f248d3cf37b", { CODEMASTERS, 2048, 1, 0, 7, 0x388000, 0x38FFFF, 1 } },  // MM 96
    { "9f47fcc7bb2f5921cb1c3beb06b668ffb292cb08", { CODEMASTERS_WIDE, 2048, 1, 0, 7, 0, 0, 1 } },           // MM 96
    { "6d3df64ab8bb0b559f216adca62d1cdd74704a26", { CODEMASTERS, 1024, 1, 0, 7, 0x388000, 0x38FFFF, 1 } },  // MM Military
    { "222a66cdb8865a7f89e5a72418413888bb400176", { 0, 0, 0, 0, 0, 0, 0, 0, 0x200000, 0x3FFFFF } },      // Pete Sampras
    { "4c830ace4590294bb374b4cab71ebebf44d9a07a", { 0, 0, 0, 0, 0, 0, 0, 0, 0x200000, 0x3FFFFF } },      // Pete Sampras
    { "3f73dcabcdf0d781834fcc673533301b82f0e91b", { 0, 0, 0, 0, 0, 0, 0, 0, 0x200000, 0x3FFFFF } },      // Pete Sampras (v1.2, not in rom.db)
};

static uint32_t rol(uint32_t v, int n) { return v << n | v >> (32 - n); }

static void sha1_block(uint32_t h[5], const uint8_t *p)
{
    uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 16; i++, p += 4) w[i] = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
    for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    for (int i = 0; i < 80; i++) {
        const uint32_t f = i < 20 ? ((b & c) | (~b & d)) + 0x5A827999 : i < 40 ? (b ^ c ^ d) + 0x6ED9EBA1
                         : i < 60 ? ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDC : (b ^ c ^ d) + 0xCA62C1D6;
        const uint32_t t = rol(a, 5) + f + e + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

static void sha1_hex(const uint8_t *p, size_t n, char out[41])
{
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    size_t i = 0;
    for (; i + 64 <= n; i += 64) sha1_block(h, p + i);
    uint8_t last[128] = { 0 };
    const size_t rest = n - i, len = rest < 56 ? 64 : 128;
    memcpy(last, p + i, rest);
    last[rest] = 0x80;
    for (int k = 0; k < 8; k++) last[len - 1 - k] = (uint8_t)((uint64_t)n * 8 >> 8 * k);
    sha1_block(h, last);
    if (len == 128) sha1_block(h, last + 64);
    for (int k = 0; k < 40; k++) out[k] = "0123456789abcdef"[h[k / 8] >> (28 - k % 8 * 4) & 15];
    out[40] = 0;
}

void drive_cart_find(const uint8_t *rom, size_t size)
{
    drive_cart = NULL;
    if (size < 0x200) return;
    char id[12];                        // "GM T-120096-00", "GM MK-1228 -00": up to the revision
    int n = 0;
    for (int i = 0x183; i < 0x18E && rom[i] == ' '; i++) n = i - 0x182;
    int k = 0;
    for (int i = 0x183 + n; i < 0x18B && rom[i] > ' ' && rom[i] < 127; i++) id[k++] = (char)rom[i];
    id[k] = 0;
    while (k > 0 && id[k - 1] == '-') id[--k] = 0;
    for (size_t i = 0; k > 0 && i < sizeof(GAMES) / sizeof(GAMES[0]); i++) {
        if (strcmp(id, GAMES[i].id) != 0) continue;
        // a header that declares static RAM on a Sega board: a patched game that saves there (Wily Wars' translations)
        const bool ram = rom[0x1B0] == 'R' && rom[0x1B1] == 'A' && rom[0x1B3] == 0x20 && rom[0x1B5] == 0x20;
        if (!(ram && GAMES[i].map.bytes == 128 && GAMES[i].map.scl == 1)) drive_cart = &GAMES[i].map;
        return;
    }
    if (size > 0x200000) return;        // the games known by their SHA-1 are of 2 MB at most
    char hash[41];
    sha1_hex(rom, size, hash);
    for (size_t i = 0; i < sizeof(GAMES) / sizeof(GAMES[0]); i++) {
        if (strcmp(hash, GAMES[i].id) == 0) { drive_cart = &GAMES[i].map; return; }
    }
}

/* ---- the EEPROM */
enum { IDLE, DEVICE, ADDRESS_HIGH, ADDRESS, DATA, READ };

void drive_cart_reset(drive_cart_state_t *s)
{
    memset(s, 0, sizeof(*s));
    s->out = 1;
    s->jcart_th = 1;
}

// The device byte: 1010, then the block (a 2 KB part's three bits; a smaller one's spare bits are its pins, tied low)
static bool selected(uint8_t device)
{
    const uint32_t blocks = drive_cart->bytes < 4096 ? drive_cart->bytes / 256u : 1;
    return (device & 0xF0) == 0xA0 && (device >> 1 & 7u) < blocks;
}

static void received(drive_cart_state_t *s, uint8_t *mem)       // a byte from the console, and the next phase
{
    const uint32_t mask = drive_cart->bytes - 1u;
    switch (s->phase) {
    case DEVICE:
        if (drive_cart->bytes <= 128) {
            s->address = s->latch >> 1;
            s->phase = s->latch & 1 ? READ : DATA;
        } else if (!selected(s->latch)) {
            s->phase = IDLE;
        } else {
            if (drive_cart->bytes < 4096) s->address = ((s->latch >> 1 & 7u) << 8 | (s->address & 0xFF)) & mask;
            s->phase = s->latch & 1 ? READ : drive_cart->bytes < 4096 ? ADDRESS : ADDRESS_HIGH;
        }
        break;
    case ADDRESS_HIGH:
        s->address = (uint32_t)s->latch << 8 & mask;
        s->phase = ADDRESS;
        break;
    case ADDRESS:
        s->address = ((s->address & ~0xFFu) | s->latch) & mask;
        s->phase = DATA;
        break;
    case DATA: {                        // a run of bytes wraps within its page (NBA Jam TE clears one page so)
        const uint32_t page = drive_cart->bytes <= 128 ? 3 : drive_cart->bytes <= 256 ? 7 : drive_cart->bytes <= 2048 ? 15 : 63;
        mem[s->address] = s->latch;
        s->address = (s->address & ~page) | ((s->address + 1) & page);
        break;
    }
    }
}

static void lines(drive_cart_state_t *s, uint8_t *mem, uint8_t sda, uint8_t scl)
{
    if (scl && s->scl) {
        if (sda != s->sda) {            // SDA moving with the clock high: a start (down) or a stop (up)
            s->phase = sda ? IDLE : DEVICE;
            s->bits = 0;
            s->out = 1;
        }
    } else if (scl) {                   // the clock up: a bit taken
        if (s->phase != IDLE && s->phase != READ && s->bits < 8) s->latch = (uint8_t)(s->latch << 1 | sda);
        if (s->phase == READ && s->bits == 8 && sda) s->phase = IDLE;   // not acknowledged: the last byte
        if (s->phase != IDLE) s->bits++;
    } else if (s->scl && s->phase != IDLE) {    // the clock down: the next bit put out
        if (s->bits == 8 && s->phase != READ) {         // the acknowledge, unless another chip is called
            s->out = s->phase == DEVICE && drive_cart->bytes > 128 && !selected(s->latch);
        } else if (s->bits >= 9) {
            if (s->phase == READ) s->address = (s->address + 1) & (drive_cart->bytes - 1u);
            else received(s, mem);
            s->bits = 0;
            s->out = s->phase == READ ? mem[s->address] >> 7 : 1;
        } else if (s->phase == READ) {
            s->out = s->bits == 8 ? 1 : mem[s->address] >> (7 - s->bits) & 1;
        }
    } else if (s->scl) {
        s->out = 1;
    }
    s->sda = sda;
    s->scl = scl;
}

/* ---- the J-Cart: two 3-button pads, players 3 and 4, on one word; bit 0 written is their TH line */
static uint16_t pad3(struct ClownMDEmu *md, int player, int th)
{
    const ClownMDEmu_Callbacks *const cb = md->callbacks;
#define UP_(b) (cb->input_requested((void *)cb->user_data, (cc_u8f)player, CLOWNMDEMU_BUTTON_##b) ? 0u : 1u)
    const unsigned v = UP_(UP) | UP_(DOWN) << 1;
    return (uint16_t)(th ? v | UP_(LEFT) << 2 | UP_(RIGHT) << 3 | UP_(B) << 4 | UP_(C) << 5 | 0x40
                         : v | UP_(A) << 4 | UP_(START) << 5);
#undef UP_
}

int drive_cart_read(struct ClownMDEmu *md, uint32_t address, uint16_t *value)
{
    drive_cart_state_t *const s = &md->state.cart;
    if (drive_cart->jcart_last && address >= drive_cart->jcart_first && address <= drive_cart->jcart_last) {
        *value = (uint16_t)((pad3(md, 2, s->jcart_th) << 8 | pad3(md, 3, s->jcart_th)) & 0xBFFF);   // D14 reads low
        return 1;
    }
    if (drive_cart->bytes && address >= drive_cart->read_first && address <= drive_cart->read_last) {
        *value = (uint16_t)((s->sda & s->out) << drive_cart->sda_out);
        return 1;
    }
    return 0;
}

int drive_cart_write(struct ClownMDEmu *md, uint32_t address, uint16_t value, int high, int low)
{
    drive_cart_state_t *const s = &md->state.cart;
    if (drive_cart->jcart_last && address >= drive_cart->jcart_first && address <= drive_cart->jcart_last) {
        if (low) s->jcart_th = value & 1;
        return 1;
    }
    if (drive_cart->bytes && address >= drive_cart->first && address <= drive_cart->last) {
        const int scl = drive_cart->scl, sda = drive_cart->sda_in;
        if (drive_cart->any_half) high = low = 1;       // the 68000 puts a byte on both halves
        lines(s, md->state.external_ram.buffer, (sda < 8 ? low : high) ? value >> sda & 1 : s->sda,
              (scl < 8 ? low : high) ? value >> scl & 1 : s->scl);
        return 1;
    }
    return 0;
}
