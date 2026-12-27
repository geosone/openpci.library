/*
 * openpci.library back end for a PCI bridge of the Phase5 G-REX kind, driven directly.
 *
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 * SPDX-License-Identifier: LGPL-2.1-only
 *
 * The bridge: registers at FFFE0000, configuration space at FFFC0000 (a slot position is selected by one address
 * bit, the function number sits in bits 8-10, values read as numbers, bytes and words in little-endian lanes),
 * I/O window at FFFA0000, memory window from 80000000, addresses passed through unchanged. Interrupts arrive on
 * the PORTS chain (level 2), shared by all devices.
 *
 * Who sets the bus up:
 *  - Expansion board entries 8512 / 101 exist already: a firmware with its own PCI library (a real G-REX with the
 *    Phase5 cybpci.library) has scanned the bus and handed out the addresses. They are taken over as they are.
 *  - Otherwise, on the SpeedUP PPC 1200 with its own firmware (resident module "sup1200.loader" present, the card
 *    answers at its register page and its setting "PCI presentation" says "G-REX compatible" - only then the
 *    card presents this bridge): this back end does what the Phase5 library does at start - reset pulse on the PCI side, scan, address hand-out
 *    (pcicore.c), bridge set-up, and the expansion board entries by which other software finds the bridge and
 *    the ranges.
 *  - Otherwise there is no such bus: nothing is read at the bridge addresses.
 *
 * No C library calls: the library is also started from a ROM before dos.library exists.
 */
#include <exec/execbase.h>
#include <exec/memory.h>
#include <hardware/intbits.h>
#include <libraries/configvars.h>
#include <proto/exec.h>
#include <proto/expansion.h>

#include "../openpcidata.h"
#include "../openpci_protosWrapper.h"
#include "GrexWrapper.h"

extern struct OpenPciLib *OpenPciBase;

#define P5_RESET   0x00F60000UL     /* card register: bit 7 = set/clear, bit 1 = reset line of the PCI side */
#define P5_MANUFACTURER 8512
#define P5_PRODUCT_PCI  101
#define SUP_ID_REG   0xD0000000UL   /* SpeedUP PPC 1200: identification word of its register page */
#define SUP_ID       0x53555031UL
#define SUP_PCI_REG  0xD0000236UL   /* settings in use, byte 22 "PCI presentation": 0 = G-REX compatible */
#define DMA_START    0x40000000UL   /* memory of the card: the only memory the devices reach */
#define DMA_END      0x80000000UL

static struct pcicore_bus grex_bus;
static int grex_keep;               /* 1 = addresses were handed out by somebody else */

/* ---------------------------------------------------------------- hardware access */

static uint32_t cfg_read(void *ctx, uint32_t offset)
{
    (void)ctx;
    return *(volatile ULONG *)(PCICORE_CFG_BASE + offset);
}

static void cfg_write(void *ctx, uint32_t offset, uint32_t value)
{
    (void)ctx;
    *(volatile ULONG *)(PCICORE_CFG_BASE + offset) = value;
}

static uint32_t bridge_read(void *ctx, uint32_t offset)
{
    (void)ctx;
    return *(volatile ULONG *)(PCICORE_BRIDGE + offset);
}

static void bridge_write(void *ctx, uint32_t offset, uint32_t value)
{
    (void)ctx;
    *(volatile ULONG *)(PCICORE_BRIDGE + offset) = value;
}

static const struct pcicore_io hw = { cfg_read, cfg_write, bridge_read, bridge_write, 0 };

#define BOARD(dev)  ((struct pcicore_board *)((struct OpenPciRes *)(dev)->reserved)->board)
#define CFG8(b, o)  ((volatile UBYTE *)(PCICORE_CFG_BASE + (b)->cfg + (((o) & 0xFF) ^ 3)))
#define CFG16(b, o) ((volatile UWORD *)(PCICORE_CFG_BASE + (b)->cfg + (((o) & 0xFE) ^ 2)))
#define CFG32(b, o) ((volatile ULONG *)(PCICORE_CFG_BASE + (b)->cfg + ((o) & 0xFC)))

/* ---------------------------------------------------------------- detection and set-up */

