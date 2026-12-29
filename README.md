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
- `tools/lspci.c`: `lspci`, a device list in the manner of the pciutils program (below).
- `tools/pciscan.c`: `PCIScan`, the same devices as one block each, in the layout the scan tool of the
  Phase5 G-REX prints (written anew on top of this library). No arguments; return codes 0, 5 (no bus), 20.
- `cybpci/`: `cybpci.library`, the interface of the Phase5 G-REX PCI library (version 2.2) as a layer that
  translates its calls into this library - for software written for the G-REX. Nothing of the Phase5
  library is in it.
- Fix: `pci_find_device` / `pci_find_class` continue behind the device the caller passes.

The published source had only the Prometheus back end; it is untouched and still builds only with SAS/C
(`smakefile`). The MorphOS `makefile` is untouched too.

## Build

    cmake -S . -B build
    cmake --build build

Needs m68k-amigaos-gcc (default place `/opt/amiga/bin`, else `-DM68K_BIN=<directory>`). Results in `build/out`
(`-DOPENPCI_OUT=<directory>` for another place): `openpci.library`, `OpenPciInfo`, `OpenPciInfoHexDump`,
`OpenPciInfoObtain`, `lspci`, `PCIScan`, `cybpci.library`. `-DOPENPCI_TOOLS=OFF` leaves the tools out,
`-DOPENPCI_CYBPCI=OFF` the second library. The directory can also be taken into another
CMake project with `add_subdirectory()`.

## Using it

Programs include `libraries/openpci.h` and `proto/openpci.h` (with GCC: add `gcc-include` to the include path),
open `openpci.library` version 2 and walk the devices with `pci_find_device` / `pci_find_class`. The 28
functions are listed in `fd/openpci_lib.fd`.

## lspci

    lspci [VERBOSE] [HEX] [NUMERIC] [MACHINE] [VENDOR <hex>] [DEVICE <hex>] [IDS <file>] [TO <file>] [QUIET]

Without arguments: one line per device with position, kind, maker, name, numbers and revision. `VERBOSE` adds
subsystem, command and status bits, interrupt, address ranges, expansion ROM and the capability list; `HEX`
the 256 bytes of the configuration space; `NUMERIC` prints numbers only; `MACHINE` one line of quoted
numbers per device for scripts. `VENDOR` / `DEVICE` limit the list, and the return code tells a script
whether such a device is there (0 yes, 5 no; `QUIET` prints nothing). Names come from a file in the form of
the pciutils `pci.ids` list (`IDS <file>`, default `DEVS:pci.ids`; not part of this repository), else from a
short built-in list. `TO` writes to a file. Return codes: 0, 5 (no such device / no bus), 10 (arguments,
file), 20 (no library).

Limits from the library: one bus; registers 0 to FF hex only, so the extended capabilities of PCI Express
devices cannot be read.

## State

Runs in an emulator (FS-UAE with a model of the card): device list, configuration reads and writes, bus master
switch, obtain / release; `lspci` in all its forms (the model's devices have no capability list, so that
part of `VERBOSE` has only been run on "none"). `PCIScan` shows the same slots, command values, addresses and sizes
as the G-REX tool run on the same model through `cybpci.library`. Not tried: real hardware, I/O space access, interrupt servers, DMA memory hand-out.
Known and left alone: `FreePciDevStruct` in the frame touches a list element after freeing it.

## Licence

LGPL-2.1 as upstream (`LICENSE`); the files added by the SpeedUP PPC 1200 project are LGPL-2.1-only.
