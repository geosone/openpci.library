# Back end for a PCI bridge of the Phase5 G-REX kind

Added by the SpeedUP PPC 1200 project (an accelerator for the A1200 whose compatibility mode presents such a
bridge). Licence as the library: LGPL-2.1.

Unlike the Prometheus back end, this one does not sit on another library: it drives the bridge itself
(registers at FFFE0000, configuration space at FFFC0000, I/O window at FFFA0000, memory window from 80000000).

- `pcicore.c` - bus scan, sizing of the address ranges, address hand-out (largest range first, each aligned to its
  size); freestanding C, tested on the host by the SpeedUP project (`test/test_pcicore.py` there).
- `GrexWrapper.c` - detection, set-up, the OpenPCI functions.

Who sets the bus up: if expansion board entries 8512 / 101 exist (a firmware with its own PCI library has done
it), the addresses are taken over; on the SpeedUP PPC 1200 with its own firmware the back end does the set-up and
makes those entries (only when the card's setting "PCI presentation" says it presents this bridge); otherwise no bus is reported and nothing is read at the bridge addresses.

Build: CMake, see `README.md` in the top directory (m68k-amigaos-gcc, no C library, no start-up code).
The frame needed a few changes to build with that compiler; they are marked in the sources.

State: runs in an emulator (FS-UAE with a model of the card) - device list and configuration reads, through
the card's `cybpci.library` layer and the G-REX tool `pciscan`. Not tried: a real G-REX, I/O space access,
interrupt servers, DMA memory, the Prometheus back end with this compiler (it stays SAS/C only).
