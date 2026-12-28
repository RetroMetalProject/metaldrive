// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
/*
 * MetalDrive: the Mega Drive for components/emu_platform, on clownmdemu's core (third_party/clownmdemu, AGPL-3.0-or-later),
 * called directly, a frame at a time. The core is compiled into this file (its unity.c).
 *
 *
 * The picture: each line the core finishes, palette indices, goes through a table of 32-bit colours straight into the
 * platform's frame (rgb32), 256 or 320 pixels, the 224 lines (V28) centred in the 240. Interlace mode 2's 448 lines
 * show one of its two fields.
 * The sound: the core's mix at the PSG's own rate (about 223 kHz), averaged four to one (about 56 kHz) and handed to the
 * platform, which stretches it to the frame's time.
 * The games are in MD/, their .sav files (the cartridge's 64 KB, as Genesis Plus GX keeps them) beside them; the save states,
 * which are the core's own, and the settings have names of their own (drive_outer.c).
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "unity.c"                      // the core
#define MIXER_IMPLEMENTATION
#define MIXER_ASSERT(x) ((void)0)
#include "mixer.h"

#include "emu_platform.h"
#include "emu_outer.h"
extern const emu_outer_t drive_outer;   // drive_outer.c

static const char *const EXTS[] = { ".md", ".bin", ".gen", ".smd", NULL };

#define PITCH (EMU_RGB_W * 4)           // the frame's bytes a row
#define DECIMATE 4                      // sound frames of the core's in one of ours
#define MAX_SOUND (4480 / DECIMATE + 8) // a PAL frame's

static ClownMDEmu s_md;
static ClownMDEmu_Callbacks s_callbacks;
static Mixer_State s_mixer;
static bool s_mixer_on, s_loaded, s_pal;
static uint16_t *s_rom;                 // the cartridge in 16-bit words, as the core takes it
static uint32_t s_rom_words, s_rom_crc;
static uint32_t s_colour[256];          // 0xFFRRGGBB
static int s_width = 320, s_lines = 224;
static uint16_t s_pads[EMU_PADS];
static int16_t s_sound[2 * MAX_SOUND];
static int s_sound_n, s_sum[2], s_summed;
static const char *s_error;
static char s_otp_path[320];             // <game>.otp, a flash chip's one-time area (drive_flash.h)

/* ---- the core's callbacks */

static void colour_updated(void *user, cc_u16f index, cc_u16f bgr)      // 0BGR, 4 bits each
{
    (void)user;
    const uint32_t r = bgr & 15, g = bgr >> 4 & 15, b = bgr >> 8 & 15;
    s_colour[index & 255] = 0xFF000000u | r * 17 << 16 | g * 17 << 8 | b * 17;
}

static void scanline_rendered(void *user, cc_u16f line, const cc_u8l *pixels, cc_u16f left, cc_u16f right, cc_u16f width,
                              cc_u16f height)
{
    (void)user;
    int y = (int)line, h = (int)height;
    if (h > EMU_SCREEN_H) {             // interlace mode 2: its even lines
        if (y & 1) return;
        y /= 2;
        h /= 2;
    }
    if (y == 0) {
        s_width = (int)width;
        s_lines = h;
    }
    if (y >= s_lines || s_lines > EMU_SCREEN_H) return;
    if (right > EMU_RGB_W) right = EMU_RGB_W;
    uint32_t *const out = (uint32_t *)(emu_framebuffer() + (size_t)((EMU_SCREEN_H - s_lines) / 2 + y) * PITCH);
    for (cc_u16f x = left; x < right; x++) out[x] = s_colour[pixels[x]];
}

static cc_bool input_requested(void *user, cc_u8f player, ClownMDEmu_Button button)
{
    static const uint16_t BIT[CLOWNMDEMU_BUTTON_MAX] = {
        [CLOWNMDEMU_BUTTON_UP] = EMU_PAD6_UP, [CLOWNMDEMU_BUTTON_DOWN] = EMU_PAD6_DOWN,
        [CLOWNMDEMU_BUTTON_LEFT] = EMU_PAD6_LEFT, [CLOWNMDEMU_BUTTON_RIGHT] = EMU_PAD6_RIGHT,
        [CLOWNMDEMU_BUTTON_A] = EMU_PAD6_A, [CLOWNMDEMU_BUTTON_B] = EMU_PAD6_B, [CLOWNMDEMU_BUTTON_C] = EMU_PAD6_C,
        [CLOWNMDEMU_BUTTON_X] = EMU_PAD6_X, [CLOWNMDEMU_BUTTON_Y] = EMU_PAD6_Y, [CLOWNMDEMU_BUTTON_Z] = EMU_PAD6_Z,
        [CLOWNMDEMU_BUTTON_START] = EMU_PAD6_START, [CLOWNMDEMU_BUTTON_MODE] = EMU_PAD6_MODE };
    (void)user;
    return player < EMU_PADS && (unsigned)button < CLOWNMDEMU_BUTTON_MAX && (s_pads[player] & BIT[button]) != 0;
}

