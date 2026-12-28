/* keywest_i2c.h -- reads and writes on Apple's KeyWest I2C controllers (the ones in Uni-N and in the Mac I/O chip), by
 * polling, for Mac OS 9.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * KwXfer and KwWaitIsr are ported from Linux v6.12, arch/powerpc/platforms/powermac/low_i2c.c (kw_i2c_xfer,
 * kw_i2c_handle_interrupt and kw_i2c_wait_interrupt):
 *     Copyright (C) 2003-2005 Ben. Herrenschmidt (benh@kernel.crashing.org)
 * Changed for Mac OS 9 in December 2026 by UnexpectedBomb: one function that polls to the end, the waits measured in
 * the includer's ticks, a result for every way a transfer can end, a record of each step for the log, the text helpers.
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later
 * version. It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
 *
 * Reads are standard or combined, writes standard. Each step of a write follows the Linux order: the next data byte
 * goes into DATA before the interrupt bit is acknowledged, and a byte that is not acknowledged ends the transfer with
 * no STOP written (Linux's state_stop; its timeout path writes STOP if none comes).
 *
 * The includer defines, before including this file:
 *   UInt8, UInt16, UInt32, Boolean (true/false);
 *   struct KW, and UInt8 KwRd(const KW *, int reg), void KwWr(const KW *, int reg, UInt8 v);
 *   UInt32 KwTicks(void), a 60 Hz count;
 *   void LogF(const char *fmt, ...), one log line (at most 600 bytes; longer is cut).
 * and includes <string.h> and <stdio.h> (memset, snprintf).
 * Optionally KW_WAIT_TICKS, the waits' limit in KwTicks units (7 if not defined: 7 sixtieths, about 117 ms).
 * An includer that transfers at secondary interrupt level counts KwTicks in timebase units instead and defines
 * KW_WAIT_TICKS to match (CPU Speed and Keyboard Backlight Extension do): whether TickCount advances while a secondary
 * interrupt handler polls has not been measured, and a wait that never ends there would hang the Mac.
 */

#ifndef KEYWEST_I2C_H
#define KEYWEST_I2C_H

/* ---- small text helpers ----------------------------------------------------------------------------------- */

/* "name|name|..." for the set bits of v, from a table of 8 or 16 names (NULL = unnamed: shown as "bitN"). */
static void Flags(char *out, int cap, UInt32 v, const char *const *names, int nbits)
{
    int i, o = 0;
    out[0] = 0;
    for (i = 0; i < nbits; i++) {
        int w;
        if (!(v & (1UL << i))) continue;
        if (names[i]) w = snprintf(out + o, (size_t)(cap - o), "%s%s", o ? "|" : "", names[i]);
        else          w = snprintf(out + o, (size_t)(cap - o), "%sbit%d", o ? "|" : "", i);
        if (w < 0 || w >= cap - o) { out[cap - 1] = 0; return; }
        o += w;
    }
    if (o == 0) snprintf(out, (size_t)cap, "none");
}


/* ---- the controller ---------------------------------------------------------------------------------------- */

#define KW_MODE    0
#define KW_CONTROL 1
#define KW_STATUS  2
#define KW_ISR     3
#define KW_IER     4
#define KW_ADDR    5
#define KW_SUBADDR 6
#define KW_DATA    7

#define KW_RATE_100 0x00
#define KW_RATE_50  0x01
#define KW_RATE_25  0x02
#define KW_XM_STANDARD 0x04     /* START, address, data: no register byte                           */
#define KW_XM_STDSUB   0x08     /* START, address+W, register byte, data                            */
#define KW_XM_COMBINED 0x0C     /* START, address+W, register byte, RESTART, address+R, read        */

#define KW_CTL_AAK    0x01
#define KW_CTL_XADDR  0x02
#define KW_CTL_STOP   0x04
#define KW_CTL_XSTART 0x08

#define KW_ST_BUSY     0x01
#define KW_ST_LAST_AAK 0x02
#define KW_ST_LAST_RW  0x04
#define KW_ST_SDA      0x08
#define KW_ST_SCL      0x10