unsigned short GREXFindBus(void)
{
    int found = 0;

    ExpansionBase = (APTR)OpenLibrary((STRPTR)"expansion.library", 0);
    if (!ExpansionBase)
        return 0;
    if (FindConfigDev(0, P5_MANUFACTURER, P5_PRODUCT_PCI)) {
        grex_keep = 1;
        found = 1;
    } else if (FindResident((STRPTR)"sup1200.loader") && *(volatile ULONG *)SUP_ID_REG == SUP_ID &&
               *(volatile UBYTE *)SUP_PCI_REG == 0) {
        grex_keep = 0;
        found = pcicore_bridge_present(&hw);
    }
    if (!found) {
        CloseLibrary((struct Library *)ExpansionBase);
        ExpansionBase = 0;
        return 0;
    }
    return GrexA1200Bus;
}

BOOL GREXWrapper(void)
{
    pci_inb = GREXpci_inb;
    pci_outb = GREXpci_outb;
    pci_inw = GREXpci_inw;
    pci_outw = GREXpci_outw;
    pci_inl = GREXpci_inl;
    pci_outl = GREXpci_outl;
    pci_to_hostcpy = GREXpci_copy;
    host_to_pcicpy = GREXpci_copy;
    pci_to_pcicpy = GREXpci_copy;
    pci_read_config_byte = GREXpci_read_config_byte;
    pci_read_config_word = GREXpci_read_config_word;
    pci_read_config_long = GREXpci_read_config_long;
    pci_write_config_byte = GREXpci_write_config_byte;
    pci_write_config_word = GREXpci_write_config_word;
    pci_write_config_long = GREXpci_write_config_long;
    pci_set_master = GREXpci_set_master;
    pci_add_intserver = GREXpci_add_intserver;
    pci_rem_intserver = GREXpci_rem_intserver;
    pci_allocdma_mem = GREXpci_allocdma_mem;
    pci_freedma_mem = GREXpci_freedma_mem;
    pci_logic_to_physic_addr = GREXpci_logic_to_physic_addr;
    pci_physic_to_logic_addr = GREXpci_physic_to_logic_addr;
    pci_obtain_card = GREXpci_obtain_card;
    pci_release_card = GREXpci_release_card;
    return TRUE;
}

static void add_entry(ULONG address, ULONG size)
{
    struct ConfigDev *cd = AllocConfigDev();

    if (!cd)
        return;
    cd->cd_Rom.er_Type = ERT_ZORROIII;
    cd->cd_Rom.er_Manufacturer = P5_MANUFACTURER;
    cd->cd_Rom.er_Product = P5_PRODUCT_PCI;
    cd->cd_BoardAddr = (APTR)address;
    cd->cd_BoardSize = size;
    AddConfigDev(cd);
}

/* Reset pulse, scan, addresses, bridge, expansion board entries - the state the Phase5 library leaves. */
static void set_up_bus(void)
{
    volatile int wait;
    ULONG last = 0;
    int i, k;

    *(volatile UBYTE *)P5_RESET = 0x02;
    for (wait = 0; wait < 2000; wait++)
        ;
    *(volatile UBYTE *)P5_RESET = 0x82;
    for (wait = 0; wait < 20000; wait++)
        ;
    pcicore_scan(&hw, &grex_bus, 0);
    pcicore_assign(&hw, &grex_bus);
    /* two more bridge registers the Phase5 library writes at start (what they switch is not established) */
    bridge_write(0, 0x20, 1);
    if (((bridge_read(0, PCICORE_BR_CTRL) >> 24) & 0xF) >= 2)
        bridge_write(0, 0x40, 2);

    add_entry(PCICORE_BRIDGE, 0x1000);
    add_entry(PCICORE_IO_BASE, 0x10000);
    add_entry(PCICORE_CFG_BASE, 0x20000);
    for (;;) {                          /* one entry per memory range, by rising address */
        ULONG lowest = 0xFFFFFFFFUL, size = 0;

        for (i = 0; i < grex_bus.boards; i++)
            for (k = 0; k < PCICORE_RANGES; k++) {
                ULONG a = grex_bus.board[i].address[k];

                if (a > last && a < lowest) {
                    lowest = a;
                    size = grex_bus.board[i].size[k];
                }
            }
        if (!size)
            break;
        add_entry(lowest, size);
        last = lowest;
    }
}