typedef void generate_t(ClownMDEmu *md, cc_s16l *samples, size_t frames);
static void fm(void *user, ClownMDEmu *md, size_t n, generate_t *make) { (void)user; make(md, Mixer_AllocateFMSamples(&s_mixer, n), n); }
static void psg(void *user, ClownMDEmu *md, size_t n, generate_t *make) { (void)user; make(md, Mixer_AllocatePSGSamples(&s_mixer, n), n); }
static void pcm(void *user, ClownMDEmu *md, size_t n, generate_t *make) { (void)user; make(md, Mixer_AllocatePCMSamples(&s_mixer, n), n); }
static void cdda(void *user, ClownMDEmu *md, size_t n, generate_t *make) { (void)user; make(md, Mixer_AllocateCDDASamples(&s_mixer, n), n); }

// No Mega-CD: no disc, no files
static void cd_seeked(void *user, cc_u32f sector) { (void)user; (void)sector; }
static void cd_sector_read(void *user, cc_u16l *buffer) { (void)user; memset(buffer, 0, 2048); }
static cc_bool cd_track_seeked(void *user, cc_u16f track, ClownMDEmu_CDDAMode mode) { (void)user; (void)track; (void)mode; return cc_false; }
static size_t cd_audio_read(void *user, cc_s16l *buffer, size_t n) { (void)user; (void)buffer; (void)n; return 0; }
static cc_bool no_file(void *user, const char *name) { (void)user; (void)name; return cc_false; }
static cc_s16f no_byte(void *user) { (void)user; return -1; }
static void no_write(void *user, cc_u8f byte) { (void)user; (void)byte; }
static void no_close(void *user) { (void)user; }
static cc_bool no_size(void *user, const char *name, size_t *size) { (void)user; (void)name; (void)size; return cc_false; }

static void mixed(void *user, const cc_s16l *p, size_t n)       // the frame's sound, stereo
{
    (void)user;
    s_sound_n = 0;
    for (size_t i = 0; i < n; i++, p += 2) {
        s_sum[0] += p[0];
        s_sum[1] += p[1];
        if (++s_summed == DECIMATE) {
            if (s_sound_n < MAX_SOUND) {
                s_sound[2 * s_sound_n] = (int16_t)(s_sum[0] / DECIMATE);
                s_sound[2 * s_sound_n++ + 1] = (int16_t)(s_sum[1] / DECIMATE);
            }
            s_sum[0] = s_sum[1] = s_summed = 0;
        }
    }
}

/* ---- the cartridge */

static bool interleaved(const uint8_t *rom, size_t size)        // .smd: a 512-byte header, then 16 KB blocks
{
    return size > 0x4200 && size % 512 == 0 && size / 512 % 2 == 1 && memcmp(rom + 0x100, "SEGA", 4) != 0;
}

static uint8_t *deinterleave(const uint8_t *rom, size_t *size)  // even bytes in each block's second half
{
    const size_t n = (*size - 512) & ~(size_t)0x3FFF;
    uint8_t *const out = malloc(n);
    if (!out) return NULL;
    for (size_t b = 0; b < n; b += 0x4000) {
        for (size_t i = 0; i < 0x2000; i++) {
            out[b + 2 * i] = rom[512 + b + 0x2000 + i];
            out[b + 2 * i + 1] = rom[512 + b + i];
        }
    }
    *size = n;
    return out;
}

// The header's regions as bits: 1 Japan, 2 Japan at 50 Hz, 4 USA, 8 Europe; the console is the first of USA, Japan
// and Europe it names
static int header_regions(const uint8_t field[4])
{
    int c = 0;
    if (!strncasecmp((const char *)field, "eur", 3)) return 8;
    if (!strncasecmp((const char *)field, "jap", 3)) return 1;
    if (!strncasecmp((const char *)field, "usa", 3)) return 4;
    for (int i = 0; i < 4; i++) {
        const int v = toupper(field[i]);
        if (v == 'U') c |= 4;
        else if (v == 'J' || v == 'K') c |= 1;
        else if (v == 'E') c |= 8;
        else if (v < 16) c |= v;
        else if (v >= '0' && v <= '9') c |= v - '0';
        else if (v >= 'A' && v <= 'F') c |= v - 'A' + 10;
    }
    return c;
}