#define KW_IRQ_DATA  0x01
#define KW_IRQ_ADDR  0x02
#define KW_IRQ_STOP  0x04
#define KW_IRQ_START 0x08
#define KW_IRQ_MASK  0x0F

static const char *const kKwSt[8]  = { "BUSY", "LAST_AAK", "LAST_RW", "SDA", "SCL", 0, 0, 0 };
static const char *const kKwIrq[8] = { "DATA", "ADDR", "STOP", "START", 0, 0, 0, 0 };
static const char *const kKwCtl[8] = { "AAK", "XADDR", "STOP", "XSTART", 0, 0, 0, 0 };

static const char *KwRateName(int b)
{
    return b == 0 ? "100 kHz" : b == 1 ? "50 kHz" : b == 2 ? "25 kHz" : "rate code 3";
}
static const char *KwModeName(int b)
{
    return b == 0 ? "dumb" : b == 1 ? "standard" : b == 2 ? "standard+subaddress" : "combined";
}
static UInt8 KwRateBits(UInt32 khz) { return khz == 100 ? KW_RATE_100 : khz == 50 ? KW_RATE_50 : KW_RATE_25; }

enum { KWR_ACK = 0, KWR_TIMEOUT = -1, KWR_ADDR_NAK = -2, KWR_WRONG_STATE = -3, KWR_STEPS = -4, KWR_SHORT = -5,
       KWR_BUSY = -6, KWR_DATA_NAK = -7 };

static const char *KwResName(int r)
{
    switch (r) {
    case KWR_ACK:         return "ACK (every byte acknowledged, STOP seen)";
    case KWR_TIMEOUT:     return "TIMEOUT (no interrupt bit within about 117 ms)";
    case KWR_ADDR_NAK:    return "ADDRESS NAK (no device acknowledged the address)";
    case KWR_WRONG_STATE: return "WRONG STATE (interrupt bits out of order)";
    case KWR_STEPS:       return "TOO MANY STEPS";
    case KWR_SHORT:       return "EARLY STOP (the controller ended the transfer before every byte moved)";
    case KWR_BUSY:        return "BUS BUSY before the start";
    case KWR_DATA_NAK:    return "DATA NAK (a byte written was not acknowledged)";
    default:              return "?";
    }
}

#ifndef KW_WAIT_TICKS
#define KW_WAIT_TICKS 7         /* sixtieths of a second: about 117 ms */
#endif

#define KW_TRACE 24
typedef struct {
    int   result, steps, done;     /* done: data bytes written and acknowledged, or read                  */
    UInt8 stBefore;
    UInt8 isr[KW_TRACE], st[KW_TRACE];   /* every step: the interrupt bits, then STATUS                    */
} KWRes;

/* The first interrupt bit, or 0 after about 117 ms (low_i2c's kw_i2c_wait_interrupt waits about 1 s; one
 * byte at 25 kHz takes under 0.5 ms, so 117 ms only matters to a device that holds the clock). */
static UInt8 KwWaitIsr(const KW *k)
{
    UInt32 t0 = KwTicks();
    do {
        UInt8 isr = (UInt8)(KwRd(k, KW_ISR) & KW_IRQ_MASK);
        if (isr) return isr;
    } while (KwTicks() - t0 < (UInt32)(KW_WAIT_TICKS));
    return 0;
}

enum { KS_ADDR, KS_READ, KS_WRITE, KS_STOP, KS_IDLE };

/* One transfer on channel chan. rw 1: read len bytes into buf (xmode KW_XM_STANDARD, or KW_XM_COMBINED with
 * sub as the register byte); rw 0: write len bytes from buf (KW_XM_STANDARD). Returns r->result. */
