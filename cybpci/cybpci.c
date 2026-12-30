/*
 * cybpci.library for the SpeedUP PPC 1200 - the interface of the Phase5 G-REX PCI library (version 2.2) as a
 * translation layer on top of openpci.library, which is the PCI library of the card (user decision 2026-12-27).
 * Software written for the G-REX (graphics and other drivers, the tool pciscan, the AmigaOS 4 start script that
 * looks for the library) finds the PCI devices of the card through it. Nothing of the Phase5 library is in here;
 * the interface facts are in docs/p5-compat.md of the
 * SpeedUP PPC 1200 project.
 *
 * Copyright (C) 2026 SpeedUP PPC 1200 project
 * SPDX-License-Identifier: LGPL-2.1-only
 *
 * At start it opens openpci.library (this repository, back end GrexOpenPci): that library has scanned
 * the bus, handed out the addresses and made the expansion board entries. Here are only the Phase5 calls:
 * a board object is OpenPCI's device structure, attributes and searches are answered from it, configuration
 * accesses and interrupt servers are passed on.
 *
 * State per function: see docs/card-rom.md. Not implemented: a second bridge (-174 refuses). Derived, not
 * confirmed by a caller: the registers of the interrupt handler call (-54), the meaning of -156.
 *
 * Lives in the card ROM as a load file behind openpci.library and is started by sup1200.loader; both can also be
 * loaded from LIBS:. Runs before any 68060.library: -m68020-60. No global variables.
 */
#include <stddef.h>
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <exec/libraries.h>
#include <exec/semaphores.h>
#include <exec/interrupts.h>
#include <utility/tagitem.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include "../libraries/openpci.h"

#define REG(r, decl) register decl __asm(#r)

/* First code of the file (built with -fno-toplevel-reorder): started as a program, the library just returns. */
LONG cybpci_not_a_program(void)
{
    return -1;
}

#define LIB_VERSION  2
#define LIB_REVISION 2

/* tags of the interface */
#define T_NUMBER   0x80100000UL     /* get: number of the bridge */
#define T_NAME     0x80100001UL     /* get: name of the bridge */
#define T_SLOT     0x80100002UL     /* get (board): slot position */
#define T_FUNCTION 0x80100003UL     /* get (board): function number */
#define T_ADDRESS0 0x80100014UL     /* get (board): address of range 0 ... 5 */
#define T_SIZE0    0x8010001AUL     /* get (board): size of range 0 ... 5 */
#define T_SLOTS    0x80100020UL     /* get (bridge): number of slot positions */
#define T_IOBASE   0x80100021UL     /* get (bridge): start of the I/O window */
#define F_BRIDGE   0x80100101UL     /* find: bridge number */
#define F_SLOT     0x80100102UL     /* find: slot position */
#define F_FUNCTION 0x80100103UL     /* find: function number */
#define F_CLASS    0x80100104UL     /* find: base class */
#define F_VENDOR   0x80100105UL     /* find: vendor */
#define F_DEVICE   0x80100106UL     /* find: device */
#define F_FLAGGED  0x80100107UL     /* find: also the functions the scan flagged */
#define F_NAME     0x80100108UL     /* find (bridge): name */
#define I_TYPE     0x80100201UL     /* interrupt handler: node type */
#define I_PRI      0x80100202UL     /* interrupt handler: priority */
#define NOT_GIVEN  0x80000000UL

#define P5_LOCK    0x00F60020UL     /* card register: bits 3-1 = board type, 4 = Blizzard */
#define BRIDGE_SLOTS   6
#define BRIDGE_IO_BASE 0xFFFA0000UL

struct CybBridge {
    struct Node node;               /* ln_Name = name of the bridge */
    ULONG number;
};

struct CybHandler {
    struct Interrupt server;        /* what openpci.library gets: is_Data = this structure, is_Code = int_gate */
    struct pci_dev *board;
    APTR data;                      /* the caller's a1 / a2 */
    APTR code;
};
/* int_gate below knows these offsets */
typedef char cyb_handler_data_at_26[offsetof(struct CybHandler, data) == 26 ? 1 : -1];
typedef char cyb_handler_code_at_30[offsetof(struct CybHandler, code) == 30 ? 1 : -1];