static void card_name(char *name, struct pci_dev *dev)
{
    static const char hex[] = "0123456789abcdef";
    static const char prefix[] = "OpenPCI-";
    int i;

    for (i = 0; prefix[i]; i++)
        *name++ = prefix[i];
    for (i = 12; i >= 0; i -= 4)
        *name++ = hex[(dev->vendor >> i) & 15];
    *name++ = '-';
    for (i = 12; i >= 0; i -= 4)
        *name++ = hex[(dev->device >> i) & 15];
    *name++ = '-';
    *name++ = hex[(dev->devfn >> 4) & 15];
    *name++ = hex[dev->devfn & 15];
    *name = 0;
}

BOOL GREXpcidev(void)
{
    struct pci_dev *previous = 0;
    int i, k;

    if (grex_keep)
        pcicore_scan(&hw, &grex_bus, 1);
    else
        set_up_bus();
    for (i = 0; i < grex_bus.boards; i++) {
        struct pcicore_board *b = &grex_bus.board[i];
        struct pci_dev *dev;
        struct OpenPciRes *res;

        if (b->flagged)                 /* function whose header lacks the multi-function bit: not handed out */
            continue;
        dev = AllocVec(sizeof(*dev), MEMF_PUBLIC | MEMF_CLEAR);
        res = AllocVec(sizeof(*res), MEMF_PUBLIC | MEMF_CLEAR);
        if (!dev || !res) {
            if (dev)
                FreeVec(dev);
            if (res)
                FreeVec(res);
            return OpenPciBase->root != 0;
        }
        dev->reserved = (void *)res;
        res->board = b;
        res->pci_cardlocked = FALSE;
        dev->pred = previous;
        if (previous)
            previous->next = dev;
        else
            OpenPciBase->root = dev;
        previous = dev;
        dev->vendor = b->vendor;
        dev->device = b->device;
        dev->devfn = PCI_DEVFN(b->slot, b->function);
        dev->devclass = *CFG32(b, PCI_CLASS_REVISION) >> 8;
        dev->hdr_type = *CFG8(b, PCI_HEADER_TYPE) & 0x7F;
        dev->master = (*CFG16(b, PCI_COMMAND) & PCI_COMMAND_MASTER) ? 1 : 0;
        dev->irq = *CFG8(b, PCI_INTERRUPT_LINE);
        card_name(res->pci_cardname, dev);
        for (k = 0; k < PCICORE_RANGES; k++) {
            if (!b->address[k] || !b->size[k])
                continue;
            dev->base_address[k] = b->address[k];
            /* the size in the form the other back ends give it: the register's size mask */
            if (b->io[k])
                dev->base_size[k] = (~(b->size[k] - 1) & PCI_BASE_ADDRESS_IO_MASK) | 1;
            else
                dev->base_size[k] = ~(b->size[k] - 1) & PCI_BASE_ADDRESS_MEM_MASK;
        }
    }
    OpenPciBase->pcidev = OpenPciBase->root;
    return TRUE;                        /* an empty bus is still a bus */
}

/* ---------------------------------------------------------------- I/O window */

unsigned char GREXpci_inb(unsigned long address)
{
    return *(volatile UBYTE *)(PCICORE_IO_BASE + (address & 0xFFFF));
}

void GREXpci_outb(unsigned char value, unsigned long address)
{
    *(volatile UBYTE *)(PCICORE_IO_BASE + (address & 0xFFFF)) = value;
}

unsigned short GREXpci_inw(unsigned long address)
{
    UWORD v = *(volatile UWORD *)(PCICORE_IO_BASE + (address & 0xFFFE));

    return swapw(v);
}

void GREXpci_outw(unsigned short value, unsigned long address)
{
    *(volatile UWORD *)(PCICORE_IO_BASE + (address & 0xFFFE)) = swapw(value);
}

unsigned long GREXpci_inl(unsigned long address)
{
    ULONG v = *(volatile ULONG *)(PCICORE_IO_BASE + (address & 0xFFFC));

    return swapl(v);
}

void GREXpci_outl(unsigned long value, unsigned long address)
{
    *(volatile ULONG *)(PCICORE_IO_BASE + (address & 0xFFFC)) = swapl(value);
}

