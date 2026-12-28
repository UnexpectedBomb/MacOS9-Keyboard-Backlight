/* kbdlight_logic.h -- the parts of Keyboard Light that need neither the Toolbox nor the hardware. The extension
 * (kbdlight_resident.c) and its host test (sim/test_logic.c) both include this file, so the test runs this very
 * text. Written 2026-12-17 for run 42.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   1. The keys. The PowerBook's buttons device (ADB handler 0x1F; address 7 on the AlBook, run 41) sends two
 *      data bytes per packet, each a button code with bit 7 set on release and 0xFF for "no button" (Apple's
 *      routine reads both: move.b 1(a0),d1 / move.b 2(a0),-(sp), run 41 record). Linux adbhid.c (handler 0x1F)
 *      names the keyboard light's codes: 0x0D toggle, 0x0E down, 0x0F up (0x7F/0xFF: the keypad overlay, which
 *      shares the low nibble 0xF). Only exact key-down codes count; everything else is someone else's.
 *   2. The level. 0 (off) to 255 (full). The light's controller (the LMU, KeyWest channel 0, address 0x42) takes
 *      three bytes: 0x01, level >> 4, (level & 0x0F) << 4 (pommed 1.39, pbbuttonsd 0.7.9, Paul Collins's 2006
 *      kblevel; run 41: 01 08 00 = half and 01 0F F0 = full took). The keys step through 17 levels: 0, 16, 32,
 *      ..., 240, 255. Toggle turns the light off, or back on to the level it had.
 *   3. The quiet gap. Run 41's OFF was acknowledged and not obeyed; it was the only write another transfer
 *      followed within 3 s (two reads of the same controller, milliseconds later). So every write here is
 *      followed by at least KL_GAP ticks with nothing else on the bus from this extension, and the extension
 *      never reads the LMU. Keys pressed inside a gap are not lost: the level they ask for is written when the
 *      gap ends (only the newest level is written).
 *
 * The includer defines UInt8, UInt32, Boolean (true/false) before including this file.
 */
#ifndef KBDLIGHT_LOGIC_H
#define KBDLIGHT_LOGIC_H

#define KL_FULL        255
#define KL_STEP        16
#define KL_DEFAULT_ON  128      /* what toggle turns on to when the light has not been on yet: half (run 41)   */
#define KL_GAP         15       /* ticks (250 ms) with nothing from us on the bus after every write              */
#define KL_TRIES       3        /* writes of one level before the extension waits for the next key            */

enum { KL_CMD_NONE = 0, KL_CMD_TOGGLE, KL_CMD_DOWN, KL_CMD_UP };

typedef struct { UInt8 toggle, down, up; } KlCodes;

static const char *KlCmdName(int c)
{
    return c == KL_CMD_TOGGLE ? "toggle" : c == KL_CMD_DOWN ? "down" : c == KL_CMD_UP ? "up" : "-";
}

/* One data byte of a packet: the light command it is, or KL_CMD_NONE (a release, no button, another button). */
static int KlCommand(UInt8 b, const KlCodes *c)
{
    if (b & 0x80) return KL_CMD_NONE;
    if (b == c->toggle) return KL_CMD_TOGGLE;
    if (b == c->down) return KL_CMD_DOWN;
    if (b == c->up) return KL_CMD_UP;
    return KL_CMD_NONE;
}

/* The next level up or down the 17-step scale; a level between steps goes to the next step in that direction. */
static int KlStepUp(int v)
{
    if (v < 0) v = 0;
    if (v >= 240) return KL_FULL;
    return (v / KL_STEP + 1) * KL_STEP;
}
static int KlStepDown(int v)
{
    if (v <= KL_STEP) return 0;
    if (v > 240) return 240;
    return ((v - 1) / KL_STEP) * KL_STEP;
}

typedef struct {
    int target;     /* the level the keys ask for: 0-255                          */
    int lastOn;     /* the level toggle turns the light back on to: 1-255         */
} KlState;

static void KlApply(KlState *s, int cmd)
{
    switch (cmd) {
    case KL_CMD_UP:
        s->target = KlStepUp(s->target);
        s->lastOn = s->target;
        break;
    case KL_CMD_DOWN:
        s->target = KlStepDown(s->target);
        if (s->target) s->lastOn = s->target;
        break;
    case KL_CMD_TOGGLE:
        if (s->target) { s->lastOn = s->target; s->target = 0; }
        else s->target = s->lastOn > 0 ? s->lastOn : KL_DEFAULT_ON;
        break;
    default:
        break;
    }
}

/* The three bytes that set a level. */
static void KlBytes(int level, UInt8 out[3])
{
    out[0] = 0x01;
    out[1] = (UInt8)((level >> 4) & 0x0F);
    out[2] = (UInt8)((level & 0x0F) << 4);
}

/* Whether the task-level pass writes now.
 *   target   the level asked for; written: the level last written and acknowledged (-1: none yet);
 *   force    write even if target == written (the first pass after the load, the first after a wake);
 *   hold     true after KL_TRIES failed writes of one level: nothing is written until the next key;
 *   now, last  60 Hz ticks; last = the end of this extension's last transfer (haveLast false: none yet).
 * Returns 1: write now. 0 with *wait 0: nothing to write. 0 with *wait > 0: write in *wait ticks. */
static int KlDue(int target, int written, Boolean force, Boolean hold, UInt32 now, UInt32 last, Boolean haveLast,
                 UInt32 *wait)
{
    *wait = 0;
    if (hold) return 0;
    if (!force && target == written) return 0;
    if (haveLast && now - last < (UInt32)KL_GAP) {
        *wait = (UInt32)KL_GAP - (now - last);
        return 0;
    }
    return 1;
}

/* 4. The popup's bar (0.2d1, run 43). OS 9's level popup (the one of the volume keys) shows a level in 25 steps of
 *    4 % on a 0-100 progress bar: SetControlValue(bar, q * 4), q = level x 25 / max rounded to the nearest, a
 *    fraction above one half going up, then held to 0-25 (the Button Manager's engine, 'bmgr' 3 and 'bfdf' 3 of the
 *    9.2.2 System). Here max = KL_FULL (255, odd, so no level lands exactly on a half). Each of the keys' 17 levels
 *    gets its own step: 0 2 3 5 6 8 9 11 13 14 16 17 19 20 22 24 25. */
#define KL_POP_STEPS 25
static int KlBarQ(int level)
{
    int n, q, r;
    if (level <= 0) return 0;
    if (level >= KL_FULL) return KL_POP_STEPS;
    n = level * KL_POP_STEPS;
    q = n / KL_FULL;
    r = n % KL_FULL;
    if (2 * r > KL_FULL) q++;
    return q;
}

/* 5. The buttons that bring up Apple's own popup. A press of one hides this extension's popup at once: both sit at
 *    the same place, and a window nobody redraws must not be left under or over the other one. The AlBook's codes
 *    (run 42, logged): F1 0x0A brightness down, F2 0x09 brightness up, F3 0x08 mute, F4 0x07 volume down, F5 0x06
 *    volume up. Linux adbhid.c's 0x01-0x03 (mute, volume down, volume up) cover the other PowerBooks. (Unused in
 *    QEMU's build, whose keyboard stands in: there these codes are letter keys.) */
static Boolean KlOtherPopupKey(UInt8 b) __attribute__((unused));
static Boolean KlOtherPopupKey(UInt8 b)
{
    if (b & 0x80) return false;
    return (b >= 0x01 && b <= 0x03) || (b >= 0x06 && b <= 0x0A);
}

#endif
