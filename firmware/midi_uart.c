/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* MIDI IN on the TRS jack, from fm1-base's device/midi_uart.c (MPL-2.0; ported from Felucca 1.0): PH8 -> input
 * channel 1 -> UART1 RX, 31250 baud, RX DMA into a 128-byte ring, polled from the TIMER5 ISR outside the render, the
 * same context as usb_poll. Channel messages and Clock / Start / Continue / Stop go into usb.c's midi_in_q beside
 * USB's, as USB-MIDI packets (CIN = status >> 4) on cable 1 with source 2; other system messages and SysEx are
 * ignored (no SysEx -> UBOOT from the jack).
 * Evenkeel's changes: midi_enqueue (this BSP's ring, with its source and overflow handling) in place of um_put;
 * no FELUCCA_MIDI_STAMP. The jack is always on: it is an input, nothing to set. */
#include "fm1_uart.h"

#define UM_RING 128u
#define UM_MARK 0xFDu           /* an undefined real-time byte, never sent: a slot the parser has taken */
static volatile uint8_t um_ring[UM_RING] __attribute__((aligned(16)));
static struct {
    uint32_t rd, pend;
    uint32_t bytes, drops, msgs, missed;
    uint8_t st, need, got, d0, sysex;
} um;

static void um_put(uint32_t pkt)
{
    if (midi_enqueue(pkt | 0x10u, 2u)) um.msgs++; else um.drops++;
}

static void uart_midi_init(void)                   /* before TIMER5 starts: PORTH read-modify-write */
{
    for (uint32_t i = 0; i < UM_RING; i++) um_ring[i] = UM_MARK;
    fm1_uart1_midi_init(um_ring, UM_RING);
}

static uint32_t um_len(uint32_t s) { return (s & 0xE0u) == 0xC0u ? 1u : 2u; }   /* Cx Dx: 1, else 2 */

static void um_byte(uint32_t b)
{
    if (b >= 0xF8u) {                              /* real time: any time, keeps running status */
        if (b == 0xF8u || b == 0xFAu || b == 0xFBu || b == 0xFCu) um_put(0xFu | b << 8);
        return;
    }
    if (b & 0x80u) {
        um.sysex = b == 0xF0u;
        um.st = b < 0xF0u ? (uint8_t)b : 0;        /* system common / SysEx end running status */
        um.need = (uint8_t)um_len(b);
        um.got = 0;
        return;
    }
    if (um.sysex || !um.st) return;
    if (um.need == 2u && !um.got) { um.d0 = (uint8_t)b; um.got = 1; return; }
    const uint32_t d1 = um.need == 2u ? um.d0 : b, d2 = um.need == 2u ? b : 0u;
    um.got = 0;
    um_put((um.st >> 4) | (uint32_t)um.st << 8 | d1 << 16 | d2 << 24);
}

static void uart_midi_take(uint32_t n)
{
    um.pend += n;
    if (um.pend > UM_RING) {                       /* the DMA lapped us: wait for a whole new status */
        um.drops += um.pend - UM_RING;
        um.rd = (um.rd + um.pend - UM_RING) & (UM_RING - 1u);
        um.pend = UM_RING;
        um.st = um.got = um.sysex = 0;
    }
    while (um.pend) {
        um_byte(um_ring[um.rd]);
        um_ring[um.rd] = UM_MARK;
        um.rd = (um.rd + 1u) & (UM_RING - 1u);
        um.pend--;
        um.bytes++;
    }
}

/* The DMA's count can miss a byte (seen on an FM-1): a slot written with nothing counted, at two polls in a row, is
 * such a byte: take it (fm1-base's um_lost) */
static uint32_t um_lost(uint32_t n)
{
    static uint8_t seen;
    if (n || um_ring[um.rd] == UM_MARK) { seen = 0; return n; }
    seen ^= 1u;
    if (seen) return 0;
    um.missed++;
    return 1;
}

static void uart_midi_poll(void) { uart_midi_take(um_lost(fm1_uart1_rx_take())); }   /* TIMER5, outside the render */
