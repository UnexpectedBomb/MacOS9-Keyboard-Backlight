/* test_logic.c -- host test of kbdlight_logic.h (the very text the extension compiles).
 *   cc -Wall -Wextra -O1 -o test_logic test_logic.c && ./test_logic
 * Written 2026-12-17. Exit status 0 = every check passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char UInt8;
typedef unsigned int  UInt32;
typedef unsigned char Boolean;
#define true  1
#define false 0

#include "../kbdlight_logic.h"

static int gFails, gChecks;
#define CHECK(cond, ...) do { gChecks++; if (!(cond)) { gFails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                              printf(__VA_ARGS__); printf("\n"); } } while (0)

static const KlCodes kAlBook = { 0x0D, 0x0E, 0x0F };

static void TestDecode(void)
{
    int b, n = 0;
    for (b = 0; b < 256; b++) {
        int c = KlCommand((UInt8)b, &kAlBook);
        int want = b == 0x0D ? KL_CMD_TOGGLE : b == 0x0E ? KL_CMD_DOWN : b == 0x0F ? KL_CMD_UP : KL_CMD_NONE;
        CHECK(c == want, "byte 0x%02X decodes to %s, expected %s", b, KlCmdName(c), KlCmdName(want));
        if (c != KL_CMD_NONE) n++;
    }
    CHECK(n == 3, "%d byte values are light commands, expected 3", n);
}

static void TestSteps(void)
{
    static const int up[] = { 16, 32, 48, 64, 80, 96, 112, 128, 144, 160, 176, 192, 208, 224, 240, 255, 255 };
    static const int dn[] = { 240, 224, 208, 192, 176, 160, 144, 128, 112, 96, 80, 64, 48, 32, 16, 0, 0 };
    int v = 0, i;
    for (i = 0; i < 17; i++) { v = KlStepUp(v); CHECK(v == up[i], "step up %d: %d, expected %d", i + 1, v, up[i]); }
    v = 255;
    for (i = 0; i < 17; i++) { v = KlStepDown(v); CHECK(v == dn[i], "step down %d: %d, expected %d", i + 1, v, dn[i]); }
    CHECK(KlStepUp(100) == 112 && KlStepDown(100) == 96, "between steps: up 100 -> %d, down 100 -> %d",
          KlStepUp(100), KlStepDown(100));
    CHECK(KlStepUp(-5) == 16, "up from below 0 -> %d", KlStepUp(-5));
    CHECK(KlStepDown(250) == 240 && KlStepDown(241) == 240 && KlStepDown(17) == 16 && KlStepDown(1) == 0,
          "down from 250/241/17/1 -> %d/%d/%d/%d", KlStepDown(250), KlStepDown(241), KlStepDown(17), KlStepDown(1));
    for (v = 0; v <= 255; v++) {
        int u = KlStepUp(v), d = KlStepDown(v);
        CHECK(u >= 0 && u <= 255 && d >= 0 && d <= 255, "level %d steps out of range: %d, %d", v, u, d);
        CHECK(v == 255 ? u == 255 : u > v, "up from %d -> %d does not rise", v, u);
        CHECK(v == 0 ? d == 0 : d < v, "down from %d -> %d does not fall", v, d);
    }
}

static void TestBytes(void)
{
    static const struct { int lv; UInt8 b[3]; } t[] = {
        { 0, { 1, 0x00, 0x00 } }, { 16, { 1, 0x01, 0x00 } }, { 128, { 1, 0x08, 0x00 } },
        { 240, { 1, 0x0F, 0x00 } }, { 255, { 1, 0x0F, 0xF0 } }, { 0x5A, { 1, 0x05, 0xA0 } } };
    size_t i;
    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        UInt8 b[3];
        KlBytes(t[i].lv, b);
        CHECK(!memcmp(b, t[i].b, 3), "level %d -> %02X %02X %02X, expected %02X %02X %02X", t[i].lv, b[0], b[1], b[2],
              t[i].b[0], t[i].b[1], t[i].b[2]);
    }
}

/* The run sheet's key sequence, from the level the extension writes at load (0). */
static void TestSheet(void)
{
    KlState s = { 0, KL_DEFAULT_ON };
    static const struct { int cmd, target; } t[] = {
        { KL_CMD_UP, 16 }, { KL_CMD_UP, 32 }, { KL_CMD_UP, 48 },          /* F10 three times */
        { KL_CMD_DOWN, 32 },                                                /* F9 */
        { KL_CMD_TOGGLE, 0 }, { KL_CMD_TOGGLE, 32 },                        /* F8, F8 */
        { KL_CMD_DOWN, 16 }, { KL_CMD_DOWN, 0 }, { KL_CMD_DOWN, 0 },        /* F9 to off, and once more */
        { KL_CMD_TOGGLE, 16 }, { KL_CMD_TOGGLE, 0 } };                      /* F8 on to the last level, F8 off */
    size_t i;
    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        KlApply(&s, t[i].cmd);
        CHECK(s.target == t[i].target, "sheet step %u (%s): %d, expected %d", (unsigned)i + 1, KlCmdName(t[i].cmd),
              s.target, t[i].target);
    }
    s.target = 0; s.lastOn = KL_DEFAULT_ON;
    KlApply(&s, KL_CMD_TOGGLE);
    CHECK(s.target == 128, "the first toggle from off: %d, expected 128 (half)", s.target);
    KlApply(&s, KL_CMD_NONE);
    CHECK(s.target == 128, "KL_CMD_NONE changed the level to %d", s.target);
}

