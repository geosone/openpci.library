/* SPDX-License-Identifier: LGPL-2.1-only
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 *
 * lspci - lists the PCI devices that openpci.library knows.
 *
 *   lspci [VERBOSE] [HEX] [NUMERIC] [MACHINE] [VENDOR <hex>] [DEVICE <hex>] [IDS <file>] [TO <file>] [QUIET]
 *
 *   (nothing)  one line per device: position, kind, maker and name, revision
 *   VERBOSE    adds subsystem, command and status bits, interrupt, address ranges, expansion ROM and the
 *              list of capabilities with what is decoded of them
 *   HEX        adds the 256 bytes of the configuration space
 *   NUMERIC    numbers instead of names
 *   MACHINE    one line per device for scripts: position and quoted fields, numbers only
 *              position "class" "vendor" "device" "revision" "subsystem vendor" "subsystem"
 *   VENDOR, DEVICE   only devices with this maker / device number (hexadecimal). The return code says
 *              whether one was found: 0 yes, 5 no - a test for scripts (with QUIET nothing is printed)
 *   IDS        file with the names, in the form of the pci.ids list of the pciutils project
 *              (default DEVS:pci.ids). Without such a file a short built-in list is used.
 *   TO         write to this file instead of the window
 *
 * Return codes: 0 ok, 5 no device matches / no PCI bus, 10 wrong arguments or file trouble, 20 no library.
 *
 * Limits that come from openpci.library 2.x: one bus (the bus number is taken from the device's bus record
 * when the library fills it in, else 0); registers 0 to FF hex only, so the extended capabilities of PCI
 * Express devices (from register 100 hex on) cannot be read and are reported as such.
 */
#include <exec/types.h>
#include <exec/libraries.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <libraries/openpci.h>
#include <proto/openpci.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char version[] __attribute__((used)) = "$VER: lspci 1.0 (29.12.2026) SpeedUP PPC 1200 project";

struct Library *OpenPciBase;
static FILE *out;       /* the window or the file given with TO */

#define MAX_DEVICES 64
#define NAME_LENGTH 64

struct found {
    struct pci_dev *dev;
    UWORD vendor, device;
    char vendor_name[NAME_LENGTH], device_name[NAME_LENGTH];
};

static struct found list[MAX_DEVICES];
static int count;

/* ---- names ---- */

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

static const char *class_name(ULONG devclass)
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

static void copy_name(char *to, const char *from)
{
    size_t n = strlen(from);

    while (n && (from[n - 1] == '\n' || from[n - 1] == '\r' || from[n - 1] == ' '))
        n--;
    if (n >= NAME_LENGTH)
        n = NAME_LENGTH - 1;
    memcpy(to, from, n);
    to[n] = 0;
}

static int hex4(const char *s, UWORD *value)
{
    ULONG v = 0;
    int i;

    for (i = 0; i < 4; i++) {
        char c = s[i];
        if (c >= '0' && c <= '9') v = v * 16 + c - '0';
        else if (c >= 'a' && c <= 'f') v = v * 16 + c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = v * 16 + c - 'A' + 10;
        else return 0;
    }
    *value = v;
    return 1;
}

/* One pass over the list file: a line "vvvv  name" opens a maker, "<tab>dddd  name" names one of its devices. */
static void names_from_file(const char *path)
{
    static char line[256];
    FILE *f = fopen(path, "r");
    UWORD vendor = 0, id;
    int have_vendor = 0, i;

    if (!f)
        return;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r')
            continue;
        if (line[0] == 'C' && line[1] == ' ')               /* the class part follows the makers: done */
            break;
        if (line[0] != '\t') {
            have_vendor = hex4(line, &vendor) && (line[4] == ' ' || line[4] == '\t');
            if (!have_vendor)
                continue;
            for (i = 0; i < count; i++)
                if (list[i].vendor == vendor)
                    copy_name(list[i].vendor_name, line + 4 + strspn(line + 4, " \t"));
        } else if (have_vendor && line[1] != '\t' && hex4(line + 1, &id)) {
            for (i = 0; i < count; i++)
                if (list[i].vendor == vendor && list[i].device == id)
                    copy_name(list[i].device_name, line + 5 + strspn(line + 5, " \t"));
        }
    }
    fclose(f);
}

