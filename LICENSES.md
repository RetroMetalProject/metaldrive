# Licences

MetalDrive 0.5.0.3 beta, build 3c67d027. Everything here not listed below is MetalDrive's own: **GPL-3.0-or-later**,
Copyright (c) 2026 David Crespo Tascón (`COPYING`).

The kernels join GPL-3.0 code and clownmdemu's AGPL-3.0 code, as section 13 of both licences allows: each part keeps its own.

| Path | Licence | Notes |
|---|---|---|
| `apps/metaldrive/third_party/clownmdemu/` | AGPL-3.0-or-later (`LICENCE.txt`), Copyright (c) Clownacy | clownmdemu's core (github.com/Clownacy/clownmdemu-core, `f6af78d`), its 68000 (`libraries/clown68000/`) and its Z80 (`libraries/clownz80/`), and `mixer.h` (github.com/Clownacy/clownmdemu-frontend-common, `4309aea`); our changes marked `raspmetal:` (`NOTICE`). Not the official version. The Mega-CD's boot ROM is left out |
| `clowncommon/` in it | 0BSD-style (`licence.txt`) | Clownacy's common header, unchanged |
| `apps/metaldrive/third_party/svp/` | BSD-3-Clause (`LICENSE`), Copyright (c) Pierpaolo Prazzoli, Grazvydas Ignotas, Fabio Priuli | The SVP, Virtua Racing's chip, made in C from MAME's `src/devices/cpu/ssp1601/ssp1601.cpp` and `src/devices/bus/megadrive/svp.cpp` (github.com/mamedev/mame); our changes, under the same licence, are named at the head of `svp.c` |
| `apps/metaldrive/machine/drive_cart.c`'s table | GPL-3.0-or-later | Which cartridges have an EEPROM, and how it is wired: facts from BlastEm's `rom.db` (Michael Pavone, GPL-3.0-or-later); BlastEm's code is not used |
| `components/rmui/fonts/` | Public domain | Made by `tools/psf2c.py` from console-setup's Terminus Bold and VGA fonts ("All console fonts are public domain by nature"), and `fixed5x7.h` by `tools/pcf2c.py` from X11's font-misc-misc ("Public domain font.  Share and enjoy."), its zero our own |
| `components/rmnetui/web/*.woff2` | Public domain | The file server's page's web fonts, made from the Terminus fonts above |
| `components/rmnetui/qrcodegen.c`, `qrcodegen.h` | MIT | Project Nayuki's QR Code generator library (github.com/nayuki/QR-Code-generator, `v1.8.0`), unchanged; its notice in each file |
| `components/rmnet/rmnet.cpp`'s `brcmf_*_le` structures | ISC (Broadcom Corporation, 2012; the notice is in the file) | The Wi-Fi chip's scan results, as Circle's `driver_circle.cpp` declares them |
| `patches/circle/` | GPL-3.0-or-later | Our changes to Circle's files (`NOTICE`) |
| `third_party/circle/` | GPL-3.0-or-later | Circle (Rene Stange), github.com/rsta2/circle; its `addon/fatfs` (FatFs by ChaN) has its own BSD-style licence, and its `boot/armstub/armstub8.S` (built into `armstub8-rpi4.bin`; Raspberry Pi (Trading) Ltd and Stephen Warren, modified for Circle) BSD-3-Clause |
| `third_party/circle/addon/wlan/` | Circle's own files GPL-3.0-or-later; the Broadcom Wi-Fi driver ported from Plan 9 (`ether4330.c` and its glue) "GNU General Public License ... version 2" (`addon/wlan/Plan9License`, UC Berkeley's release of Plan 9) | Circle's Wi-Fi add-on, distributed as part of Circle |
| `third_party/circle-stdlib/` | GPL-3.0 | circle-stdlib (Stephan Mühlstrasser), github.com/smuehlst/circle-stdlib |
| `third_party/circle-newlib/` | Its files' own, mostly BSD-style (`COPYING.NEWLIB`) | newlib for Circle, github.com/smuehlst/circle-newlib |
| `third_party/hostap/` | BSD (its `COPYING`) | hostap's WPA supplicant for Circle (github.com/rsta2/hostap), for Wi-Fi |

The commits of the four third-party repositories are in `third_party.txt`; each is an unmodified fork in the
RetroMetalProject organisation.