static int KwXfer(const KW *k, int chan, UInt8 rate, UInt8 xmode, UInt8 addr7, int rw, UInt8 sub,
                  UInt8 *buf, int len, KWRes *r)
{
    int    state = KS_ADDR;
    UInt32 t0;
    memset(r, 0, sizeof(*r));
    r->stBefore = KwRd(k, KW_STATUS);
    t0 = KwTicks();
    while ((KwRd(k, KW_STATUS) & KW_ST_BUSY) && KwTicks() - t0 < (UInt32)(KW_WAIT_TICKS)) ;
    if (KwRd(k, KW_STATUS) & KW_ST_BUSY) { r->result = KWR_BUSY; return r->result; }

    KwWr(k, KW_ISR, KwRd(k, KW_ISR));                                  /* clear what is pending          */
    KwWr(k, KW_MODE, (UInt8)(rate | xmode | (chan << 4)));
    KwWr(k, KW_STATUS, 0);
    KwWr(k, KW_ADDR, (UInt8)((addr7 << 1) | (rw ? 1 : 0)));
    if (xmode == KW_XM_COMBINED || xmode == KW_XM_STDSUB) KwWr(k, KW_SUBADDR, sub);
    KwWr(k, KW_CONTROL, KW_CTL_XADDR);                                 /* start: send the address        */

    for (;;) {
        UInt8 isr = KwWaitIsr(k);
        UInt8 st  = KwRd(k, KW_STATUS);
        if (r->steps < KW_TRACE) { r->isr[r->steps] = isr; r->st[r->steps] = st; }
        r->steps++;
        if (isr == 0) {                                                /* low_i2c's timeout path         */
            if (state != KS_STOP) {
                KwWr(k, KW_CONTROL, KW_CTL_STOP);
                state = KS_STOP;
                if (!r->result) r->result = KWR_TIMEOUT;
                continue;
            }
            if (KwRd(k, KW_STATUS) & KW_ST_BUSY) KwWr(k, KW_STATUS, 0);
            if (!r->result) r->result = KWR_TIMEOUT;
            break;
        }
        if (isr & KW_IRQ_ADDR) {
            if (state != KS_ADDR) {
                KwWr(k, KW_CONTROL, KW_CTL_STOP);
                state = KS_STOP;
                if (!r->result) r->result = KWR_WRONG_STATE;
            } else if (!(st & KW_ST_LAST_AAK)) {
                state = KS_STOP;                                       /* address NAK: no STOP written   */
                r->result = KWR_ADDR_NAK;
            } else if (len == 0) {
                KwWr(k, KW_CONTROL, KW_CTL_STOP);
                state = KS_STOP;
            } else if (rw) {
                state = KS_READ;
                if (len > 1) KwWr(k, KW_CONTROL, KW_CTL_AAK);
            } else {
                state = KS_WRITE;
                KwWr(k, KW_DATA, *buf++);                              /* before ADDR is acknowledged    */
                len--;
            }
            KwWr(k, KW_ISR, KW_IRQ_ADDR);
        }
        if (isr & KW_IRQ_DATA) {
            if (state == KS_READ) {
                *buf++ = KwRd(k, KW_DATA);
                len--;
                r->done++;
                KwWr(k, KW_ISR, KW_IRQ_DATA);
                if (len == 0) state = KS_STOP;
                else if (len == 1) KwWr(k, KW_CONTROL, 0);             /* no acknowledge for the last   */
            } else if (state == KS_WRITE) {
                UInt8 ack = KwRd(k, KW_STATUS);
                if (!(ack & KW_ST_LAST_AAK)) {
                    state = KS_STOP;                                   /* data NAK: no STOP written      */
                    r->result = KWR_DATA_NAK;
                } else {
                    r->done++;                                         /* the byte just sent: ACK        */
                    if (len) { KwWr(k, KW_DATA, *buf++); len--; }
                    else { KwWr(k, KW_CONTROL, KW_CTL_STOP); state = KS_STOP; }
                }
                KwWr(k, KW_ISR, KW_IRQ_DATA);
            } else {
                KwWr(k, KW_ISR, KW_IRQ_DATA);
                if (state != KS_STOP) {
                    KwWr(k, KW_CONTROL, KW_CTL_STOP);
                    state = KS_STOP;
                    if (!r->result) r->result = KWR_WRONG_STATE;
                }
            }
        }
        if (isr & KW_IRQ_STOP) {
            KwWr(k, KW_ISR, KW_IRQ_STOP);
            if (state != KS_STOP && !r->result) r->result = KWR_SHORT;   /* Linux: WRONG_STATE, -EIO */
            state = KS_IDLE;
            break;
        }
        if (isr & KW_IRQ_START) KwWr(k, KW_ISR, KW_IRQ_START);
        if (r->steps > 64) { r->result = KWR_STEPS; break; }
    }
    if (r->result == KWR_ACK && len != 0) r->result = KWR_SHORT;
    return r->result;
}