static const char *not_supported(const uint8_t *rom, size_t size)
{
    if (size < 0x200) return "Not a Mega Drive game";
    if (!memcmp(rom + 0x100, "SEGA 32X", 8)) return "32X games aren't supported";
    return NULL;
}

static void unload(void)
{
    svp_sync();
    if (s_mixer_on) Mixer_Deinitialise(&s_mixer);
    s_mixer_on = s_loaded = false;
    free(s_rom);
    s_rom = NULL;
    drive_cart = NULL;
    drive_flat = drive_flash_on = 0;
    svp_on = 0;
}

// The game's path, for the file beside it; the platform then reads the game and calls load
static esp_err_t load_path(const char *name, const char *path, const char *ext)
{
    (void)name;
    snprintf(s_otp_path, sizeof(s_otp_path), "%.*s.otp", (int)(strlen(path) - strlen(ext)), path);
    return ESP_ERR_NOT_SUPPORTED;
}

static esp_err_t load(const char *name, uint8_t *rom, size_t size)
{
    unload();
    uint8_t *own = NULL;
    if (interleaved(rom, size)) {
        own = deinterleave(rom, &size);
        if (!own) return ESP_ERR_NO_MEM;
        rom = own;
    }
    s_error = not_supported(rom, size);
    if (s_error) {
        free(own);
        return ESP_ERR_NOT_SUPPORTED;
    }
    const int regions = header_regions(rom + 0x1F0);
    const bool overseas = (regions & 4) || !(regions & 3);
    s_pal = !(regions & 5) && (regions & 10);
    s_rom_words = (uint32_t)(size / 2);
    s_rom = malloc(size + 2);
    if (!s_rom) {
        free(own);
        return ESP_ERR_NO_MEM;
    }
    for (uint32_t i = 0; i < s_rom_words; i++) s_rom[i] = (uint16_t)(rom[2 * i] << 8 | rom[2 * i + 1]);
    s_rom_crc = emu_crc32(0, rom, size);
    const bool chip = svp_wanted(rom, size);
    drive_cart_find(rom, size);
    const bool runs = drive_flash_find(rom, size, s_rom_crc, s_otp_path[0] ? s_otp_path : NULL);
    free(own);
    if (!runs) {
        s_error = "Protected version: its cartridge's .otp file is missing";
        unload();
        return ESP_ERR_NOT_SUPPORTED;
    }

    s_callbacks = (ClownMDEmu_Callbacks){
        .colour_updated = colour_updated, .scanline_rendered = scanline_rendered, .input_requested = input_requested,
        .fm_audio_to_be_generated = fm, .psg_audio_to_be_generated = psg, .pcm_audio_to_be_generated = pcm,
        .cdda_audio_to_be_generated = cdda, .cd_seeked = cd_seeked, .cd_sector_read = cd_sector_read,
        .cd_track_seeked = cd_track_seeked, .cd_audio_read = cd_audio_read, .save_file_opened_for_reading = no_file,
        .save_file_read = no_byte, .save_file_opened_for_writing = no_file, .save_file_written = no_write,
        .save_file_closed = no_close, .save_file_removed = no_file, .save_file_size_obtained = no_size };
    // Everything from the start for each game: the core keeps the last one's state across a load. No log callback:
    // its warnings, thousands a frame in some games, would be formatted for nobody
    static bool constants;
    if (!constants) ClownMDEmu_Constant_Initialise();
    constants = true;
    static ClownMDEmu_InitialConfiguration c;
    memset(&c, 0, sizeof(c));
    c.general.region = overseas ? CLOWNMDEMU_REGION_OVERSEAS : CLOWNMDEMU_REGION_DOMESTIC;
    c.general.tv_standard = s_pal ? CLOWNMDEMU_TV_STANDARD_PAL : CLOWNMDEMU_TV_STANDARD_NTSC;
    memset(&s_md, 0, sizeof(s_md));
    memset(s_md.state.external_ram.buffer, 0xFF, sizeof(s_md.state.external_ram.buffer));       // a save never written
    for (int i = 0; i < 256; i++) s_colour[i] = 0xFF000000u;
    ClownMDEmu_Initialise(&s_md, &c, &s_callbacks);
    s_mixer_on = Mixer_Initialise(&s_mixer, s_pal);
    if (!s_mixer_on) {
        unload();
        return ESP_ERR_NO_MEM;
    }
    s_sum[0] = s_sum[1] = s_summed = s_sound_n = 0;
    ClownMDEmu_SetCartridge(&s_md, s_rom, s_rom_words);
    if (chip) svp_start(s_rom, s_rom_words);    // Virtua Racing's
    ClownMDEmu_HardReset(&s_md, cc_true, cc_false);
    s_loaded = true;
    printf("drive: %s: %u bytes, %s, EEPROM %u, J-Cart %s\n", name, (unsigned)size, s_pal ? "PAL" : "NTSC",
           drive_cart ? drive_cart->bytes : 0, drive_cart && drive_cart->jcart_last ? "yes" : "no");
    return ESP_OK;
}

