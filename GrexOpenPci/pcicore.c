/*
 * pcicore - bus scan, sizing and address hand-out behind the bridge of the compatibility presentation.
 *
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 * SPDX-License-Identifier: LGPL-2.1-only
 */
#include "pcicore.h"

#define REG_ID     0x00
#define REG_CLASS  0x08
#define REG_HEADER 0x0C
#define REG_BAR0   0x10
#define REG_ROM    0x30

int pcicore_bridge_present(const struct pcicore_io *io)
{
    uint32_t bridge = io->bridge_read(io->ctx, PCICORE_BR_CTRL);

    return (bridge & PCICORE_BR_CTRL_PRESENT) && !(bridge & PCICORE_BR_CTRL_MBZ);
}

void pcicore_scan(const struct pcicore_io *io, struct pcicore_bus *bus, int keep)
{
    int slot, fn, bar;

    bus->boards = bus->ranges = bus->skipped = 0;
    bus->next = PCICORE_MEM_START;
    /* Every function number of every position is tried, whatever the header of function 0 says. */
    for (slot = 0; slot < PCICORE_SLOTS; slot++) {
        for (fn = 0; fn < PCICORE_FUNCTIONS; fn++) {
            uint32_t cfg = PCICORE_CFG_OFFSET(slot, fn);
            uint32_t id = io->cfg_read(io->ctx, cfg + REG_ID);
            struct pcicore_board *b;

            if ((id & 0xFFFF) == 0xFFFF)
                continue;
            b = &bus->board[bus->boards++];
            b->slot = (uint8_t)slot; b->function = (uint8_t)fn;
            b->cfg = cfg;
            b->vendor = (uint16_t)id; b->device = (uint16_t)(id >> 16);
            b->base_class = (uint8_t)(io->cfg_read(io->ctx, cfg + REG_CLASS) >> 24);
            b->flagged = fn > 0 && !((io->cfg_read(io->ctx, cfg + REG_HEADER) >> 16) & 0x80);
            b->unconfigured = 0;
            for (bar = 0; bar < PCICORE_RANGES; bar++) {
                b->address[bar] = b->size[bar] = 0;
                b->io[bar] = 0;
            }
            if (b->flagged)
                continue;
            for (bar = 0; bar < PCICORE_RANGES; bar++) {
                uint32_t reg = cfg + REG_BAR0 + 4 * (uint32_t)bar, probe, size;
                uint32_t old = keep ? io->cfg_read(io->ctx, reg) : 0;

                io->cfg_write(io->ctx, reg, 0xFFFFFFFFUL);
                probe = io->cfg_read(io->ctx, reg);
                io->cfg_write(io->ctx, reg, old);
                if (probe == 0 || probe == 0xFFFFFFFFUL)
                    continue;                   /* not implemented */
                if (probe & 1) {                /* I/O range, in steps of 32 bytes */
                    size = ~(probe & ~0x3UL) + 1;
                    b->size[bar] = (size + 31) & ~31UL;
                    b->io[bar] = 1;
                    b->address[bar] = old & ~0x3UL;
                    continue;
                }
                size = ~(probe & ~0xFUL) + 1;   /* a power of two; 0 = the whole 4 GiB, which never fits */
                b->size[bar] = size ? (size + 4095) & ~4095UL : 0xFFFFFFFFUL;
                b->address[bar] = old & ~0xFUL;
                if (keep && !b->address[bar])
                    b->unconfigured = 1;
                if ((probe & 6) == 4 && bar < PCICORE_RANGES - 1) {     /* 64-bit range: skip its upper half */
                    bar++;
                    if (!keep)
                        io->cfg_write(io->ctx, reg + 4, 0);
                }
            }
        }
    }
}

void pcicore_assign(const struct pcicore_io *io, struct pcicore_bus *bus)
{
    uint8_t done[PCICORE_MAX_BOARDS];           /* bit per range: decided */
    uint32_t next = PCICORE_MEM_START;
    int i, bar;

    for (i = 0; i < bus->boards; i++) {
        done[i] = 0;
        for (bar = 0; bar < PCICORE_RANGES; bar++)
            if (bus->board[i].size[bar] && bus->board[i].io[bar]) {
                done[i] |= (uint8_t)(1 << bar);                 /* I/O: left without an address */
                bus->board[i].unconfigured = 1;
                bus->skipped++;
            }
    }
    for (;;) {                                  /* the largest range still without an address first */
        struct pcicore_board *b = 0;
        int best = -1, best_bar = 0;
        uint32_t size = 0, address;

        for (i = 0; i < bus->boards; i++)
            for (bar = 0; bar < PCICORE_RANGES; bar++)
                if (!(done[i] & (1 << bar)) && bus->board[i].size[bar] > size) {
                    size = bus->board[i].size[bar];
                    best = i; best_bar = bar;
                }
        if (best < 0)
            break;
        b = &bus->board[best];
        done[best] |= (uint8_t)(1 << best_bar);
        address = (next + size - 1) & ~(size - 1);
        if ((size & (size - 1)) || address < next || address >= PCICORE_MEM_END || size > PCICORE_MEM_END - address) {
            b->unconfigured = 1;
            bus->skipped++;
            continue;
        }
        io->cfg_write(io->ctx, b->cfg + REG_BAR0 + 4 * (uint32_t)best_bar, address);
        b->address[best_bar] = address;
        next = address + size;
        bus->ranges++;
    }
    bus->next = next;
    for (i = 0; i < bus->boards; i++)
        io->cfg_write(io->ctx, bus->board[i].cfg + REG_ROM, 0);     /* expansion ROM: no address, decoding off */

    /* the bridge: window without byte swap, interrupts enabled; the devices' command registers stay as they are */
    io->bridge_write(io->ctx, PCICORE_BR_CTRL, PCICORE_BR_CTRL_NOSWAP);
    io->bridge_write(io->ctx, PCICORE_BR_INTENA, PCICORE_BR_INTENA_ON);
}