/* One line for the result, one for the steps (each step's interrupt bits and STATUS, decoded). */
static void KwLog(const char *ind, const char *what, int chan, UInt8 rate, UInt8 xmode, const KWRes *r,
                  const UInt8 *data, int n)
{
    char d[64], steps[420], f1[48], f2[64];
    int  i, o = 0;
    d[0] = 0;
    for (i = 0; i < n && o < (int)sizeof(d) - 4; i++) {
        int w = snprintf(d + o, sizeof(d) - (size_t)o, " %02X", data[i]);
        if (w < 0) break;
        o += w;
    }
    Flags(f2, (int)sizeof(f2), r->stBefore, kKwSt, 8);
    LogF("%s%s: channel %d, %s, %s: %s; %d data byte(s) moved; STATUS before 0x%02X (%s)", ind, what, chan,
         KwRateName(rate), KwModeName((xmode >> 2) & 3), KwResName(r->result), r->done, r->stBefore, f2);
    if (n) LogF("%s  bytes:%s", ind, d);
    o = 0; steps[0] = 0;
    for (i = 0; i < r->steps && i < KW_TRACE; i++) {
        int w;
        Flags(f1, (int)sizeof(f1), r->isr[i], kKwIrq, 8);
        Flags(f2, (int)sizeof(f2), r->st[i], kKwSt, 8);
        w = snprintf(steps + o, sizeof(steps) - (size_t)o, "%s%d: %s / %s", i ? "; " : "", i + 1,
                     r->isr[i] ? f1 : "(none)", f2);
        if (w < 0 || w >= (int)sizeof(steps) - o) { steps[sizeof(steps) - 1] = 0; break; }
        o += w;
    }
    LogF("%s  steps (interrupt bits / STATUS): %s%s", ind, steps, r->steps > KW_TRACE ? "; ..." : "");
}

/* The controller's registers but DATA, read in one go: the app holds its exception handler around this and
 * logs afterwards, so no Toolbox call runs with the handler in. */
static void KwReadRegs(const KW *k, UInt8 r[7])
{
    int i;
    for (i = 0; i < 7; i++) r[i] = KwRd(k, i);
}

static void KwSnapshot(const UInt8 r[7], const char *ind)
{
    UInt8 mode = r[KW_MODE], ctl = r[KW_CONTROL], st = r[KW_STATUS];
    UInt8 isr = r[KW_ISR], ier = r[KW_IER], ad = r[KW_ADDR], sub = r[KW_SUBADDR];
    char  fc[48], fs[64], fi[48], fe[48];
    Flags(fc, (int)sizeof(fc), ctl, kKwCtl, 8);
    Flags(fs, (int)sizeof(fs), st, kKwSt, 8);
    Flags(fi, (int)sizeof(fi), isr, kKwIrq, 8);
    Flags(fe, (int)sizeof(fe), ier, kKwIrq, 8);
    LogF("%sMODE    0x%02X: %s, %s, channel %d", ind, mode, KwRateName(mode & 3), KwModeName((mode >> 2) & 3), mode >> 4);
    LogF("%sCONTROL 0x%02X: %s", ind, ctl, fc);
    LogF("%sSTATUS  0x%02X: %s", ind, st, fs);
    LogF("%sISR     0x%02X: %s", ind, isr, fi);
    LogF("%sIER     0x%02X: %s%s", ind, ier, fe,
         (ier & KW_IRQ_MASK) ? "  <-- interrupts on: some driver runs this controller by interrupt" : "");
    LogF("%sADDR    0x%02X: last device 0x%02X, %s;  SUBADDR 0x%02X", ind, ad, ad >> 1, (ad & 1) ? "read" : "write", sub);
}

#endif
