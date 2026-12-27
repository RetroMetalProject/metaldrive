/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 David Crespo Tascón */
/*
 * MetalDrive's outer screen (emu_outer.h). Its keys as the guide's CONTROLS.
 */
#include "emu_outer.h"
#include "../version.h"

static const char *const s_Exts[] = {".md", ".bin", ".gen", ".smd", 0};

static const emu_control_t s_Keyboard[] = {
	{"Arrows", "the d-pad"}, {"Z, X, C", "A, B, C"}, {"A, S, D", "X, Y, Z"}, {"Tab", "MODE"}, {"Enter", "START"},
	{"Esc, F12", "this menu"}, {"Esc held 2 s", "the launcher"}, {"F11", "the OSD"}, {0, 0}};
static const emu_control_t s_Pads[] = {
	{"D-pad, left stick", "the d-pad"}, {"West, South, East", "A, B, C"}, {"LB, North, RB", "X, Y, Z"},
	{"Select", "MODE"}, {"Start", "START"}, {"Third, fourth pad", "the J-Cart's ports"}, {"Home", "this menu"}, {"Select + Start held", "the launcher"}, {0, 0}};
static const emu_control_t s_Boot[] = {{"C, H, A", "composite, HDMI, auto"}, {0, 0}};
static const emu_controls_page_t s_Controls[] = {{"KEYBOARD", s_Keyboard}, {"PADS", s_Pads}, {"AT BOOT (TAP)", s_Boot}};

const emu_outer_t drive_outer = {
	"METALDRIVE",
	{RMLOOK_DECO_VERTICAL, 2, {RMLOOK_RGB (0xFF, 0x00, 0x00), RMLOOK_RGB (0x19, 0x93, 0x32)}},	/* the Japanese logo's red and green */
	1, {{"GAMES", s_Exts, "MD", "No games here."}},
	{"The Sega Mega Drive for the Raspberry Pi",
	 "Built on Circle (Rene Stange) and circle-stdlib (Stephan M\xFChlstrasser); clownmdemu (Clownacy). The SVP from "
	 "MAME's (Pierpaolo Prazzoli, Grazvydas Ignotas, Fabio Priuli). The cartridges' EEPROM table from BlastEm's (Michael Pavone).",
	 "Put your games in the MD/ folder. Not affiliated with Sega.", 0},
	3, s_Controls,
	"MetalDrive", METALDRIVE_VERSION, "https://github.com/RetroMetalProject/metaldrive", 0,
	".ds", "metaldrive-"};	/* its states and settings: MD/ may be another emulator's too */
