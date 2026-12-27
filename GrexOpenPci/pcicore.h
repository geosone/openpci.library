/*
 * pcicore - the PCI bus behind a bridge of the Phase5 G-REX kind (also presented by the SpeedUP PPC 1200 in its
 * compatibility mode): bus scan, sizing of the address ranges, address hand-out. Back end of openpci.library for
 * this bus (GrexWrapper.c).
 *
 * The result is the state the Phase5 library leaves (docs/abi.md, docs/p5-compat.md): every function number of
 * every slot position tried; each memory range sized (in steps of 4 KiB); addresses handed out upwards from
 * 80000000, the largest range still without an address first, each aligned to its own size; command registers
 * untouched; ROM registers without an address; bridge: window without byte swap, interrupt enable set.
 * Not done here: I/O ranges get no address (none of our devices has one), no special cases for single devices.
 *
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 * SPDX-License-Identifier: LGPL-2.1-only
 *
 * Freestanding C: no library calls, no global data.
 */
#ifndef SUP1200_PCICORE_H
#define SUP1200_PCICORE_H

#include <stdint.h>

#define PCICORE_MEM_START 0x80000000UL      /* memory window: 80000000, length 70000000 */
#define PCICORE_MEM_END   0xF0000000UL
#define PCICORE_IO_BASE   0xFFFA0000UL      /* I/O window, 64 KiB */
#define PCICORE_CFG_BASE  0xFFFC0000UL      /* configuration space, 128 KiB */
#define PCICORE_BRIDGE    0xFFFE0000UL      /* bridge registers, 4 KiB */
#define PCICORE_SLOTS     6
#define PCICORE_FUNCTIONS 8
#define PCICORE_RANGES    6
#define PCICORE_MAX_BOARDS (PCICORE_SLOTS * PCICORE_FUNCTIONS)

/* bridge registers (offsets inside the block at FFFE0000) */
#define PCICORE_BR_CTRL    0x00
#define PCICORE_BR_CTRL_NOSWAP  0x00000002UL    /* memory window passed through without byte swap */
#define PCICORE_BR_CTRL_PRESENT 0x02000000UL    /* always set on this kind of bridge */
#define PCICORE_BR_CTRL_MBZ     0x7DFFFFDCUL    /* bits that read as zero on it */
#define PCICORE_BR_CTRL_NOINT   0x80000020UL    /* both zero = the bridge has an interrupt pending and enabled */
#define PCICORE_BR_INTENA  0x10
#define PCICORE_BR_INTENA_ON    0x00000001UL

/* Configuration offset of a slot position: 0 -> 0000, 1 -> 1000, 2 -> 2000, 3 -> 4000, 4 -> 8000, 5 -> 10000;
 * the function number goes into bits 8-10. */
#define PCICORE_CFG_OFFSET(slot, function) \
    (((slot) ? 0x800UL << (slot) : 0UL) | ((uint32_t)(function) << 8))

/* Register accesses, 32 bits, values as numbers. */
struct pcicore_io {
    uint32_t (*cfg_read)(void *ctx, uint32_t offset);
    void (*cfg_write)(void *ctx, uint32_t offset, uint32_t value);
    uint32_t (*bridge_read)(void *ctx, uint32_t offset);
    void (*bridge_write)(void *ctx, uint32_t offset, uint32_t value);
    void *ctx;
};

struct pcicore_board {
    uint8_t slot, function;
    uint8_t flagged;            /* function above 0 whose own header lacks the multi-function bit: listed, but
                                   its ranges are not sized and a normal search skips it */
    uint8_t unconfigured;       /* at least one of its ranges got no address */
    uint8_t base_class, io[PCICORE_RANGES];
    uint16_t vendor, device;
    uint32_t cfg;               /* configuration offset of the function */
    uint32_t address[PCICORE_RANGES];   /* 0 = none */
    uint32_t size[PCICORE_RANGES];      /* 0 = register not implemented (or upper half of a 64-bit range) */
};

struct pcicore_bus {
    uint16_t boards;
    uint16_t ranges;            /* memory ranges that got an address */
    uint16_t skipped;           /* ranges left without one: I/O ranges, or no room in the window */
    uint32_t next;              /* first free address after the last range */
    struct pcicore_board board[PCICORE_MAX_BOARDS];
};

/* 1 = a bridge of this kind answers */
int pcicore_bridge_present(const struct pcicore_io *io);

/* Scan and sizing: fills bus->board[]. Writes the address registers (all ones, then zero) and nothing else.
 * keep = 1: somebody (the card's own firmware) has handed out the addresses already - each register gets its old
 * value back after sizing and the addresses found are taken over; pcicore_assign() must then not be called. */
void pcicore_scan(const struct pcicore_io *io, struct pcicore_bus *bus, int keep);

/* Hands out the addresses, clears the ROM registers, sets the bridge up. */
void pcicore_assign(const struct pcicore_io *io, struct pcicore_bus *bus);

#endif