static void TestDue(void)
{
    UInt32 w;
    CHECK(KlDue(0, -1, true, false, 100, 0, false, &w) == 1 && w == 0, "the first forced write is not due");
    CHECK(KlDue(0, 0, false, false, 200, 100, true, &w) == 0 && w == 0, "an unchanged level is due");
    CHECK(KlDue(16, 0, false, false, 105, 100, true, &w) == 0 && w == KL_GAP - 5, "inside the gap: wait %u", w);
    CHECK(KlDue(16, 0, false, false, 100 + KL_GAP, 100, true, &w) == 1, "at the gap's end it is not due");
    CHECK(KlDue(16, 0, false, true, 500, 100, true, &w) == 0 && w == 0, "held, but due");
    CHECK(KlDue(16, 0, false, false, 3, 0xFFFFFFF8u, true, &w) == 0 && w == KL_GAP - 11, "tick wrap: wait %u", w);
}

/* Random key bursts through a model of the task-level pass: every write at least KL_GAP after the one before,
 * every write a change (but the forced first), and the last write the level the keys asked for last. */
static void TestScheduler(void)
{
    unsigned seed = 12345;
    int run;
    for (run = 0; run < 2000; run++) {
        KlState s = { 0, KL_DEFAULT_ON };
        int written = -1, writes = 0, nkeys = 1 + (int)(seed % 40), k = 0;
        UInt32 now = 1000, last = 0, nextKey = 1000, wake = 0;
        Boolean force = true, haveLast = false;
        seed = seed * 1103515245u + 12345u;
        while (k < nkeys || wake) {
            UInt32 w;
            if (k < nkeys && now >= nextKey) {
                seed = seed * 1103515245u + 12345u;
                KlApply(&s, 1 + (int)((seed >> 8) % 3));
                k++;
                seed = seed * 1103515245u + 12345u;
                nextKey = now + 1 + (seed >> 8) % 40;          /* keys 1-40 ticks apart: many inside a gap */
            }
            if (KlDue(s.target, written, force, false, now, last, haveLast, &w)) {
                CHECK(!haveLast || now - last >= KL_GAP, "run %d: a write %u ticks after the last", run, now - last);
                CHECK(force || s.target != written, "run %d: an unforced write of an unchanged level", run);
                written = s.target; last = now; haveLast = true; force = false; writes++;
                wake = 0;
            } else if (w) wake = now + w;
            else wake = 0;
            now++;
        }
        CHECK(written == s.target, "run %d: the last write %d, the keys asked for %d", run, written, s.target);
        CHECK(writes >= 1, "run %d: no write at all", run);
    }
}

/* The popup's bar: every level against a second derivation in floating point (round to nearest; 255 is odd, so
 * level x 25 / 255 never lands on a half), held to 0-25, never going down as the level goes up; and every key
 * level moves the bar (one press, one visible step). */
static void TestBar(void)
{
    int lv, prev = -1, k;
    static const int kKeyLevels[17] = { 0, 16, 32, 48, 64, 80, 96, 112, 128, 144, 160, 176, 192, 208, 224, 240, 255 };
    static const int kWant[17] = { 0, 2, 3, 5, 6, 8, 9, 11, 13, 14, 16, 17, 19, 20, 22, 24, 25 };
    for (lv = -5; lv <= 300; lv++) {
        int q = KlBarQ(lv), c = lv < 0 ? 0 : lv > 255 ? 255 : lv;
        int want = (int)((double)c * 25.0 / 255.0 + 0.5);
        double frac = (double)c * 25.0 / 255.0 - (double)(int)((double)c * 25.0 / 255.0);
        CHECK(frac < 0.4999 || frac > 0.5001, "level %d lands on a half (%f)", c, frac);
        CHECK(q == want, "level %d: bar step %d, expected %d", lv, q, want);
        CHECK(q >= 0 && q <= KL_POP_STEPS, "level %d: bar step %d out of 0-25", lv, q);
        CHECK(q >= prev, "level %d: bar step %d below the step before (%d)", lv, q, prev);
        prev = q;
    }
    for (k = 0; k < 17; k++) {
        CHECK(KlBarQ(kKeyLevels[k]) == kWant[k], "key level %d: bar step %d, expected %d", kKeyLevels[k],
              KlBarQ(kKeyLevels[k]), kWant[k]);
        if (k) CHECK(KlBarQ(kKeyLevels[k]) > KlBarQ(kKeyLevels[k - 1]), "key level %d does not move the bar",
                     kKeyLevels[k]);
    }
    /* The key levels the steps produce are the ones above. */
    {
        KlState s = { 0, 0 };
        for (k = 1; k < 17; k++) {
            KlApply(&s, KL_CMD_UP);
            CHECK(s.target == kKeyLevels[k], "up #%d: level %d, expected %d", k, s.target, kKeyLevels[k]);
        }
    }
}

/* The buttons whose popup is Apple's: exactly the presses of 0x01-0x03 and 0x06-0x0A; never a release, a light key,
 * "no button" or the keypad overlay. */
static void TestOtherPopupKey(void)
{
    int b;
    for (b = 0; b < 256; b++) {
        int want = (b >= 0x01 && b <= 0x03) || (b >= 0x06 && b <= 0x0A);
        CHECK(KlOtherPopupKey((UInt8)b) == want, "byte 0x%02X: other popup %d, expected %d", b,
              KlOtherPopupKey((UInt8)b), want);
        if (KlOtherPopupKey((UInt8)b)) CHECK(KlCommand((UInt8)b, &kAlBook) == KL_CMD_NONE,
                                             "byte 0x%02X is both a light key and another popup's", b);
    }
}

int main(void)
{
    TestDecode();
    TestSteps();
    TestBytes();
    TestSheet();
    TestDue();
    TestScheduler();
    TestBar();
    TestOtherPopupKey();
    printf("%s: %d checks, %d failed\n", gFails ? "FAILED" : "ALL PASS", gChecks, gFails);
    return gFails ? 1 : 0;
}