/* Interrupt server in front of every handler: openpci.library puts servers on the shared level 2 chain, where
 * they would run on every interrupt of that level. The Phase5 library calls a handler only for an interrupt of
 * the PCI bus (seen in the emulator: no call without one), so the bridge is asked first: control register bits
 * 31 and 5 both clear = interrupt pending and switched on [derived from the Phase5 library]. The handler gets
 * its data in a1 [derived, not confirmed by a call of the original]. Always "not mine" for the chain. */
void int_gate(void);
__asm(".text\n.even\n_int_gate:\n"
      "\tmove.l 0xFFFE0000,d0\n"
      "\tand.l #0x80000020,d0\n"
      "\tbne.s 1f\n"
      "\tmove.l 30(a1),a0\n"
      "\tmove.l 26(a1),a1\n"
      "\tjsr (a0)\n"
      "1:\tmoveq #0,d0\n"
      "\trts\n");

struct CybBase {
    struct Library lib;
    UWORD pad;
    BPTR segments;
    struct ExecBase *sys;
    struct Library *openpci;
    struct pci_dev *first;          /* OpenPCI's device list */
    struct SignalSemaphore lock;
    struct CybBridge bridge;
};

/* openpci.library, called by offset: no global library base in this file */
#define OPCI(base, offset, type) ((type)((UBYTE *)(base)->openpci - (offset)))
typedef struct pci_dev *(*opci_find)(REG(d0, ULONG vendor), REG(d1, ULONG device), REG(a0, struct pci_dev *dev),
                                     REG(a6, struct Library *lib));
typedef ULONG (*opci_bus)(REG(a6, struct Library *lib));
typedef ULONG (*opci_read)(REG(d0, ULONG reg), REG(a0, struct pci_dev *dev), REG(a6, struct Library *lib));
typedef void (*opci_write)(REG(d0, ULONG reg), REG(d1, ULONG value), REG(a0, struct pci_dev *dev),
                           REG(a6, struct Library *lib));
typedef ULONG (*opci_int)(REG(a0, struct Interrupt *server), REG(a1, struct pci_dev *dev), REG(a6, struct Library *lib));
#define OPCI_BUS          30
#define OPCI_FIND_DEVICE  90
#define OPCI_READ_BYTE   108
#define OPCI_READ_WORD   114
#define OPCI_READ_LONG   120
#define OPCI_WRITE_BYTE  126
#define OPCI_WRITE_WORD  132
#define OPCI_WRITE_LONG  138
#define OPCI_ADD_INT     150
#define OPCI_REM_INT     156

static const char lib_name[] = "cybpci.library";
static const char lib_id[] = "cybpci.library 2.2 (27.12.2026) SpeedUP PPC 1200 project\r\n";
static const char name_blizzard[] = "BlizzardPPC GRex PCI";
static const char name_cyberstorm[] = "CyberstormPPC GRex PCI";
static const char server_name[] = "PCI-Interrupt-Server";

/* ---------------------------------------------------------------- helpers */

static ULONG tag_value(const struct TagItem *tags, ULONG tag, ULONG fallback)
{
    while (tags) {
        switch (tags->ti_Tag) {
        case TAG_DONE: return fallback;
        case TAG_IGNORE: tags++; break;
        case TAG_MORE: tags = (const struct TagItem *)tags->ti_Data; break;
        case TAG_SKIP: tags += 1 + tags->ti_Data; break;
        default:
            if (tags->ti_Tag == tag)
                return tags->ti_Data;
            tags++;
        }
    }
    return fallback;
}

static int same_name(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++; b++;
    }
    return *a == *b;
}

static struct pci_dev *valid_board(struct CybBase *base, struct pci_dev *board)
{
    struct pci_dev *d;

    for (d = base->first; d; d = d->next)
        if (d == board)
            return d;
    return 0;
}

