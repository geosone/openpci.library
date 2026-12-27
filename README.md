# openpci.library

A PCI library for AmigaOS: one interface for programs and drivers, with a back end per PCI bridge.
This is a fork of OpenPCI 2.1 by Benjamin Vernoux (see `README.openpci_V2.1` for the original description and
`openpci.library.notes` for its history), kept by the SpeedUP PPC 1200 project, an accelerator for the A1200
whose compatibility mode presents a PCI bridge of the Phase5 G-REX kind. There, `openpci.library` is the PCI
library of the card; the card's `cybpci.library` is only a layer that translates the Phase5 calls into it.

## What the fork adds

- A build for 68k AmigaOS with m68k-amigaos-gcc through CMake (`CMakeLists.txt`). The library is built without
  C library and start-up code, so it can be started from a ROM as well as from `LIBS:`.
- `GrexOpenPci/`: a back end that drives a bridge of the G-REX kind itself - bus scan, sizing, address
  hand-out, expansion board entries (see `GrexOpenPci/README.md`).
- `gcc-include/`: call headers for GCC (`proto/openpci.h`, `inline/openpci.h`), generated from
  `fd/openpci_lib.fd`.
- The three `OpenPciInfo` tools build with GCC.
- Fix: `pci_find_device` / `pci_find_class` continue behind the device the caller passes.

The published source had only the Prometheus back end; it is untouched and still builds only with SAS/C
(`smakefile`). The MorphOS `makefile` is untouched too.

## Build

    cmake -S . -B build
    cmake --build build

Needs m68k-amigaos-gcc (default place `/opt/amiga/bin`, else `-DM68K_BIN=<directory>`). Results in `build/out`
(`-DOPENPCI_OUT=<directory>` for another place): `openpci.library`, `OpenPciInfo`, `OpenPciInfoHexDump`,
`OpenPciInfoObtain`. `-DOPENPCI_TOOLS=OFF` leaves the tools out. The directory can also be taken into another
CMake project with `add_subdirectory()`.

## Using it

Programs include `libraries/openpci.h` and `proto/openpci.h` (with GCC: add `gcc-include` to the include path),
open `openpci.library` version 2 and walk the devices with `pci_find_device` / `pci_find_class`. The 28
functions are listed in `fd/openpci_lib.fd`.

## State

Runs in an emulator (FS-UAE with a model of the card): device list, configuration reads and writes, bus master
switch, obtain / release. Not tried: real hardware, I/O space access, interrupt servers, DMA memory hand-out.
Known and left alone: `FreePciDevStruct` in the frame touches a list element after freeing it.

## Licence

LGPL-2.1 as upstream (`LICENSE`); the files added by the SpeedUP PPC 1200 project are LGPL-2.1-only.
