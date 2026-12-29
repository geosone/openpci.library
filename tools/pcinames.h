/* SPDX-License-Identifier: LGPL-2.1-only
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 *
 * Names for the tools: a short list of makers and devices (used when no pci.ids file is there) and the
 * names of the device classes.
 */
#ifndef PCINAMES_H
#define PCINAMES_H

#include <exec/types.h>

static const struct { UWORD vendor, device; const char *vendor_name, *device_name; } built_in[] = {
    { 0x126f, 0x0750, "Silicon Motion", "SM750" },
    { 0x126f, 0x0501, "Silicon Motion", "SM501" },
    { 0x197b, 0x0582, "JMicron", "JMB582 SATA controller" },
    { 0x197b, 0x0585, "JMicron", "JMB585 SATA controller" },
    { 0x9710, 0x9990, "MosChip / ASIX", "MCS9990 USB controller" },
    { 0x10ec, 0x8168, "Realtek", "RTL8111/8168 Gigabit Ethernet" },
    { 0x10ec, 0x8139, "Realtek", "RTL8139 Fast Ethernet" },
    { 0x10ec, 0x8029, "Realtek", "RTL8029 Ethernet" },
    { 0x12d8, 0x2304, "Pericom / Diodes", "PI7C9X2G304 PCI Express switch" },
    { 0x12d8, 0x400a, "Pericom / Diodes", "PI7C9X440SL USB bridge" },
    { 0x12d8, 0x400e, "Pericom / Diodes", "PI7C9X440SL USB OHCI controller" },
    { 0x12d8, 0x400f, "Pericom / Diodes", "PI7C9X440SL USB EHCI controller" },
    { 0x121a, 0x0005, "3dfx", "Voodoo 3" },
    { 0x121a, 0x0009, "3dfx", "Voodoo 4 / 5" },
    { 0x5333, 0x8a01, "S3", "ViRGE/DX or /GX" },
    { 0x3d3d, 0x000a, "3Dlabs", "Permedia 2" },
    { 0x104c, 0x3d07, "Texas Instruments", "TVP4020 Permedia 2" },
    { 0x1102, 0x0002, "Creative Labs", "SB Live! EMU10k1" },
    { 0x1033, 0x0035, "NEC", "USB OHCI controller" },
    { 0x1033, 0x00e0, "NEC", "USB EHCI controller" },
    { 0x1106, 0x3038, "VIA", "USB UHCI controller" },
    { 0x1106, 0x3104, "VIA", "USB EHCI controller" },
};

static const struct { UBYTE base, sub; const char *name; } classes[] = {
    { 0x00, 0x00, "Device from before the class code" }, { 0x00, 0x01, "VGA compatible device (old)" },
    { 0x01, 0x00, "SCSI controller" }, { 0x01, 0x01, "IDE controller" }, { 0x01, 0x04, "RAID controller" },
    { 0x01, 0x05, "ATA controller" }, { 0x01, 0x06, "SATA controller" }, { 0x01, 0x08, "NVM controller" },
    { 0x01, 0xff, "Mass storage controller" },
    { 0x02, 0x00, "Ethernet controller" }, { 0x02, 0xff, "Network controller" },
    { 0x03, 0x00, "VGA compatible controller" }, { 0x03, 0x02, "3D controller" }, { 0x03, 0xff, "Display controller" },
    { 0x04, 0x00, "Video device" }, { 0x04, 0x01, "Audio device" }, { 0x04, 0x03, "Audio device (HDA)" },
    { 0x04, 0xff, "Multimedia device" },
    { 0x05, 0xff, "Memory controller" },
    { 0x06, 0x00, "Host bridge" }, { 0x06, 0x01, "ISA bridge" }, { 0x06, 0x04, "PCI bridge" },
    { 0x06, 0x07, "CardBus bridge" }, { 0x06, 0xff, "Bridge" },
    { 0x07, 0x00, "Serial controller" }, { 0x07, 0x01, "Parallel controller" }, { 0x07, 0xff, "Communication controller" },
    { 0x08, 0xff, "System peripheral" }, { 0x09, 0xff, "Input device" }, { 0x0a, 0xff, "Docking station" },
    { 0x0b, 0xff, "Processor" },
    { 0x0c, 0x00, "FireWire controller" }, { 0x0c, 0x03, "USB controller" }, { 0x0c, 0x05, "SMBus controller" },
    { 0x0c, 0xff, "Serial bus controller" },
    { 0x0d, 0xff, "Wireless controller" }, { 0x0e, 0xff, "Intelligent I/O controller" },
    { 0x0f, 0xff, "Satellite communication controller" }, { 0x10, 0xff, "Encryption controller" },
    { 0x11, 0xff, "Signal processing controller" },
};

static inline const char *class_name(ULONG devclass)
{
    UBYTE base = devclass >> 16, sub = devclass >> 8;
    const char *general = "Unknown kind of device";
    unsigned i;

    for (i = 0; i < sizeof classes / sizeof classes[0]; i++) {
        if (classes[i].base != base)
            continue;
        if (classes[i].sub == sub)
            return classes[i].name;
        if (classes[i].sub == 0xff)
            general = classes[i].name;
    }
    return general;
}

static inline const char *base_class_name(UBYTE base)
{
    static const char *const names[] = { "Old device", "Mass storage controller", "Network controller",
        "Display controller", "Multimedia device", "Memory controller", "Bridge", "Communication controller",
        "System peripheral", "Input device", "Docking station", "Processor", "Serial bus controller",
        "Wireless controller", "Intelligent I/O controller", "Satellite communication controller",
        "Encryption controller", "Signal processing controller" };

    return base < sizeof names / sizeof names[0] ? names[base] : "";
}

/* the name of base class and subclass together, or an empty text when the pair is not in the list */
static inline const char *sub_class_name(UBYTE base, UBYTE sub)
{
    unsigned i;

    for (i = 0; i < sizeof classes / sizeof classes[0]; i++)
        if (classes[i].base == base && classes[i].sub == sub)
            return classes[i].name;
    return "";
}

static inline void built_in_names(UWORD vendor, UWORD device, const char **vendor_name, const char **device_name)
{
    unsigned k;

    *vendor_name = *device_name = "";
    for (k = 0; k < sizeof built_in / sizeof built_in[0]; k++)
        if (built_in[k].vendor == vendor) {
            *vendor_name = built_in[k].vendor_name;
            if (built_in[k].device == device)
                *device_name = built_in[k].device_name;
        }
}

#endif