static ULONG range_size(const struct pci_dev *d, int n)
{
    /* OpenPCI keeps the size as the register's mask: I/O with bit 0 set */
    ULONG mask = d->base_size[n];

    if (!d->base_address[n] || !mask)
        return 0;
    return (mask & 1) ? 0 - (mask & ~3UL) : 0 - (mask & ~15UL);
}

/* ---------------------------------------------------------------- interrupts */

/* -54: a0 board, a1 / a2 kept for the handler (taken as data / code, see file head), a3 tags (type, priority).
 * The handler sits behind int_gate, which is an interrupt server of openpci.library. All devices share one
 * interrupt, so a handler still has to check its own device. */
static APTR L_AddIntServer(REG(a0, struct pci_dev *board), REG(a1, APTR data), REG(a2, APTR code),
                           REG(a3, const struct TagItem *tags), REG(a6, struct CybBase *base))
{
    struct ExecBase *SysBase = base->sys;
    struct CybHandler *h;

    if (!valid_board(base, board))
        return 0;
    h = AllocMem(sizeof(*h), MEMF_PUBLIC | MEMF_CLEAR);
    if (!h)
        return 0;
    h->board = board;
    h->data = data;
    h->code = code;
    h->server.is_Data = h;
    h->server.is_Code = (void (*)())int_gate;
    h->server.is_Node.ln_Type = (UBYTE)tag_value(tags, I_TYPE, NT_INTERRUPT);
    h->server.is_Node.ln_Pri = (BYTE)tag_value(tags, I_PRI, 0);
    h->server.is_Node.ln_Name = (char *)server_name;
    if (!OPCI(base, OPCI_ADD_INT, opci_int)(&h->server, board, base->openpci)) {
        FreeMem(h, sizeof(*h));
        return 0;
    }
    return h;
}

/* -60: a0 what -54 returned */
static void L_RemIntServer(REG(a0, struct CybHandler *h), REG(a6, struct CybBase *base))
{
    struct ExecBase *SysBase = base->sys;

    if (!h)
        return;
    OPCI(base, OPCI_REM_INT, opci_int)(&h->server, h->board, base->openpci);
    FreeMem(h, sizeof(*h));
}

/* ---------------------------------------------------------------- bridges and boards */

/* -66: a0 previous bridge or none, a1 tags (number, name) */
static struct CybBridge *L_FindBridge(REG(a0, struct CybBridge *previous), REG(a1, const struct TagItem *tags),
                                      REG(a6, struct CybBase *base))
{
    ULONG number = tag_value(tags, F_BRIDGE, NOT_GIVEN);
    const char *name = (const char *)tag_value(tags, F_NAME, 0);

    if (previous)                   /* there is one bridge */
        return 0;
    if (number != NOT_GIVEN && number != base->bridge.number)
        return 0;
    if (name && !same_name(name, base->bridge.node.ln_Name))
        return 0;
    return &base->bridge;
}

/* -72: a0 bridge, d0 tag */
static ULONG L_GetBridgeAttr(REG(a0, struct CybBridge *bridge), REG(d0, ULONG tag), REG(a6, struct CybBase *base))
{
    if (bridge != &base->bridge)
        return 0;
    switch (tag) {
    case T_NUMBER: return bridge->number;
    case T_NAME: return (ULONG)bridge->node.ln_Name;
    case T_SLOTS: return BRIDGE_SLOTS;
    case T_IOBASE: return BRIDGE_IO_BASE;
    }
    return 0;
}

/* -78, -96: the set calls do nothing */
static ULONG L_SetAttr(void)
{
    return 0;
}

/* -84: a0 previous board or none, a1 tags. Functions the scan flagged (function above 0 whose own header lacks
 * the multi-function bit) are not in OpenPCI's list at all, so the tag that asks for them changes nothing. */
