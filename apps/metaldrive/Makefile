# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 David Crespo Tascón
#
# metaldrive (METALDRIVE, the Mega Drive): build with `tools/rpi build metaldrive`. A
# standard-library kernel on components/emu_platform: clownmdemu's core (third_party/clownmdemu, compiled as one
# file with our glue, machine/drive.c) and the cartridges' EEPROM and J-Cart (machine/drive_cart.c). host/ runs the same
# machine on the PC.

COMPONENTS = rmlink rmfiles rmsettings rmapps rmui rmlook rmbrowse rminput rminputui rmvideo rmsound rmnet rmnetui emu_platform filecmd rmboot

include ../../mk/circle-stdlib.mk

DRIVEOBJS = machine/drive.o machine/drive_cart.o

OBJS	= main.o $(DRIVEOBJS) \
	  emu_kernel.o rmfan.o emu_screens.o rmui.o rmlink.o rmsettings.o rmclock.o rmnet.o udpconnection.o rmnetui.o rmnetui_pi.o rmfileserver.o qrcodegen.o rmfiles.o rmapps.o rminput.o rmpadmap.o rmvideo.o \
	  rmsound.o usbdevicefactory.o usbgamepadxboxone.o \
	  emu_outer.o rminputui.o rminputui_pi.o emu_card.o emu_files.o rmlook.o rmlookvideo.o rmbrowse.o rmimage.o rmimagedevice.o fm.o fmscreen.o fmkeys.o fmhost.o machine/drive_outer.o

C_STANDARD = -std=gnu17

$(DRIVEOBJS) $(DRIVEOBJS:.o=.d): CFLAGS += -w -DNDEBUG -Imachine -Ithird_party/clownmdemu -Ithird_party/clownmdemu/core

EXTRAINCLUDE += -I$(RASPMETAL)/components/emu_platform/compat

# rmnet and NETWORK, as the other emulators
DEFINE	+= -DEMU_RMNET
EXTRALIBS = $(CIRCLEHOME)/addon/wlan/hostap/wpa_supplicant/libwpa_supplicant.a $(CIRCLEHOME)/addon/wlan/libwlan.a \
	    $(CIRCLEHOME)/lib/sound/libsound.a

EXTRACLEAN = machine/*.o machine/*.d

include $(CIRCLEHOME)/Rules.mk
include ../../mk/circle-stdlib-end.mk

-include $(DEPS)