static void names_built_in(void)
{
    unsigned k;
    int i;

    for (i = 0; i < count; i++)
        for (k = 0; k < sizeof built_in / sizeof built_in[0]; k++)
            if (built_in[k].vendor == list[i].vendor) {
                if (!list[i].vendor_name[0])
                    copy_name(list[i].vendor_name, built_in[k].vendor_name);
                if (built_in[k].device == list[i].device && !list[i].device_name[0])
                    copy_name(list[i].device_name, built_in[k].device_name);
            }
}

/* ---- output ---- */

static unsigned bus_of(struct pci_dev *dev)
{
    return dev->bus ? dev->bus->number : 0;
}

static void position(struct pci_dev *dev)
{
    fprintf(out, "%02x:%02x.%x", bus_of(dev), (unsigned)PCI_SLOT(dev->devfn), (unsigned)PCI_FUNC(dev->devfn));
}

static void flags(const char *title, ULONG value, const char *const *names, int bits)
{
    int i, any = 0;

    fprintf(out, "\t%s:", title);
    for (i = 0; i < bits; i++)
        if (names[i] && (value & (1UL << i))) {
            fprintf(out, " %s", names[i]);
            any = 1;
        }
    fprintf(out, any ? "\n" : " -\n");
}

static const char *capability_name(UBYTE id)
{
    switch (id) {
    case 0x01: return "Power management";
    case 0x02: return "AGP";
    case 0x03: return "Vital product data";
    case 0x04: return "Slot identification";
    case 0x05: return "MSI";
    case 0x06: return "CompactPCI hot swap";
    case 0x07: return "PCI-X";
    case 0x08: return "HyperTransport";
    case 0x09: return "Vendor specific";
    case 0x0a: return "Debug port";
    case 0x0c: return "Hot plug";
    case 0x0d: return "Bridge subsystem id";
    case 0x0e: return "AGP 8x";
    case 0x10: return "PCI Express";
    case 0x11: return "MSI-X";
    case 0x12: return "SATA";
    case 0x13: return "Advanced features";
    default:   return "Unknown";
    }
}

static void capabilities(struct pci_dev *dev)
{
    static const char *const kinds[16] = { "endpoint", "legacy endpoint", 0, 0, "root port", "upstream port of a switch",
        "downstream port of a switch", "PCI Express to PCI bridge", "PCI to PCI Express bridge",
        "root complex integrated endpoint", "root complex event collector" };
    UBYTE seen[256 / 8];
    UBYTE at;
    int steps = 0, express = 0;

    if (!(pci_read_config_word(PCI_STATUS, dev) & 0x0010)) {
        fprintf(out, "\tCapabilities: none\n");
        return;
    }
    memset(seen, 0, sizeof seen);
    at = pci_read_config_byte((dev->hdr_type & 0x7f) == 2 ? 0x14 : 0x34, dev) & 0xfc;
    while (at >= 0x40 && steps++ < 48 && !(seen[at >> 3] & (1 << (at & 7)))) {
        UBYTE id = pci_read_config_byte(at, dev);
        UWORD w = pci_read_config_word(at + 2, dev);

        seen[at >> 3] |= 1 << (at & 7);
        if (id == 0xff)
            break;
        fprintf(out, "\tCapability at %02x: %s (%02x)", (unsigned)at, capability_name(id), (unsigned)id);
        switch (id) {
        case 0x01:
            fprintf(out, ", version %u, state D%u", w & 7, pci_read_config_word(at + 4, dev) & 3);
            break;
        case 0x05:
            fprintf(out, ", %s, %u of %u messages, %s addresses", (w & 1) ? "on" : "off", 1u << ((w >> 4) & 7),
                   1u << ((w >> 1) & 7), (w & 0x80) ? "64-bit" : "32-bit");
            break;
        case 0x10: {
            ULONG link = pci_read_config_long(at + 0x0c, dev);
            UWORD status = pci_read_config_word(at + 0x12, dev);
            const char *kind = kinds[(w >> 4) & 15];

            express = 1;
            fprintf(out, ", version %u, %s", w & 15, kind ? kind : "unknown kind");
            fprintf(out, "\n\t\tlink can do: speed code %lu, %lu lane(s); link now: speed code %u, %u lane(s)",
                   link & 15, (link >> 4) & 63, status & 15, (status >> 4) & 63);
            break;
        }
        case 0x11:
            fprintf(out, ", %s, %u table entries", (w & 0x8000) ? "on" : "off", (w & 0x7ff) + 1);
            break;
        }
        fprintf(out, "\n");
        at = pci_read_config_byte(at + 1, dev) & 0xfc;
    }
    if (express)
        fprintf(out, "\tExtended capabilities (register 100 and up): not reachable through openpci.library\n");
}