static struct pci_dev *L_FindBoard(REG(a0, struct pci_dev *previous), REG(a1, const struct TagItem *tags),
                                   REG(a6, struct CybBase *base))
{
    ULONG bridge = tag_value(tags, F_BRIDGE, NOT_GIVEN), slot = tag_value(tags, F_SLOT, NOT_GIVEN);
    ULONG function = tag_value(tags, F_FUNCTION, NOT_GIVEN), base_class = tag_value(tags, F_CLASS, NOT_GIVEN);
    ULONG vendor = tag_value(tags, F_VENDOR, NOT_GIVEN), device = tag_value(tags, F_DEVICE, NOT_GIVEN);
    struct pci_dev *b = previous ? valid_board(base, previous) : 0;

    if (previous && !b)
        return 0;
    if (bridge != NOT_GIVEN && bridge != base->bridge.number)
        return 0;
    for (b = b ? b->next : base->first; b; b = b->next) {
        if (slot != NOT_GIVEN && slot != PCI_SLOT(b->devfn))
            continue;
        if (function != NOT_GIVEN && function != PCI_FUNC(b->devfn))
            continue;
        if (base_class != NOT_GIVEN && base_class != ((b->devclass >> 16) & 0xFF))
            continue;
        if (vendor != NOT_GIVEN && vendor != b->vendor)
            continue;
        if (device != NOT_GIVEN && device != b->device)
            continue;
        return b;
    }
    return 0;
}

/* -90: a0 board, d0 tag */
static ULONG L_GetBoardAttr(REG(a0, struct pci_dev *board), REG(d0, ULONG tag), REG(a6, struct CybBase *base))
{
    if (!valid_board(base, board))
        return 0;
    switch (tag) {
    case T_NUMBER: return base->bridge.number;
    case T_NAME: return (ULONG)base->bridge.node.ln_Name;
    case T_SLOT: return PCI_SLOT(board->devfn);
    case T_FUNCTION: return PCI_FUNC(board->devfn);
    }
    if (tag >= T_ADDRESS0 && tag < T_ADDRESS0 + 6)
        return board->base_address[tag - T_ADDRESS0] & ~15UL;
    if (tag >= T_SIZE0 && tag < T_SIZE0 + 6)
        return range_size(board, (int)(tag - T_SIZE0));
    return 0;
}

/* ---------------------------------------------------------------- configuration space */

/* -102, -108, -114: a0 board, d0 offset */
static ULONG L_ReadConfigByte(REG(a0, struct pci_dev *b), REG(d0, ULONG o), REG(a6, struct CybBase *base))
{
    return valid_board(base, b) ? OPCI(base, OPCI_READ_BYTE, opci_read)(o & 0xFF, b, base->openpci) & 0xFF : 0;
}

static ULONG L_ReadConfigWord(REG(a0, struct pci_dev *b), REG(d0, ULONG o), REG(a6, struct CybBase *base))
{
    return valid_board(base, b) ? OPCI(base, OPCI_READ_WORD, opci_read)(o & 0xFF, b, base->openpci) & 0xFFFF : 0;
}

static ULONG L_ReadConfigLong(REG(a0, struct pci_dev *b), REG(d0, ULONG o), REG(a6, struct CybBase *base))
{
    return valid_board(base, b) ? OPCI(base, OPCI_READ_LONG, opci_read)(o & 0xFF, b, base->openpci) & 0xFFFFFFFFUL : 0;
}

/* -120, -126, -132: a0 board, d0 offset, d1 value. Every offset is written, the address and ROM registers too -
 * the Phase5 library does not refuse them either. */
static void L_WriteConfigByte(REG(a0, struct pci_dev *b), REG(d0, ULONG o), REG(d1, ULONG v),
                              REG(a6, struct CybBase *base))
{
    if (valid_board(base, b))
        OPCI(base, OPCI_WRITE_BYTE, opci_write)(o & 0xFF, v, b, base->openpci);
}

static void L_WriteConfigWord(REG(a0, struct pci_dev *b), REG(d0, ULONG o), REG(d1, ULONG v),
                              REG(a6, struct CybBase *base))
{
    if (valid_board(base, b))
        OPCI(base, OPCI_WRITE_WORD, opci_write)(o & 0xFF, v, b, base->openpci);
}