/* The memory window is passed through unchanged: a plain copy in longs (the size is a multiple of 8 bytes). */
void GREXpci_copy(void *source, void *dest, unsigned long packetsize)
{
    volatile ULONG *s = source, *d = dest;

    for (packetsize >>= 2; packetsize; packetsize--)
        *d++ = *s++;
}

/* ---------------------------------------------------------------- configuration space */

unsigned char GREXpci_read_config_byte(unsigned char registernum, struct pci_dev *pcidev)
{
    return *CFG8(BOARD(pcidev), registernum);
}

unsigned short GREXpci_read_config_word(unsigned char registernum, struct pci_dev *pcidev)
{
    return *CFG16(BOARD(pcidev), registernum);
}

unsigned long GREXpci_read_config_long(unsigned char registernum, struct pci_dev *pcidev)
{
    return *CFG32(BOARD(pcidev), registernum);
}

void GREXpci_write_config_byte(unsigned char registernum, unsigned char val, struct pci_dev *pcidev)
{
    *CFG8(BOARD(pcidev), registernum) = val;
}

void GREXpci_write_config_word(unsigned char registernum, unsigned short val, struct pci_dev *pcidev)
{
    *CFG16(BOARD(pcidev), registernum) = val;
}

void GREXpci_write_config_long(unsigned char registernum, unsigned long val, struct pci_dev *pcidev)
{
    *CFG32(BOARD(pcidev), registernum) = val;
}

BOOL GREXpci_set_master(struct pci_dev *pcidev)
{
    struct pcicore_board *b = BOARD(pcidev);

    *CFG16(b, PCI_COMMAND) = *CFG16(b, PCI_COMMAND) | PCI_COMMAND_MASTER;
    pcidev->master = (*CFG16(b, PCI_COMMAND) & PCI_COMMAND_MASTER) ? 1 : 0;
    return pcidev->master ? TRUE : FALSE;
}

/* ---------------------------------------------------------------- interrupts, memory, ownership */

/* All devices share level 2: the server goes on the PORTS chain and has to check its own device. */
BOOL GREXpci_add_intserver(struct Interrupt *PciInterrupt, struct pci_dev *pcidev)
{
    (void)pcidev;
    if (!PciInterrupt)
        return FALSE;
    AddIntServer(INTB_PORTS, PciInterrupt);
    return TRUE;
}

void GREXpci_rem_intserver(struct Interrupt *PciInterrupt, struct pci_dev *pcidev)
{
    (void)pcidev;
    if (PciInterrupt)
        RemIntServer(INTB_PORTS, PciInterrupt);
}

/* The devices reach only the memory of the card (40000000-7FFFFFFF), at its own addresses - not chip memory and
 * nothing on the main board. Memory from anywhere else is given back and the call fails. */
APTR GREXpci_allocdma_mem(unsigned long size, unsigned long flags)
{
    APTR memory = AllocMem(size, MEMF_PUBLIC | MEMF_FAST);

    (void)flags;
    if (memory && ((ULONG)memory < DMA_START || (ULONG)memory > DMA_END - size || size > DMA_END - DMA_START)) {
        FreeMem(memory, size);
        memory = 0;
    }
    return memory;
}

void GREXpci_freedma_mem(APTR buffer, unsigned long size)
{
    if (buffer)
        FreeMem(buffer, size);
}

APTR GREXpci_logic_to_physic_addr(APTR PciLogicalAddr, struct pci_dev *pcidev)
{
    (void)pcidev;
    return PciLogicalAddr;
}

APTR GREXpci_physic_to_logic_addr(APTR PciPhysicalAddr, struct pci_dev *pcidev)
{
    (void)pcidev;
    return PciPhysicalAddr;
}

BOOL GREXpci_obtain_card(struct pci_dev *pcidev)
{
    struct OpenPciRes *res = (struct OpenPciRes *)pcidev->reserved;
    BOOL got = FALSE;

    Forbid();
    if (!res->pci_cardlocked) {
        res->pci_cardlocked = TRUE;
        got = TRUE;
    }
    Permit();
    return got;
}

void GREXpci_release_card(struct pci_dev *pcidev)
{
    ((struct OpenPciRes *)pcidev->reserved)->pci_cardlocked = FALSE;
}