static void verbose(struct pci_dev *dev)
{
    static const char *const command_bits[16] = { "I/O", "memory", "bus master", "special cycles", "write+invalidate",
        "palette snoop", "parity", "stepping", "SERR", "fast back-to-back", "interrupt off" };
    static const char *const status_bits[16] = { 0, 0, 0, "interrupt pending", "capability list", "66 MHz", 0,
        "fast back-to-back", "data parity error", 0, 0, "target abort signalled", "target abort received",
        "master abort received", "system error signalled", "parity error detected" };
    UBYTE header = dev->hdr_type & 0x7f, pin;
    int k;

    if (header == 0)
        fprintf(out, "\tSubsystem: %04x:%04x\n", (unsigned)pci_read_config_word(PCI_SUBSYSTEM_VENDOR_ID, dev),
               (unsigned)pci_read_config_word(PCI_SUBSYSTEM_ID, dev));
    fprintf(out, "\tHeader: %s\n", header == 0 ? "device" : header == 1 ? "PCI bridge" : header == 2 ? "CardBus bridge" : "unknown");
    if (header == 1)
        fprintf(out, "\tBuses: primary %02x, secondary %02x, subordinate %02x\n", (unsigned)pci_read_config_byte(0x18, dev),
               (unsigned)pci_read_config_byte(0x19, dev), (unsigned)pci_read_config_byte(0x1a, dev));
    flags("Command", pci_read_config_word(PCI_COMMAND, dev), command_bits, 16);
    flags("Status", pci_read_config_word(PCI_STATUS, dev), status_bits, 16);
    pin = pci_read_config_byte(PCI_INTERRUPT_PIN, dev);
    if (pin >= 1 && pin <= 4)
        fprintf(out, "\tInterrupt: pin %c, line %u\n", 'A' + pin - 1, (unsigned)pci_read_config_byte(PCI_INTERRUPT_LINE, dev));
    else
        fprintf(out, "\tInterrupt: none\n");
    for (k = 0; k < 6; k++) {
        ULONG size = dev->base_size[k];

        if (!dev->base_address[k] && !size)
            continue;
        /* the size comes as the register's size mask (bit 0 set: I/O) */
        if (size & 1)
            fprintf(out, "\tRange %d: I/O at %08lx, size %lu\n", k, dev->base_address[k], ~(size & ~3UL) + 1);
        else
            fprintf(out, "\tRange %d: memory at %08lx, size %lu\n", k, dev->base_address[k], ~(size & ~15UL) + 1);
    }
    if (dev->rom_address || dev->rom_size)
        fprintf(out, "\tExpansion ROM at %08lx, size %lu\n", dev->rom_address, dev->rom_size);
    capabilities(dev);
}

static void hex_dump(struct pci_dev *dev)
{
    int i;

    for (i = 0; i < 256; i++) {
        if (!(i & 15))
            fprintf(out, "%02x:", i);
        fprintf(out, " %02x", (unsigned)pci_read_config_byte(i, dev));
        if ((i & 15) == 15)
            fprintf(out, "\n");
    }
}

static int number(const char *text, UWORD *value)
{
    char *end;
    unsigned long v;

    if (text[0] == '$')
        text++;
    else if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
        text += 2;
    v = strtoul(text, &end, 16);
    if (end == text || *end || v > 0xffff)
        return 0;
    *value = v;
    return 1;
}