static void L_WriteConfigLong(REG(a0, struct pci_dev *b), REG(d0, ULONG o), REG(d1, ULONG v),
                              REG(a6, struct CybBase *base))
{
    if (valid_board(base, b))
        OPCI(base, OPCI_WRITE_LONG, opci_write)(o & 0xFF, v, b, base->openpci);
}

/* -210, -216, -222: a0 board, d0 offset, d1 value, d2 mask: only the bits of the mask change */
static void L_WriteConfigByteMask(REG(a0, struct pci_dev *b), REG(d0, ULONG o), REG(d1, ULONG v),
                                  REG(d2, ULONG m), REG(a6, struct CybBase *base))
{
    if (valid_board(base, b)) {
        ULONG old = OPCI(base, OPCI_READ_BYTE, opci_read)(o & 0xFF, b, base->openpci) & 0xFF;

        OPCI(base, OPCI_WRITE_BYTE, opci_write)(o & 0xFF, (old & ~m) | (v & m), b, base->openpci);
    }
}

static void L_WriteConfigWordMask(REG(a0, struct pci_dev *b), REG(d0, ULONG o), REG(d1, ULONG v),
                                  REG(d2, ULONG m), REG(a6, struct CybBase *base))
{
    if (valid_board(base, b)) {
        ULONG old = OPCI(base, OPCI_READ_WORD, opci_read)(o & 0xFF, b, base->openpci) & 0xFFFF;

        OPCI(base, OPCI_WRITE_WORD, opci_write)(o & 0xFF, (old & ~m) | (v & m), b, base->openpci);
    }
}

static void L_WriteConfigLongMask(REG(a0, struct pci_dev *b), REG(d0, ULONG o), REG(d1, ULONG v),
                                  REG(d2, ULONG m), REG(a6, struct CybBase *base))
{
    if (valid_board(base, b)) {
        ULONG old = OPCI(base, OPCI_READ_LONG, opci_read)(o & 0xFF, b, base->openpci) & 0xFFFFFFFFUL;

        OPCI(base, OPCI_WRITE_LONG, opci_write)(o & 0xFF, (old & ~m) | (v & m), b, base->openpci);
    }
}

/* ---------------------------------------------------------------- the rest */

/* -138, -144, -150: lock / try / unlock; a0 = the board to lock (the Phase5 library keeps one lock per board; with
 * its bridge object the call does not come back there - seen in the emulator). Here one lock serves all boards:
 * coarser, same meaning for a caller. */
static void L_Lock(REG(a0, APTR object), REG(a6, struct CybBase *base))
{
    struct ExecBase *SysBase = base->sys;

    if (object)
        ObtainSemaphore(&base->lock);
}

static ULONG L_TryLock(REG(a0, APTR object), REG(a6, struct CybBase *base))
{
    struct ExecBase *SysBase = base->sys;

    return object ? AttemptSemaphore(&base->lock) : 0;
}

static void L_Unlock(REG(a0, APTR object), REG(a6, struct CybBase *base))
{
    struct ExecBase *SysBase = base->sys;

    if (object)
        ReleaseSemaphore(&base->lock);
}

/* -156: a0 board. Taken as "is this a board of the bus" (derived). */
static ULONG L_CheckBoard(REG(a0, struct pci_dev *b), REG(a6, struct CybBase *base))
{
    return valid_board(base, b) != 0;
}

/* -30 ... -48 reserved, -162, -168 empty, -180 ... -198 work on a bridge added by a caller - there is none */
static ULONG L_Nothing(void)
{
    return 0;
}

/* -174: add a bridge described by tags. Only the card's own bridge exists: refused. */
static APTR L_AddBridge(void)
{
    return 0;
}

/* -204: returns its argument */
static APTR L_Same(REG(a1, APTR value))
{
    return value;
}

/* ---------------------------------------------------------------- library frame */

static struct Library *L_Open(REG(a6, struct CybBase *base))
{
    base->lib.lib_OpenCnt++;
    base->lib.lib_Flags &= ~LIBF_DELEXP;
    return &base->lib;
}

static BPTR L_Close(REG(a6, struct CybBase *base))
{
    if (base->lib.lib_OpenCnt)
        base->lib.lib_OpenCnt--;
    return 0;
}

