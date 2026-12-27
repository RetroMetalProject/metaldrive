// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 David Crespo Tascón
//
// metaldrive: the Sega Mega Drive through clownmdemu, on
// components/emu_platform. The machine is machine/drive.c.
#include <circle/startup.h>

#include "emu_platform.h"

extern "C" const emu_machine_t DRIVE_MACHINE;

int main (void)
{
	if (emu_platform_run (&DRIVE_MACHINE) == 1)
	{
		reboot ();
		return EXIT_REBOOT;
	}
	halt ();
	return EXIT_HALT;
}