int main(void)
{
    enum { A_VERBOSE, A_HEX, A_NUMERIC, A_MACHINE, A_VENDOR, A_DEVICE, A_IDS, A_TO, A_QUIET, A_COUNT };
    LONG arg[A_COUNT] = { 0 };
    struct RDArgs *rd;
    struct pci_dev *dev = NULL;
    UWORD want_vendor = 0xffff, want_device = 0xffff;
    int rc = RETURN_OK, i;

    out = stdout;
    rd = ReadArgs((STRPTR)"VERBOSE/S,HEX/S,NUMERIC/S,MACHINE/S,VENDOR/K,DEVICE/K,IDS/K,TO/K,QUIET/S", arg, NULL);
    if (!rd) {
        PrintFault(IoErr(), (STRPTR)"lspci");
        return RETURN_ERROR;
    }
    if ((arg[A_VENDOR] && !number((char *)arg[A_VENDOR], &want_vendor)) ||
        (arg[A_DEVICE] && !number((char *)arg[A_DEVICE], &want_device))) {
        printf("lspci: VENDOR and DEVICE take a hexadecimal number of up to four digits\n");
        FreeArgs(rd);
        return RETURN_ERROR;
    }
    if (arg[A_TO] && !(out = fopen((char *)arg[A_TO], "w"))) {
        printf("lspci: cannot write %s\n", (char *)arg[A_TO]);
        FreeArgs(rd);
        return RETURN_ERROR;
    }
    OpenPciBase = OpenLibrary((STRPTR)"openpci.library", MIN_OPENPCI_VERSION);
    if (!OpenPciBase) {
        if (!arg[A_QUIET])
            printf("lspci: openpci.library version %d or newer does not open\n", MIN_OPENPCI_VERSION);
        if (out != stdout)
            fclose(out);
        FreeArgs(rd);
        return RETURN_FAIL;
    }
    if (!pci_bus()) {
        if (!arg[A_QUIET])
            printf("lspci: openpci.library found no PCI bus\n");
        rc = RETURN_WARN;
    } else {
        while (count < MAX_DEVICES && (dev = pci_find_device(0xffff, 0xffff, dev))) {
            if ((want_vendor != 0xffff && dev->vendor != want_vendor) ||
                (want_device != 0xffff && dev->device != want_device))
                continue;
            list[count].dev = dev;
            list[count].vendor = dev->vendor;
            list[count].device = dev->device;
            count++;
        }
        if (!count)
            rc = RETURN_WARN;
    }
    if (!arg[A_QUIET] && count) {
        if (!arg[A_NUMERIC] && !arg[A_MACHINE]) {
            names_from_file(arg[A_IDS] ? (char *)arg[A_IDS] : "DEVS:pci.ids");
            names_built_in();
        }
        for (i = 0; i < count; i++) {
            struct found *f = &list[i];
            unsigned revision = pci_read_config_byte(PCI_REVISION_ID, f->dev);
            unsigned kind = (f->dev->devclass >> 8) & 0xffff;

            position(f->dev);
            if (arg[A_MACHINE]) {
                unsigned sv = 0, sd = 0;

                if ((f->dev->hdr_type & 0x7f) == 0) {
                    sv = pci_read_config_word(PCI_SUBSYSTEM_VENDOR_ID, f->dev);
                    sd = pci_read_config_word(PCI_SUBSYSTEM_ID, f->dev);
                }
                fprintf(out, " \"%04x\" \"%04x\" \"%04x\" \"%02x\" \"%04x\" \"%04x\"\n", kind, (unsigned)f->vendor,
                       (unsigned)f->device, revision, sv, sd);
            } else if (arg[A_NUMERIC]) {
                fprintf(out, " %04x: %04x:%04x (rev %02x)\n", kind, (unsigned)f->vendor, (unsigned)f->device, revision);
            } else {
                fprintf(out, " %s: ", class_name(f->dev->devclass));
                if (f->vendor_name[0])
                    fprintf(out, "%s ", f->vendor_name);
                if (f->device_name[0])
                    fprintf(out, "%s", f->device_name);
                else
                    fprintf(out, "device %04x", (unsigned)f->device);
                fprintf(out, " [%04x:%04x] (rev %02x)\n", (unsigned)f->vendor, (unsigned)f->device, revision);
            }
            if (arg[A_VERBOSE] && !arg[A_MACHINE])
                verbose(f->dev);
            if (arg[A_HEX] && !arg[A_MACHINE])
                hex_dump(f->dev);
            if ((arg[A_VERBOSE] || arg[A_HEX]) && !arg[A_MACHINE] && i + 1 < count)
                fprintf(out, "\n");
        }
    }
    CloseLibrary(OpenPciBase);
    if (out != stdout && fclose(out)) {
        printf("lspci: writing %s failed\n", (char *)arg[A_TO]);
        rc = RETURN_ERROR;
    }
    FreeArgs(rd);
    return rc;
}