/* The library stays: callers hold board objects and interrupt handlers. */
static BPTR L_Expunge(void)
{
    return 0;
}

static struct Library *L_Init(REG(d0, struct CybBase *base), REG(a0, BPTR segments), REG(a6, struct ExecBase *SysBase))
{
    base->sys = SysBase;
    base->segments = segments;
    base->lib.lib_Node.ln_Type = NT_LIBRARY;
    base->lib.lib_Node.ln_Name = (char *)lib_name;
    base->lib.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    base->lib.lib_Version = LIB_VERSION;
    base->lib.lib_Revision = LIB_REVISION;
    base->lib.lib_IdString = (APTR)lib_id;

    base->openpci = OpenLibrary((STRPTR)"openpci.library", MIN_OPENPCI_VERSION);
    if (!base->openpci)
        goto fail;
    /* only a bus of the G-REX kind can be shown through this interface */
    if (!(OPCI(base, OPCI_BUS, opci_bus)(base->openpci) & (GrexA1200Bus | GrexA4000Bus))) {
        CloseLibrary(base->openpci);
        goto fail;
    }
    base->first = OPCI(base, OPCI_FIND_DEVICE, opci_find)(0xFFFF, 0xFFFF, 0, base->openpci);
    InitSemaphore(&base->lock);
    base->bridge.node.ln_Name = (char *)(((*(volatile UBYTE *)P5_LOCK >> 1) & 7) == 4 ? name_blizzard : name_cyberstorm);
    base->bridge.number = 0;
    return &base->lib;

fail:
    FreeMem((UBYTE *)base - base->lib.lib_NegSize, base->lib.lib_NegSize + base->lib.lib_PosSize);
    return 0;
}

static const APTR functions[] = {
    (APTR)L_Open, (APTR)L_Close, (APTR)L_Expunge, (APTR)L_Nothing,
    (APTR)L_Nothing, (APTR)L_Nothing, (APTR)L_Nothing, (APTR)L_Nothing,           /* -30 ... -48 */
    (APTR)L_AddIntServer, (APTR)L_RemIntServer,                                   /* -54, -60 */
    (APTR)L_FindBridge, (APTR)L_GetBridgeAttr, (APTR)L_SetAttr,                   /* -66, -72, -78 */
    (APTR)L_FindBoard, (APTR)L_GetBoardAttr, (APTR)L_SetAttr,                     /* -84, -90, -96 */
    (APTR)L_ReadConfigByte, (APTR)L_ReadConfigWord, (APTR)L_ReadConfigLong,       /* -102, -108, -114 */
    (APTR)L_WriteConfigByte, (APTR)L_WriteConfigWord, (APTR)L_WriteConfigLong,    /* -120, -126, -132 */
    (APTR)L_Lock, (APTR)L_TryLock, (APTR)L_Unlock,                                /* -138, -144, -150 */
    (APTR)L_CheckBoard, (APTR)L_Nothing, (APTR)L_Nothing,                         /* -156, -162, -168 */
    (APTR)L_AddBridge, (APTR)L_Nothing, (APTR)L_Nothing, (APTR)L_Nothing, (APTR)L_Nothing,   /* -174 ... -198 */
    (APTR)L_Same,                                                                 /* -204 */
    (APTR)L_WriteConfigByteMask, (APTR)L_WriteConfigWordMask, (APTR)L_WriteConfigLongMask,   /* -210 ... -222 */
    (APTR)-1
};

static const ULONG init_table[] = {
    sizeof(struct CybBase), (ULONG)functions, 0, (ULONG)L_Init
};

extern const struct Resident cybpci_resident __attribute__((aligned(4)));
const struct Resident cybpci_resident = {
    RTC_MATCHWORD, (struct Resident *)&cybpci_resident, (APTR)(&cybpci_resident + 1),
    RTF_AUTOINIT | RTF_COLDSTART, LIB_VERSION, NT_LIBRARY, 0,
    (char *)lib_name, (char *)lib_id, (APTR)init_table
};
