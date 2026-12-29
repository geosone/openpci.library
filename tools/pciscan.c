/* SPDX-License-Identifier: LGPL-2.1-only
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 *
 * PCIScan - the PCI devices that openpci.library knows, one block per device, in the layout that the scan
 * tool of the Phase5 G-REX prints (bus, slot and function; maker and device; class, subclass and
 * programming interface; the command register with its switched-on parts; the address ranges). Written
 * anew on top of openpci.library; nothing of that tool is in here.
 *
 *   PCIScan        no arguments
 *
 * Return codes: 0 ok, 5 no PCI bus, 20 no library.
 */
#include <exec/types.h>
#include <exec/libraries.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <libraries/openpci.h>
#include <proto/openpci.h>
#include <stdio.h>
#include "pcinames.h"

const char version[] __attribute__((used)) = "$VER: PCIScan 1.0 (29.12.2026) SpeedUP PPC 1200 project";

struct Library *OpenPciBase;

static const char *bus_name(ULONG kind)
{
    if (kind & MediatorA1200Bus) return "Mediator A1200";
    if (kind & MediatorZ4Bus) return "Mediator Z4";
    if (kind & PrometheusBus) return "Prometheus";
    if (kind & GrexA1200Bus) return "G-REX A1200";
    if (kind & GrexA4000Bus) return "G-REX A4000";
    if (kind & PegasosBus) return "Pegasos";
    if (kind & PowerPciBus) return "PowerPCI";
    return "";
}

int main(void)
{
    static const char line[] = "------------------------------------------------------\n";
    struct pci_dev *dev = NULL;
    ULONG kind;
    int k;

    OpenPciBase = OpenLibrary((STRPTR)"openpci.library", MIN_OPENPCI_VERSION);
    if (!OpenPciBase) {
        printf("PCIScan: openpci.library version %d or newer does not open\n", MIN_OPENPCI_VERSION);
        return RETURN_FAIL;
    }
    printf("openpci.library %d.%d\n", OpenPciBase->lib_Version, OpenPciBase->lib_Revision);
    kind = pci_bus();
    if (!kind) {
        printf("No PCI bus found\n");
        CloseLibrary(OpenPciBase);
        return RETURN_WARN;
    }
    while ((dev = pci_find_device(0xffff, 0xffff, dev))) {
        const char *vendor_name, *device_name;
        UBYTE base = dev->devclass >> 16, sub = dev->devclass >> 8, interface = dev->devclass;
        UWORD command = pci_read_config_word(PCI_COMMAND, dev);

        built_in_names(dev->vendor, dev->device, &vendor_name, &device_name);
        printf(line);
        printf("Device 0x%08lX\n", (ULONG)dev);
        printf("Bus %u <%s> Slot %u Function %u\n", dev->bus ? dev->bus->number : 0, bus_name(kind),
               (unsigned)PCI_SLOT(dev->devfn), (unsigned)PCI_FUNC(dev->devfn));
        printf(" Vendor 0x%X <%s> Device 0x%X <%s>\n", (unsigned)dev->vendor, vendor_name, (unsigned)dev->device, device_name);
        printf("  Class 0x%X <%s>\n", (unsigned)base, base_class_name(base));
        printf("  SubClass 0x%X <%s>\n", (unsigned)sub, sub_class_name(base, sub));
        printf("  ProgInterface 0x%X\n", (unsigned)interface);
        printf("  Command 0x%X\n", (unsigned)command);
        if (command & PCI_COMMAND_IO)
            printf("   -> I/O Access\n");
        if (command & PCI_COMMAND_MEMORY)
            printf("   -> Memory Access\n");
        if (command & PCI_COMMAND_MASTER)
            printf("   -> Bus Mastering\n");
        for (k = 0; k < 6; k++) {
            ULONG size = dev->base_size[k];

            if (!dev->base_address[k] && !size)
                continue;
            /* the size comes as the register's size mask (bit 0 set: I/O) */
            size = (size & 1) ? ~(size & ~3UL) + 1 : ~(size & ~15UL) + 1;
            printf("  Base %d: Address 0x%lX Size 0x%lX\n", k, dev->base_address[k], size);
        }
        if (dev->rom_address || dev->rom_size)
            printf("  ROM: Address 0x%lX Size 0x%lX\n", dev->rom_address, dev->rom_size);
    }
    CloseLibrary(OpenPciBase);
    return RETURN_OK;
}