static const char *load_error(void) { return s_error; }

/* ---- a frame */

static void run_frame(void)
{
    Mixer_Begin(&s_mixer);
    ClownMDEmu_Iterate(&s_md);
    Mixer_End(&s_mixer, mixed, NULL);
    uint8_t *const fb = emu_framebuffer();      // the rows above and below the game's
    const int top = (EMU_SCREEN_H - s_lines) / 2;
    memset(fb, 0, (size_t)top * PITCH);
    memset(fb + (size_t)(top + s_lines) * PITCH, 0, (size_t)(EMU_SCREEN_H - top - s_lines) * PITCH);
}

static void frame6(const uint16_t pads[EMU_PADS])
{
    memcpy(s_pads, pads, sizeof(s_pads));
    run_frame();
}

static void frame(const uint8_t pads[EMU_PADS])         // not called: frame6
{
    (void)pads;
    memset(s_pads, 0, sizeof(s_pads));
    run_frame();
}

static bool pal(void) { return s_loaded && s_pal; }
static int mapper(void) { return -1; }
static int screen_width(void) { return s_width; }
static const int16_t *samples(int *n) { *n = 0; return NULL; }
static const int16_t *samples_stereo(int *n) { *n = s_sound_n; return s_sound; }

static void reset(void)                 // the console's button
{
    if (svp_on) svp_reset();
    drive_flash_reset();
    ClownMDEmu_SoftReset(&s_md, cc_true, cc_false);
    drive_flash_banked(s_md.state.cartridge_bankswitch);
}

static uint8_t *battery(size_t *len)
{
    if (s_loaded && drive_flash_on) {
        *len = sizeof(drive_flash.save);
        return drive_flash.save;
    }
    const bool there = s_loaded && ((drive_cart && drive_cart->bytes) ||
                                    (s_md.state.external_ram.size != 0 && s_md.state.external_ram.non_volatile));
    *len = there ? sizeof(s_md.state.external_ram.buffer) : 0;
    return there ? s_md.state.external_ram.buffer : NULL;
}

/* ---- save states: the core's structures as they are in memory, without the Mega-CD's two RAMs (768 KB) */

typedef struct {
    char magic[8];
    uint32_t bytes, rom_crc;            // of drive_state_t (another build's, refused), and the game's
} state_header_t;

typedef struct {
    ClownMDEmu_StateBackup core;
    ControllerManager_State pads;
    uint32_t colour[256];
} drive_state_t;

static const state_header_t *state_header(void)
{
    static state_header_t h;
    memcpy(h.magic, "METALDR1", 8);
    h.bytes = sizeof(drive_state_t);
    h.rom_crc = s_rom_crc;
    return &h;
}

typedef struct { size_t from, to; } part_t;
#define PRG offsetof(drive_state_t, core.general.mega_cd.prg_ram.buffer)
#define WORD offsetof(drive_state_t, core.general.mega_cd.word_ram.buffer)
static const part_t PARTS[] = {
    { 0, PRG },
    { PRG + sizeof(((drive_state_t *)0)->core.general.mega_cd.prg_ram.buffer), WORD },
    { WORD + sizeof(((drive_state_t *)0)->core.general.mega_cd.word_ram.buffer), sizeof(drive_state_t) } };

static int drive_state_save(const char *path)
{
    drive_state_t *const s = calloc(1, sizeof(*s));
    if (!s) return -1;
    ClownMDEmu_SaveState(&s_md, &s->core);
    s->pads = s_md.controller_manager.state;
    memcpy(s->colour, s_colour, sizeof(s->colour));
    FILE *const f = fopen(path, "wb");
    bool ok = f && fwrite(state_header(), sizeof(state_header_t), 1, f) == 1;
    for (int i = 0; i < 3 && ok; i++) ok = fwrite((char *)s + PARTS[i].from, PARTS[i].to - PARTS[i].from, 1, f) == 1;
    svp_sync();
    if (ok && svp_on) ok = fwrite(&svp, sizeof(svp), 1, f) == 1;        // Virtua Racing's states only
    if (ok && drive_flash_on) ok = fwrite(&drive_flash, sizeof(drive_flash), 1, f) == 1;
    if (f && fclose(f) != 0) ok = false;
    free(s);
    return ok ? 0 : -1;
}

