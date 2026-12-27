/*
 * openpci.library back end for a PCI bridge of the Phase5 G-REX kind, driven directly (no cybpci.library below).
 * Written for the SpeedUP PPC 1200, whose compatibility mode presents such a bridge; on that card
 * cybpci.library is only a translation layer on top of this library.
 *
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 * SPDX-License-Identifier: LGPL-2.1-only
 */
#ifndef GREXWRAPPER_H
#define GREXWRAPPER_H

#include "../openpcidata.h"
#include "pcicore.h"

/* Bus flags for pci_bus(), 0 = no such bridge here */
unsigned short GREXFindBus(void);
/* Points the library's functions at this back end */
BOOL GREXWrapper(void);
/* Scans the bus (and hands out the addresses when nobody has), fills the pci_dev list. FALSE = failed. */
BOOL GREXpcidev(void);

unsigned char GREXpci_inb(unsigned long address);
void GREXpci_outb(unsigned char value, unsigned long address);
unsigned short GREXpci_inw(unsigned long address);
void GREXpci_outw(unsigned short value, unsigned long address);
unsigned long GREXpci_inl(unsigned long address);
void GREXpci_outl(unsigned long value, unsigned long address);
void GREXpci_copy(void *source, void *dest, unsigned long packetsize);
unsigned char GREXpci_read_config_byte(unsigned char registernum, struct pci_dev *pcidev);
unsigned short GREXpci_read_config_word(unsigned char registernum, struct pci_dev *pcidev);
unsigned long GREXpci_read_config_long(unsigned char registernum, struct pci_dev *pcidev);
void GREXpci_write_config_byte(unsigned char registernum, unsigned char val, struct pci_dev *pcidev);
void GREXpci_write_config_word(unsigned char registernum, unsigned short val, struct pci_dev *pcidev);
void GREXpci_write_config_long(unsigned char registernum, unsigned long val, struct pci_dev *pcidev);
BOOL GREXpci_set_master(struct pci_dev *pcidev);
BOOL GREXpci_add_intserver(struct Interrupt *PciInterrupt, struct pci_dev *pcidev);
void GREXpci_rem_intserver(struct Interrupt *PciInterrupt, struct pci_dev *pcidev);
APTR GREXpci_allocdma_mem(unsigned long size, unsigned long flags);
void GREXpci_freedma_mem(APTR buffer, unsigned long size);
APTR GREXpci_logic_to_physic_addr(APTR PciLogicalAddr, struct pci_dev *pcidev);
APTR GREXpci_physic_to_logic_addr(APTR PciPhysicalAddr, struct pci_dev *pcidev);
BOOL GREXpci_obtain_card(struct pci_dev *pcidev);
void GREXpci_release_card(struct pci_dev *pcidev);

#endif