static int drive_state_load(const char *path)
{
    FILE *const f = fopen(path, "rb");
    if (!f) return -1;
    drive_state_t *const s = calloc(1, sizeof(*s));
    state_header_t h;
    bool ok = s && fread(&h, sizeof(h), 1, f) == 1 && memcmp(&h, state_header(), sizeof(h)) == 0;
    for (int i = 0; i < 3 && ok; i++) ok = fread((char *)s + PARTS[i].from, PARTS[i].to - PARTS[i].from, 1, f) == 1;
    static svp_state_t chip;
    if (ok && svp_on) ok = fread(&chip, sizeof(chip), 1, f) == 1;
    static drive_flash_t flash;
    if (ok && drive_flash_on) ok = fread(&flash, sizeof(flash), 1, f) == 1;
    fclose(f);
    if (ok) {
        if (svp_on) {
            svp_sync();
            svp = chip;
            svp_loaded();
        }
        ClownMDEmu_LoadState(&s_md, &s->core);
        if (drive_flash_on) drive_flash = flash;
        drive_flash_banked(s_md.state.cartridge_bankswitch);
        s_md.controller_manager.state = s->pads;
        memcpy(s_colour, s->colour, sizeof(s_colour));
    }
    free(s);
    return ok ? 0 : -1;
}

static void stat(char *out, size_t n)
{
    snprintf(out, n, "md_region %s md_width %d md_lines %d md_rom %lu md_eeprom %u md_jcart %d md_sram %lu"
             " md_pad_bits 0x%03x,0x%03x,0x%03x,0x%03x", s_pal ? "pal" : "ntsc", s_width, s_lines,
             (unsigned long)s_rom_words * 2, drive_cart ? drive_cart->bytes : 0,
             drive_cart && drive_cart->jcart_last, (unsigned long)s_md.state.external_ram.size, s_pads[0], s_pads[1],
             s_pads[2], s_pads[3]);
}

// The game list's release: the header's regions and which console it runs as
static bool release(const char *path, char tag[8], char info[64], bool *marked)
{
    FILE *const f = fopen(path, "rb");
    if (!f) return false;
    static uint8_t buf[512 + 0x4000];
    const size_t n = fread(buf, 1, sizeof(buf), f);
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fclose(f);
    if (n < 0x200) return false;
    const bool smd = n == sizeof(buf) && interleaved(buf, (size_t)size);
    uint8_t field[4];
    for (unsigned i = 0; i < 4; i++) {
        const unsigned o = 0x1F0 + i;
        field[i] = buf[smd ? 512 + (o % 2 ? o / 2 : 0x2000 + o / 2) : o];
    }
    const int c = header_regions(field);
    const bool usa = (c & 4) || !(c & 11), japan = !usa && (c & 3);
    *marked = !usa && !(c & 1);
    snprintf(tag, 8, "%s", usa ? "USA" : japan ? "JPN" : "EUR");
    char regions[8] = "";
    if (c & 1) strcat(regions, "J ");
    if (c & 4) strcat(regions, "U ");
    if (c & 8) strcat(regions, "E ");
    if (regions[0]) regions[strlen(regions) - 1] = 0;
    snprintf(info, 64, "header %s, runs as %s, %d Hz", regions[0] ? regions : "?", usa ? "USA" : japan ? "Japan" : "Europe",
             *marked ? 50 : 60);
    return true;
}

// The platform's byte colours: not used by a 32-bit frame
static const char *palette_label(int p) { (void)p; return "RGB"; }
static uint32_t color_rgb(uint8_t v, int p) { (void)v; (void)p; return 0; }
static cvbsfb_yuv_t color(uint8_t v, int p) { (void)v; (void)p; return (cvbsfb_yuv_t){0, 0, 0}; }

const emu_machine_t DRIVE_MACHINE = {
    .id = "metaldrive", .title = "METALDRIVE", .dir = "MD", .exts = EXTS, .ui = &emu_outer_ui, .outer = &drive_outer,
    .pitch = PITCH, .palettes = 1, .palette_label = palette_label, .color = color, .color_rgb = color_rgb,
    .load = load, .load_path = load_path, .load_error = load_error, .unload = unload, .pal = pal, .mapper = mapper, .frame = frame, .frame6 = frame6,
    .samples = samples, .samples_stereo = samples_stereo, .reset = reset, .battery = battery,
    .state_save = drive_state_save, .state_load = drive_state_load, .screen_width = screen_width, .stat = stat,
    .rgb32 = true, .tv_width = true, .release = release,
};
