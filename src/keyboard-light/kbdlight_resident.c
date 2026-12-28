/*
 * kbdlight_resident.c -- Keyboard Light, part 2 of 2: the resident PowerPC fragment. Written 2026-12-17 (run 42);
 * the level popup added the same day (0.2d1, run 43).
 * SPDX-License-Identifier: GPL-2.0-or-later (the KeyWest code it includes is ported from Linux: keywest_i2c.h)
 *
 * WHAT IT DOES. The AlBook's keyboard light keys (F8 toggle, F9 down, F10 up, without fn) reach OS 9 as button
 * codes from the PowerBook buttons device (ADB handler 0x1F, address 7: run 41), whose routine (Apple's, in the
 * System heap) makes nothing of them. This extension puts its own routine in front of Apple's: every packet goes on
 * to Apple's routine exactly as before (brightness, volume and the rest are untouched), and a copy goes into a ring.
 * At task level (a Notification Manager response) the extension decodes the copy (kbdlight_logic.h) and sets the
 * light by writing its controller (the LMU: KeyWest I2C channel 0, address 0x42) with polled KeyWest code ported from
 * Linux (../keywest/keywest_i2c.h; run 41's writes took).
 *
 * SHAPE (the vehicle of NECQuiet and Sleep Assistant): the 68K INIT (kbdlight_init.c) writes the log's banner, then
 * Mixed-Mode-calls InstallMe, which NewPtrSys-copies this PEF and InstallDriverFromMemory's it; that calls
 * DoDriverIO(kInitialize) INSIDE the resident copy, where everything is installed. The two copies have separate
 * globals; every writer appends to one file and closes it again, so none holds it open.
 *
 * EXECUTION LEVELS (irq-audit.py checks the call graph; re-run it after any change that moves work):
 *   KlSvc       ADB service routine: interrupt level (the PMU's ADB interrupt). Memory, the chain, PostNM.
 *   KlChkTask   Time Manager, every 2 s: interrupt level. GetADBInfo (a table read) and PostNM.
 *   KlGapTask   Time Manager, one-shot: interrupt level. PostNM.
 *   KlPopTask, KlPopWaitTask   Time Manager, one-shot (the popup's time is up; a retry): interrupt level. PostNM.
 *   KlJadb      the JADBProc hook, inside ADBReInit (every deep-sleep wake): counters and PostNM only.
 *   PostNM      any level: CompareAndSwap, then NMInstall (callable at interrupt time; Sleep Assistant's way).
 *   KlXferSih   (0.2d2) the LMU write's transfer: SECONDARY INTERRUPT LEVEL, by CallSecondaryInterruptHandler2 from
 *               the NM response's WriteLevel. The controller is shared: CPU Speed 0.1d4 reads the ADT7460 on it from
 *               a secondary interrupt handler its 100 ms tick queues (so a game cannot hold its heat brake off), and
 *               the CPU temperature module's test build 1.9t1 reads it the same way (with VM off). OS 9 runs one
 *               such handler at a time, so no two transfers interleave. Its waits are timed by UpTime, not
 *               TickCount. No log line in it.
 *   everything else, and every log line: TASK LEVEL (kInitialize at INIT time, InstallMe, the NM response). At INIT
 *               time KwReadRegs only reads registers, before CPU Speed (a control panel, loaded after the Extensions
 *               folder) has a tick to queue anything.
 *
 * THE LEVEL POPUP (0.2d1, run 43), as when the volume and brightness keys are pressed. A copy of
 * OS 9's own, drawn the way the Button Manager's engine draws it ('bmgr' 3 of the 9.2.2 System, read 2026-12-17),
 * call for call: a 200 x 52 NewFeaturesDialog (dBoxProc, theme background) in a window
 * layer of its own made in the root layer, at the bottom center of the main screen; SetThemeTextColor (the dialog's),
 * the label in the system font with TETextBox, a 32 x 32 icon at each end, and an Appearance progress bar of 0-100 at
 * q x 4 (kbdlight_logic.h, KlBarQ). It goes 75 ticks after the last light key, as Apple's volume popup does, with
 * its layer. Kept from Apple's: no popup when Gestalt 'SAVR' bit 1 is set or the menu bar is hidden (a full-screen
 * game). Added here: drawing only in the front application's pass (the NM response can run in any process's; a
 * faceless one has no QuickDraw), the main screen set as the current device while drawing (an application may have
 * left an offscreen one current), a press of a button whose popup is Apple's hides this one at once, and
 * DisposeDialog where the engine calls DisposeWindow on the dialog (it frees the dialog's own records too). The icons
 * are the extension's ('icl8' and 'ICN#' 128 dim, 129 bright, drawn by make-icons.py), copied into the system heap at
 * start-up, since the extension's file closes after INIT time.
 *
 * WHAT ADBReInit DOES TO THE HOOK (Apple's ADBMgr.a, read 2026-12-17): ReInit clears the whole device table and
 * InitDevT rebuilds it, then InitADBDrvr installs fresh routines from the 'ADBS' resources, at new addresses. So a
 * wake leaves our routine out of the table (nothing reaches the old chain through it), and the JADBProc post-call
 * (or, if that is ever skipped, the 2 s check) has the next task-level pass put it back in front of the new one.
 *
 * THE QUIET GAP. Run 41's OFF write was acknowledged and not obeyed; it was the only write that another transfer
 * (reads of the same controller) followed within 3 s. So this extension never reads the LMU, and after every write
 * it leaves the bus alone for KL_GAP ticks; keys inside a gap are applied when it ends (kbdlight_logic.h).
 *
 * AT LOAD the light is written OFF (level 0), from the first task-level pass, so the extension's level and the
 * light's agree from the start (OS 9 by itself always leaves it off). After every re-hook (every
 * deep-sleep wake) the level is written again.
 *
 * KL_QTEST (QEMU only, never on a Mac): QEMU has no light controller and no buttons device, so the ADB keyboard
 * (address 2) stands in: keypad 1, 2 and 3 (key codes 0x53, 0x54, 0x55) are toggle, down and up, the LMU writes are
 * simulated (logged, not sent), and keypad 0 (0x52) runs ADBReInit from the next task-level pass, as a wake does.
 * (Not F8, F9, F10: the QEMU image's Hot Function Keys open a modal "Assign F10 key" dialog, which then takes every
 * key; QEMU run of 2026-12-17.) The QTEST build also proves the chain packet by packet: right after the keyboard's
 * own routine returns, KlSvc reads that key's KeyMap bit (0x174), which the routine sets on down and clears on up.
 */
#include <MacTypes.h>
#include <MacMemory.h>
#include <Resources.h>
#include <OSUtils.h>
#include <Devices.h>
#include <DriverServices.h>
#include <NameRegistry.h>
#include <CodeFragments.h>
#include <Timer.h>
#include <MixedMode.h>
#include <Files.h>
#include <Folders.h>
#include <Errors.h>
#include <Notification.h>
#include <DeskBus.h>
#include <DateTimeUtils.h>
#include <Script.h>
#include <Quickdraw.h>
#include <MacWindows.h>
#include <Dialogs.h>
#include <Controls.h>
#include <ControlDefinitions.h>
#include <TextEdit.h>
#include <Icons.h>
#include <Gestalt.h>
#include <Processes.h>
#include <Appearance.h>                                 /* constants only: its calls go through their traps */
#include <Patches.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <stddef.h>

#include "kbdlight_ver.h"

/* The 68K layouts the ADB and Time Manager traps read and write (DeskBus.h packs to 2 under Retro68: checked here,
 * not assumed; gcc ignores "align=mac68k" but honours the pack(push, 2) those headers use). */
_Static_assert(offsetof(ADBDataBlock, dbServiceRtPtr) == 2 && offsetof(ADBDataBlock, dbDataAreaAddr) == 6
               && sizeof(ADBDataBlock) == 10, "ADBDataBlock is not the 68K layout");
_Static_assert(offsetof(ADBSetInfoBlock, siDataAreaAddr) == 4 && sizeof(ADBSetInfoBlock) == 8,
               "ADBSetInfoBlock is not the 68K layout");
_Static_assert(offsetof(TMTask, tmAddr) == 6 && offsetof(TMTask, tmCount) == 10, "TMTask is not the 68K layout");
_Static_assert(offsetof(NMRec, nmResp) == 28 && offsetof(NMRec, nmRefCon) == 32 && sizeof(NMRec) == 36,
               "NMRec is not the 68K layout");

#define LowTicks()  (*(volatile UInt32 *)0x16A)        /* the 60 Hz count; a plain memory read at any level */
#define kJADBProc   ((volatile UInt32 *)0x06B8)        /* ADBReInit calls it with D0 = 0 before, 1 after   */

/* ---------------------------------------------------------------------------------------------- the log ---- */
/* TASK LEVEL ONLY. Lines collect in a buffer; LogFlush appends them to "Keyboard Light Log" in the System Folder and
 * closes it. The 68K INIT writes each startup's "===" banner (and starts the file over past 2 MB); read from the
 * LAST banner. The file never passes 10 MB (the project's cap): past that nothing more is written. */
#define kLogMax   10000000L
static char    gLog[16 * 1024];
static long    gLogLen;
static Boolean gLogCapped;
static short   gLogVRef;
static long    gLogDir;
static Boolean gLogReady;

static Boolean LogFolder(void)
{
    if (gLogReady) return true;
    if (FindFolder(kOnSystemDisk, kSystemFolderType, kDontCreateFolder, &gLogVRef, &gLogDir) != noErr) return false;
    gLogReady = true;
    return true;
}

static void LogFlush(void)
{
    FSSpec sp; short ref; long n, eof = 0; OSErr e;
    if (gLogLen == 0 || gLogCapped) { gLogLen = 0; return; }
    if (!LogFolder()) return;
    e = FSMakeFSSpec(gLogVRef, gLogDir, "\p" KL_LOG_NAME, &sp);
    if (e == fnfErr) e = FSpCreate(&sp, 'ttxt', 'TEXT', smSystemScript);
    if (e != noErr && e != dupFNErr) return;
    if (FSpOpenDF(&sp, fsRdWrPerm, &ref) != noErr) return;
    if (GetEOF(ref, &eof) != noErr) eof = 0;
    if (eof + gLogLen > kLogMax) {
        static const char kCap[] = "\r!! the log reached its 10 MB cap: nothing more is written until the next load\r";
        n = (long)sizeof kCap - 1;
        if (SetFPos(ref, fsFromStart, eof) == noErr) (void)FSWrite(ref, &n, kCap);   /* the last line it gets */
        gLogCapped = true;
    } else {
        n = gLogLen;
        if (SetFPos(ref, fsFromStart, eof) == noErr) (void)FSWrite(ref, &n, gLog);   /* a log: nothing to retry */
    }
    gLogLen = 0;
    (void)FSClose(ref);
    (void)FlushVol(NULL, gLogVRef);
}

static void Lg(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void Lg(const char *fmt, ...)
{
    char b[400]; va_list ap; int n;
    va_start(ap, fmt); n = vsnprintf(b, sizeof b - 2, fmt, ap); va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof b - 3) n = (int)sizeof b - 3;      /* a cut line: the CR goes over vsnprintf's NUL */
    b[n++] = '\r';
    if (gLogLen + n > (long)sizeof gLog) LogFlush();
    if (gLogLen + n > (long)sizeof gLog) return;
    memcpy(gLog + gLogLen, b, (size_t)n);
    gLogLen += n;
}

static void LgStamp(char *b, int max)
{
    unsigned long secs = 0; DateTimeRec dt;
    GetDateTime(&secs); SecondsToDate(secs, &dt);
    snprintf(b, (size_t)max, "%04d-%02d-%02d %02d:%02d:%02d", dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second);
}

/* ------------------------------------------------------ KeyWest (../keywest/keywest_i2c.h, ported from Linux) ---- */
/* Byte registers AAPL,address-step apart; every write is pushed out with a read of SUBADDR (as Linux's
 * low_i2c.c does). Since 0.2d2 a transfer runs inside a secondary interrupt handler (KlXferSih; see WriteLevel), so
 * its waits are timed by UpTime, in units of 2^16 of its ticks (3.56 ms on the AlBook), not by TickCount: whether
 * TickCount moves while a secondary interrupt handler polls has not been measured, and a wait that never ended
 * there would hang the Mac. gKwWait, about the 7 sixtieths (117 ms) AlBook Probe and 0.2d1 waited, is set at
 * install (DurationToAbsolute); 64 until then. */
static UInt32 gKwWait = 64;
#define KW_WAIT_TICKS gKwWait
struct KW { UInt32 base; int shift; };
typedef struct KW KW;
static UInt8 KwRd(const KW *k, int r)
{
    UInt8 v = 0xFF;
    __asm__ __volatile__ ("lbz %0,0(%1)" : "+r" (v) : "b" (k->base + ((UInt32)r << k->shift)) : "memory");
    return v;
}
static void KwWr(const KW *k, int r, UInt8 v)
{
    __asm__ __volatile__ ("stb %0,0(%1)\n\teieio" : : "r" (v), "b" (k->base + ((UInt32)r << k->shift)) : "memory");
    (void)KwRd(k, 6);                         /* KW_SUBADDR: the read only pushes the write out */
}
static UInt32 KwTicks(void)                         /* UpTime / 2^16: Driver Services, any level */
{
    AbsoluteTime a = UpTime();
    return (a.hi << 16) | (a.lo >> 16);
}
#define LogF Lg
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../albook-probe/probe_logic.h"      /* keywest_i2c.h, and a part about network chips that nothing here uses:
                                              * 1.0 was built with it and tested so, and without it the program differs */
#pragma GCC diagnostic pop

#include "kbdlight_logic.h"

/* ------------------------------------------------------------------------------------------ the device ---- */
#ifdef KL_QTEST
static const KlCodes kCodes = { 0x53, 0x54, 0x55 };      /* QEMU: keypad 1, 2, 3 = toggle, down, up */
#define kQtReinitCode 0x52                                 /* QEMU: keypad 0 asks for ADBReInit       */
#define kKeyMap ((volatile const UInt8 *)0x0174)           /* key code k: bit (k & 7) of byte k >> 3   */
#define DEVICE_WHAT "the ADB keyboard (QEMU's stand-in for the buttons device)"
#else
static const KlCodes kCodes = { 0x0D, 0x0E, 0x0F };      /* Linux adbhid.c, handler 0x1F            */
#define DEVICE_WHAT "the PowerBook buttons device (handler 0x1F)"
#endif

enum { HK_NONE = 0, HK_HOOKED, HK_LOST, HK_WANTED };

/* Interrupt-level state: written by KlSvc / the TM tasks / KlJadb, read at task level. The ring has one producer
 * (KlSvc, interrupt level) and one consumer (Drain, task level), so the producer always runs whole between two of
 * the consumer's instructions: it fills a slot, syncs, then moves gHead; the consumer reads up to gHead and moves
 * gTail after each slot it has copied. */
typedef struct { UInt32 ticks, refcon; UInt8 cmd, n, d[8], km; } Pkt;   /* km: QTEST's KeyMap witness */
#define kRingN 64
static Pkt               gRing[kRingN];
static volatile UInt32   gHead, gTail, gDrops;
static volatile UInt32   gSvcCalls, gChained, gNested, gNmPosts, gNmErr, gChkRuns, gLost, gRetryPosts;
static volatile UInt32   gJadbPre, gJadbPost, gJadbPostTicks, gReinitSeen;
static volatile UInt32   gPosted, gGapArmed, gWake, gInSvc, gPopArmed, gPopWaitArmed;
static volatile int      gHook = HK_NONE;
#ifdef KL_QTEST
static volatile UInt32   gQtReinitWanted;
#endif

static volatile ADBAddress       gAddr = -1;       /* the hooked device's address                          */
static volatile UniversalProcPtr gOrigSvc;         /* the routine ours chains to (Apple's)                 */
static volatile UniversalProcPtr gPrevSvc;         /* the one before it, for a routine installed over ours
                                                      that chains back to ours (see KlSvc)                 */
static UniversalProcPtr  gSvcUPP;                  /* ours                                                  */
static NMRecPtr          gNM;
static NMUPP             gNmUPP;
static TMTask            gChkTM, gGapTM, gPopTM, gPopWaitTM;
static TimerUPP          gChkUPP, gGapUPP, gPopUPP, gPopWaitUPP;
static UInt16           *gIsland;                  /* the JADBProc island: JSR ours, JMP the old one        */
static UniversalProcPtr  gJadbRD;
static UInt32            gOldJadb;

#define kChkMs        2000L
#define kRetryPostMax 10                           /* posts after a lost routine before waiting for a wake */
enum { kJadbProcInfo = kRegisterBased | RESULT_SIZE(SIZE_CODE(4)) | REGISTER_RESULT_LOCATION(kRegisterD0)
                       | REGISTER_ROUTINE_PARAMETER(1, kRegisterD0, SIZE_CODE(4)) };

/* Task-level state. */
static KlState  gKl = { 0, KL_DEFAULT_ON };
static int      gWritten = -1;
static Boolean  gForce = true, gHold, gHaveXfer, gLmuReady;
static UInt32   gLastXfer, gFailRun, gWrites, gWriteFails, gPasses, gLoadTicks, gPkts;
static UInt32   gNotTask, gNotTaskLogged;          /* WriteLevel reached below task level (never expected) */
static UInt32   gLostLogged, gJadbPreLogged, gJadbPostLogged, gDropsLogged, gNestedLogged, gNmErrLogged;
#ifndef KL_QTEST
static KW       gKw;                               /* the light controller's KeyWest (the Mac's build only) */
static int      gChan;
static UInt8    gAddr7, gRate;
#endif

/* The level popup (task level). */
#define KL_POP_TICKS  75     /* up after the last light key: Apple's volume popup, TickCount() + 75 ('bfdf' 3, 0xFFE) */
#define KL_POP_WAIT   30     /* ticks a key's popup may wait for a pass in the front application                     */
#define KL_POP_RETRY  2      /* ticks between those passes (a Time Manager retry; never a post from the response)     */
typedef void *KlLayer;       /* the Layer Manager's layer: a window record, a child of the root layer                */
typedef struct {
    DialogPtr     dlg;       /* the popup, or NULL                                                                    */
    KlLayer       layer;     /* its own window layer while it is up, or NULL                                          */
    ControlHandle bar;       /* its progress bar, or NULL                                                             */
    int           q;         /* the bar's step, 0-25 (its value q x 4)                                                */
    UInt32        shownAt, hideAt, wantAt;
    Boolean       want;      /* a light key since the last pass: show it, or move its bar                             */
    Boolean       hideNow;   /* a button whose popup is Apple's was pressed: hide this one at once                    */
    UInt8         hideCode;  /* that button's code                                                                    */
} KlPop;
static KlPop         gPop;
static IconSuiteRef  gIcon[2];                     /* dim (left), bright (right); system-heap copies, kept */
static UInt32        gPopShown, gPopMoved, gPopHidden, gPopSkipped, gPopWaits, gPopDropped;
#ifdef KL_QTEST
#define kQtVolUpCode   0x56                        /* keypad 4: Apple's volume up, through trap 0xABEC        */
#define kQtVolDownCode 0x57                        /* keypad 5: Apple's volume down (its popup, to compare)   */
static int           gQtVolume;                    /* +1 up, -1 down: pressed from the next task-level pass  */
static Boolean OtherPopupKey(UInt8 b) { return b == kQtVolUpCode || b == kQtVolDownCode; }
#else
#define OtherPopupKey KlOtherPopupKey
#endif

static void TStamp(char *b, int max, UInt32 ticks)        /* "t+12.34 s": since the load */
{
    UInt32 d = ticks - gLoadTicks;
    snprintf(b, (size_t)max, "t+%lu.%02lu s", (unsigned long)(d / 60), (unsigned long)((d % 60) * 100 / 60));
}

/* ------------------------------------------------------------------- interrupt level (audited) ---------- */

static void PostNM(void)                                   /* ANY LEVEL */
{
    if (gNM == NULL) return;
    if (!CompareAndSwap(0, 1, (UInt32 *)&gPosted)) return; /* one request in flight */
    if (NMInstall(gNM) == noErr) gNmPosts++;
    else { gNmErr++; gPosted = 0; }
}

/* THE ADB SERVICE ROUTINE: interrupt level. A0 = the packet (a count byte, then the data), A1 = the routine's own
 * address, A2 = the data area the ADB Manager keeps with the routine (Apple's, unchanged), D0 = the ADB command.
 * The copy is taken first, then Apple's routine runs with exactly what the ADB Manager would have given it.
 * A call from inside our own chain (gInSvc) means a routine was installed over ours that chains back to its
 * predecessor, ours, and the next pass put ours in front of it again: that call goes on, uncopied, to the routine
 * ours followed before (gPrevSvc), so Apple's routine still sees every packet once. */
#ifdef KL_QTEST
/* QTEST's witness that the keyboard's routine ran for this packet: each key's KeyMap bit (bit 0 = the first byte's
 * key, bit 1 = the second's; bit 7 = read). Memory reads only. */
static UInt8 KmWitness(const Pkt *p)
{
    UInt8 w = 0x80;
    int i;
    for (i = 0; i < 2 && i < p->n; i++) {
        UInt8 c = (UInt8)(p->d[i] & 0x7F);
        if (p->d[i] != 0xFF && ((kKeyMap[c >> 3] >> (c & 7)) & 1)) w |= (UInt8)(1 << i);
    }
    return w;
}
#endif

static void KlSvc(Ptr buffer, TempADBServiceRoutineUPP self, Ptr refCon, long command)
{
    UInt32 h = gHead;
    UniversalProcPtr next;
    Pkt *p = NULL;
    (void)self;
    gSvcCalls++;
    if (gInSvc) {
        gNested++;
        next = gPrevSvc;
        if (next) (void)CallUniversalProc(next, uppADBServiceRoutineProcInfo, buffer, next, refCon, command);
        return;
    }
    gInSvc = 1;
    if (h - gTail < kRingN) {
        UInt8 n = buffer ? (UInt8)buffer[0] : 0;
        int i;
        p = &gRing[h % kRingN];
        p->ticks = LowTicks();
        p->refcon = (UInt32)refCon;
        p->cmd = (UInt8)command;
        p->n = n;
        p->km = 0;
        for (i = 0; i < 8; i++) p->d[i] = (buffer && i < n) ? (UInt8)buffer[1 + i] : 0;
        __asm__ __volatile__ ("sync" ::: "memory");          /* the slot before the index that publishes it */
        gHead = h + 1;
    } else gDrops++;
    next = gOrigSvc;
    if (next) {
        (void)CallUniversalProc(next, uppADBServiceRoutineProcInfo, buffer, next, refCon, command);
        gChained++;
    }
#ifdef KL_QTEST
    /* After the publish, and still safe: the consumer is task level, so it cannot run before this routine returns. */
    if (p) p->km = KmWitness(p);
#endif
    gInSvc = 0;
    PostNM();
}

/* Every 2 s: is our routine still the device's? ADBReInit (every deep-sleep wake) rebuilds the table, and other
 * code can install a routine over ours; either way the next task-level pass puts ours back in front. */
static pascal void KlChkTask(TMTaskPtr t)
{
    gChkRuns++;
    if (gHook == HK_HOOKED) {
        ADBDataBlock b;
        if (GetADBInfo(&b, gAddr) != noErr || (UniversalProcPtr)b.dbServiceRtPtr != gSvcUPP) {
            gHook = HK_LOST;
            gLost++;
            PostNM();
        }
    } else if ((gHook == HK_LOST || gHook == HK_WANTED) && gRetryPosts < kRetryPostMax) {
        gRetryPosts++;
        PostNM();
    }
#ifdef KL_QTEST
    if (gQtReinitWanted == 1) PostNM();
#endif
    PrimeTime((QElemPtr)t, kChkMs);
}

static pascal void KlGapTask(TMTaskPtr t)                  /* one-shot: a quiet gap has ended */
{
    (void)t;
    gGapArmed = 0;
    PostNM();
}

static pascal void KlPopTask(TMTaskPtr t)                  /* one-shot: the popup's time may be up */
{
    (void)t;
    gPopArmed = 0;
    PostNM();
}

static pascal void KlPopWaitTask(TMTaskPtr t)              /* one-shot: try again for the front application's pass */
{
    (void)t;
    gPopWaitArmed = 0;
    PostNM();
}

/* JADBProc: called by ADBReInit with D0 = 0 before it rebuilds the table and D0 != 0 after. Counters and a post
 * only; the island jumps on to the hook that was there before. Returns D0 unchanged for it. */
static long KlJadb(long d0)
{
    if (d0 == 0) gJadbPre++;
    else {
        gJadbPost++;
        gJadbPostTicks = LowTicks();
        gReinitSeen = 1;
        gHook = HK_WANTED;
        gRetryPosts = 0;
        gWake = 1;
        PostNM();
    }
    return d0;
}

/* ------------------------------------------------------------------------------- task level ---------------- */

static void ArmGap(UInt32 ticks)
{
    if (!CompareAndSwap(0, 1, (UInt32 *)&gGapArmed)) return;
    PrimeTime((QElemPtr)&gGapTM, (long)(ticks * 1000UL / 60UL) + 1);
}

/* The popup's two one-shots, armed the way ArmGap arms its own: a task already pending is never primed again (that
 * would put it in the Time Manager's queue twice); when it fires, the pass checks the time again. */
static void ArmPop(UInt32 ticks)
{
    if (!CompareAndSwap(0, 1, (UInt32 *)&gPopArmed)) return;
    PrimeTime((QElemPtr)&gPopTM, (long)(ticks * 1000UL / 60UL) + 1);
}

static void ArmPopWait(UInt32 ticks)
{
    if (!CompareAndSwap(0, 1, (UInt32 *)&gPopWaitArmed)) return;
    PrimeTime((QElemPtr)&gPopWaitTM, (long)(ticks * 1000UL / 60UL) + 1);
}

static const char *CodeName(UInt8 b)
{
#ifdef KL_QTEST
    switch (b & 0x7F) { case 0x53: return "keypad 1"; case 0x54: return "keypad 2"; case 0x55: return "keypad 3";
                        case 0x52: return "keypad 0"; case 0x56: return "keypad 4"; case 0x57: return "keypad 5";
                        default: return ""; }
#else
    switch (b & 0x7F) {                                     /* Linux adbhid.c, handler 0x1F; 0x06-0x08 the AlBook's */
    case 0x00: return "microphone";
    case 0x01: return "mute";
    case 0x02: return "volume down";
    case 0x03: return "volume up";
    case 0x04: return "trackpad switch";
    case 0x06: return "volume up";                          /* the AlBook's F5 (run 42) */
    case 0x07: return "volume down";                        /* F4 */
    case 0x08: return "mute";                               /* F3 */
    case 0x09: return "brightness up";
    case 0x0A: return "brightness down";
    case 0x0C: return "video mode";
    case 0x0D: return "LIGHT TOGGLE";
    case 0x0E: return "LIGHT DOWN";
    case 0x0F: return "LIGHT UP";
    case 0x7F: return "keypad overlay";
    default:   return "";
    }
#endif
}

/* One packet: logged byte by byte, and its light commands applied (the first two bytes: the buttons device sends
 * two, each a button or 0xFF). */
static void TakePacket(const Pkt *p)
{
    char ts[24], line[300];
    int  i, o;
    TStamp(ts, sizeof ts, p->ticks);
    gPkts++;
    o = snprintf(line, sizeof line, "  %s  ADB 0x%02X (address %d, %s R%d), %d byte(s):", ts, p->cmd, p->cmd >> 4,
                 (p->cmd & 0x0C) == 0x0C ? "Talk" : (p->cmd & 0x0C) == 0x08 ? "Listen" : "other", p->cmd & 3, p->n);
    for (i = 0; i < p->n && i < 8 && o < (int)sizeof line - 40; i++) {
        UInt8 b = p->d[i];
        const char *nm = CodeName(b);
        if (b == 0xFF) o += snprintf(line + o, sizeof line - (size_t)o, " FF (none)");
        else o += snprintf(line + o, sizeof line - (size_t)o, " %02X (%s%s%s)", b, nm, *nm ? ", " : "",
                           (b & 0x80) ? "up" : "down");
    }
    if (p->n > 8 && o < (int)sizeof line - 8) o += snprintf(line + o, sizeof line - (size_t)o, " ...");
#ifdef KL_QTEST
    {
        /* The chain's witness: after the keyboard's routine ran, each key of the packet is down or up in the KeyMap as
         * the packet said (when both bytes name one key, the second decides). */
        int keys = 0, wrong = 0;
        for (i = 0; i < p->n && i < 2; i++) {
            UInt8 b = p->d[i];
            if (b == 0xFF) continue;
            if (i == 0 && p->n >= 2 && p->d[1] != 0xFF && (p->d[1] & 0x7F) == (b & 0x7F)) continue;
            keys++;
            if (((p->km >> i) & 1) != !(b & 0x80)) wrong++;
        }
        if (keys && o < (int)sizeof line - 40)
            snprintf(line + o, sizeof line - (size_t)o, wrong ? " [KeyMap: WRONG]" : " [KeyMap: as sent]");
        Lg("%s", line);
        if (keys && wrong)
            Lg("!! the KeyMap after the keyboard's routine (0x%02X) disagrees with this packet: did its routine run?",
               p->km);
    }
#else
    Lg("%s", line);
#endif
    for (i = 0; i < p->n && i < 2; i++) {
        int c = KlCommand(p->d[i], &kCodes), was = gKl.target;
#ifdef KL_QTEST
        if (p->d[i] == kQtReinitCode && gQtReinitWanted == 0) {
            gQtReinitWanted = 1;
            Lg("    QTEST: keypad 0: ADBReInit at the next task-level pass, as a wake does");
        }
        if (p->d[i] == kQtVolUpCode || p->d[i] == kQtVolDownCode) {
            gQtVolume = p->d[i] == kQtVolUpCode ? 1 : -1;
            Lg("    QTEST: Apple's volume %s at the next task-level pass (its popup, to compare)",
               gQtVolume > 0 ? "up" : "down");
        }
#endif
        if (OtherPopupKey(p->d[i])) {                       /* the newest key decides whose popup is up */
            gPop.want = false;
            if (gPop.dlg != NULL) { gPop.hideNow = true; gPop.hideCode = p->d[i]; }
        }
        if (c == KL_CMD_NONE) continue;
        KlApply(&gKl, c);
        gHold = false;
        gFailRun = 0;
        gPop.wantAt = p->ticks;                             /* the newest key's time: the popup answers it */
        gPop.want = true;
        Lg("    light %s: level %d -> %d", KlCmdName(c), was, gKl.target);
    }
}

static void Drain(void)
{
    UInt32 t = gTail, h = gHead, n = 0;
    __asm__ __volatile__ ("" ::: "memory");                 /* the compiler reads no slot before the index above */
    while (t != h && n < kRingN) {
        Pkt p = gRing[t % kRingN];                          /* a copy: the slot is free once gTail moves */
        t++;
        n++;
        gTail = t;
        TakePacket(&p);
    }
}

static ADBAddress FindDevice(ADBDataBlock *out)            /* the device by its handler (by address in QEMU) */
{
    short n = CountADBs(), i;
    for (i = 1; i <= n && i <= 16; i++) {
        ADBDataBlock b;
        ADBAddress   a;
        memset(&b, 0, sizeof b);
        a = GetIndADB(&b, i);
        if (a < 0) continue;
#ifdef KL_QTEST
        if (b.origADBAddr == 2) { *out = b; return a; }
#else
        if ((UInt8)b.devType == 0x1F) { *out = b; return a; }
#endif
    }
    return -1;
}

static void LogAdbTable(const char *ind)
{
    short n = CountADBs(), i;
    Lg("%sOS 9's ADB table (CountADBs %d):", ind, n);
    for (i = 1; i <= n && i <= 16; i++) {
        ADBDataBlock b;
        ADBAddress   a;
        memset(&b, 0, sizeof b);
        a = GetIndADB(&b, i);
        Lg("%s  entry %d: address %d, original address %d, handler 0x%02X, routine 0x%08lX%s, data area 0x%08lX", ind,
           i, (int)a, (int)b.origADBAddr, (UInt8)b.devType, (unsigned long)b.dbServiceRtPtr,
           (gSvcUPP && (UniversalProcPtr)b.dbServiceRtPtr == gSvcUPP) ? " (OURS)" : "",
           (unsigned long)b.dbDataAreaAddr);
    }
}

/* Put our routine in front of the device's. The chain target is set before the table, so a packet arriving in
 * between goes to the device's routine directly, never to ours with a stale target. Returns true when ours is
 * (still, or now) the device's routine; *changed: this call installed it. */
static Boolean TryHook(const char *why, Boolean *changed)
{
    ADBDataBlock b, v;
    ADBSetInfoBlock si;
    ADBAddress a;
    UniversalProcPtr cur, was;
    OSErr e, e2;
    *changed = false;
    memset(&b, 0, sizeof b);
    a = FindDevice(&b);
    if (a < 0) {
        gHook = HK_WANTED;
        Lg("  %s: %s is not in the ADB table: not hooked (the 2 s check asks again, at most %d times, and every "
           "ADBReInit does)", why, DEVICE_WHAT, kRetryPostMax);
        return false;
    }
    cur = (UniversalProcPtr)b.dbServiceRtPtr;
    if (cur == gSvcUPP) {
        gAddr = a;
        gHook = HK_HOOKED;
        Lg("  %s: address %d's routine is still ours", why, (int)a);
        return true;
    }
    was = gOrigSvc;
    gPrevSvc = (!gReinitSeen && was && was != cur) ? was : NULL;
    gOrigSvc = cur;
    si.siService = (ADBServiceRoutineUPP)gSvcUPP;
    si.siDataAreaAddr = b.dbDataAreaAddr;
    e = SetADBInfo(&si, a);
    memset(&v, 0, sizeof v);
    e2 = GetADBInfo(&v, a);
    if (e == noErr && e2 == noErr && (UniversalProcPtr)v.dbServiceRtPtr == gSvcUPP
        && v.dbDataAreaAddr == b.dbDataAreaAddr) {
        gAddr = a;
        gHook = HK_HOOKED;
        gRetryPosts = 0;
        gReinitSeen = 0;
        *changed = true;
        Lg("  %s: address %d (handler 0x%02X): our routine 0x%08lX now runs first, then the one it found, 0x%08lX "
           "(data area 0x%08lX, unchanged)%s", why, (int)a, (UInt8)b.devType, (unsigned long)gSvcUPP,
           (unsigned long)cur, (unsigned long)b.dbDataAreaAddr, cur ? "" : "; it found NO routine: ours ends the chain");
        if (gPrevSvc)
            Lg("    (no ADBReInit since the last hook: a call from inside the chain goes on to 0x%08lX, the routine "
               "ours followed before)", (unsigned long)gPrevSvc);
        return true;
    }
    gHook = HK_WANTED;
    Lg("!! %s: SetADBInfo(address %d) returned %d; read back (error %d): routine 0x%08lX, data area 0x%08lX: NOT hooked",
       why, (int)a, (int)e, (int)e2, (unsigned long)v.dbServiceRtPtr, (unsigned long)v.dbDataAreaAddr);
    return false;
}

static void HookPass(void)
{
    char ts[24];
    if (gJadbPre != gJadbPreLogged || gJadbPost != gJadbPostLogged) {
        TStamp(ts, sizeof ts, gJadbPostTicks);
        Lg("  ADBReInit ran (a wake, or a program asked): JADBProc called before %lu time(s), after %lu (the last %s)",
           (unsigned long)gJadbPre, (unsigned long)gJadbPost, ts);
        gJadbPreLogged = gJadbPre;
        gJadbPostLogged = gJadbPost;
    }
    if (gLost != gLostLogged) {
        Lg("  the 2 s check found address %d's routine is no longer ours (%lu time(s) since the load)", (int)gAddr,
           (unsigned long)gLost);
        gLostLogged = gLost;
    }
    if (gHook == HK_LOST || gHook == HK_WANTED) {
        Boolean changed;
        if (TryHook("re-hook", &changed) && changed && gLmuReady) {
            gForce = true;                                  /* a wake, or the routine was replaced: write again */
            gHold = false;
            gFailRun = 0;
            Lg("    the level (%d) is written again", gKl.target);
        }
    }
    if (gNested != gNestedLogged) {
        Lg("!! our routine was called from inside its own chain %lu time(s) since the load (passed on to the routine "
           "before ours: %s)", (unsigned long)gNested, gPrevSvc ? "yes" : "none known, so those packets stopped there");
        gNestedLogged = gNested;
    }
    if (gDrops != gDropsLogged) {
        Lg("!! %lu packet(s) were not copied: the ring was full (they still went to the device's routine)",
           (unsigned long)gDrops);
        gDropsLogged = gDrops;
    }
    if (gNmErr != gNmErrLogged) {
        Lg("!! NMInstall failed %lu time(s)", (unsigned long)gNmErr);
        gNmErrLogged = gNmErr;
    }
    if (gNotTask != gNotTaskLogged && CurrentExecutionLevel() == kTaskLevel) {
        Lg("!! a light write was reached below task level %lu time(s): not written, and held until the next light key "
           "or wake", (unsigned long)gNotTask);
        gNotTaskLogged = gNotTask;
    }
}

/* One transfer of the LMU's three bytes, with the checks that must not be split from it. SECONDARY INTERRUPT LEVEL
 * (0.2d2): WriteLevel calls it through CallSecondaryInterruptHandler2. OS 9 runs one secondary interrupt handler at a
 * time, and CPU Speed 0.1d4 reads the ADT7460 on this same controller from one (its heat brake's pass, which a game
 * cannot hold off), as the CPU temperature module's test build 1.9t1 does with VM off: so no transfer of theirs can
 * cut into this one, nor this one into theirs. (0.2d1 transferred at task level, safe only while every other
 * transfer was at task level too.)
 * Memory and the controller only: no log line, no TickCount. */
typedef struct KlXfer {
    UInt8  d[3];                                            /* the bytes to send                              */
    UInt8  ier, mode;                                       /* the controller's IER, and MODE as found        */
    Boolean held;                                           /* IER had interrupts on: nothing was sent        */
    int    res;                                             /* KwXfer's KWR_*                                 */
    KWRes  r;                                               /* its trace                                      */
    UInt32 level;                                           /* CurrentExecutionLevel + 1, inside              */
} KlXfer;

static OSStatus KlXferSih(void *p1, void *p2)
{
    KlXfer *x = (KlXfer *)p1;
    (void)p2;
    x->level = (UInt32)CurrentExecutionLevel() + 1;
#ifdef KL_QTEST
    memset(&x->r, 0, sizeof x->r);                          /* no light controller in QEMU: the call, not the bus */
    x->r.result = x->res = KWR_ACK;
    x->r.done = 3;
#else
    x->ier = KwRd(&gKw, KW_IER);
    if (x->ier & KW_IRQ_MASK) { x->held = true; return noErr; }
    x->mode = KwRd(&gKw, KW_MODE);
    x->res = KwXfer(&gKw, gChan, gRate, KW_XM_STANDARD, gAddr7, 0, 0, x->d, 3, &x->r);
    KwWr(&gKw, KW_MODE, x->mode);                           /* MODE as it was found (the CPU Temp CSM's)      */
#endif
    return noErr;
}

static const char *LevelText(UInt32 l)                     /* CurrentExecutionLevel + 1, as KlXferSih keeps it */
{
    switch (l) {
    case kTaskLevel + 1:               return "task level";
    case kSoftwareInterruptLevel + 1:  return "software interrupt level";
    case kAcceptFunctionLevel + 1:     return "accept function level";
    case kKernelLevel + 1:             return "kernel level";
    case kSIHAcceptFunctionLevel + 1:  return "SIH accept function level";
    case kSecondaryInterruptLevel + 1: return "secondary interrupt level";
    case kHardwareInterruptLevel + 1:  return "hardware interrupt level";
    case kMPTaskLevel + 1:             return "MP task level";
    default:                           return "an unknown level";
    }
}

/* One write of a level, logged with every step of the transfer. TASK LEVEL; the transfer itself runs in KlXferSih. */
static void WriteLevel(int level)
{
    UInt8 b[3];
    KlXfer x;
    OSStatus s;
    int   res;
    char  ts[24], what[80];
    static Boolean sLevelLogged;
    KlBytes(level, b);
    memset(&x, 0, sizeof x);
    memcpy(x.d, b, 3);
    TStamp(ts, sizeof ts, TickCount());
    snprintf(what, sizeof what, "%s write %lu: level %d (01 %02X %02X)", ts, (unsigned long)gWrites + 1, level, b[1],
             b[2]);
    if (CurrentExecutionLevel() != kTaskLevel) {            /* the call below is legal at task level only here */
        gHold = true;
        gNotTask++;
        return;
    }
    s = CallSecondaryInterruptHandler2(KlXferSih, NULL, &x, NULL);
    if (s != noErr) {
        res = KWR_BUSY;                                     /* counted as a failed write: KL_TRIES of them hold */
        Lg("!! %s: NOT written: CallSecondaryInterruptHandler2 %ld", what, (long)s);
    } else if (x.held) {
        gHold = true;
        Lg("!! %s: NOT written: the controller's IER is now 0x%02X (a driver runs it by interrupt, and a polled "
           "transfer could race it); nothing is written until the next light key or wake", what, x.ier);
        return;
    } else {
        res = x.res;
#ifdef KL_QTEST
        Lg("  %s: QTEST: no light controller in QEMU: simulated, acknowledged", what);
#else
        KwLog("  ", what, gChan, gRate, KW_XM_STANDARD, &x.r, b, 3);
#endif
        if (!sLevelLogged) {
            sLevelLogged = true;
            Lg("  (the transfer ran at %s, by CallSecondaryInterruptHandler2: one handler at a time, so no other "
               "program's transfer on this controller can cut into it)", LevelText(x.level));
        }
    }
    gLastXfer = TickCount();
    gHaveXfer = true;
    gWrites++;
    if (res == KWR_ACK) {
        gWritten = level;
        gForce = false;
        gFailRun = 0;
        return;
    }
    gWriteFails++;
    gFailRun++;
    if (gFailRun >= KL_TRIES) {
        gHold = true;
        Lg("!! level %d: %lu writes in a row failed: nothing more is written until the next light key or wake", level,
           (unsigned long)gFailRun);
    } else ArmGap(KL_GAP);
}

static void LightPass(void)
{
    UInt32 wait = 0;
    if (!gLmuReady) return;
    if (gWake) {
        gWake = 0;
        gForce = true;
        gHold = false;
        gFailRun = 0;
    }
    if (!KlDue(gKl.target, gWritten, gForce, gHold, TickCount(), gLastXfer, gHaveXfer, &wait)) {
        if (wait) ArmGap(wait);
        return;
    }
    WriteLevel(gKl.target);
}

/* --------------------------------------------------------------------------- the level popup (task level) ---- */
/* Three of the engine's calls have no PowerPC import library here (the Layer Manager is private; NewFeaturesDialog
 * and SetThemeTextColor are AppearanceLib's), so they go through their traps, D0-dispatched, as the engine's 68K code
 * makes them: moveq #sel,d0 for the Layer Manager (a four-byte selector), move.w #sel,d0 for the other two (two
 * bytes). Each procInfo is checked against a value worked out by hand, as the FW800 companion checks FoldersLib's. */
enum {
    kTrapLayer = 0xA829, kTrapDialog = 0xAA68, kTrapAppearance = 0xAA74, kTrapUnimpl = 0xA89F,
    kSelLayerRoot = -1, kSelLayerNew = 1, kSelLayerSet = 4, kSelLayerSwap = 5,
    kSelNewFeaturesDialog = 0x110C, kSelSetThemeTextColor = 3
};
#define DSP(n, sz) DISPATCHED_STACK_ROUTINE_PARAMETER(n, SIZE_CODE(sz))
enum {
    kPiLayerRoot = kD0DispatchedPascalStackBased | RESULT_SIZE(SIZE_CODE(4))       /* the root layer (no parameter) */
                 | DISPATCHED_STACK_ROUTINE_SELECTOR_SIZE(kFourByteCode),
    kPiLayerSwap = kPiLayerRoot | DSP(1, 4),                                        /* old = SwapCurLayer(layer)     */
    kPiLayerSet  = kD0DispatchedPascalStackBased | DISPATCHED_STACK_ROUTINE_SELECTOR_SIZE(kFourByteCode)
                 | DSP(1, 4),                                                       /* SetCurLayer(layer)            */
    kPiLayerNew  = kD0DispatchedPascalStackBased | RESULT_SIZE(SIZE_CODE(2))        /* OSErr NewLayer(&layer, Boolean */
                 | DISPATCHED_STACK_ROUTINE_SELECTOR_SIZE(kFourByteCode)            /* visible, Boolean neverActive,  */
                 | DSP(1, 4) | DSP(2, 1) | DSP(3, 1) | DSP(4, 4) | DSP(5, 4),       /* WindowPtr behind, long refCon) */
    kPiNewFeaturesDialog = kD0DispatchedPascalStackBased | RESULT_SIZE(SIZE_CODE(4))
                 | DISPATCHED_STACK_ROUTINE_SELECTOR_SIZE(kTwoByteCode)
                 | DSP(1, 4) | DSP(2, 4) | DSP(3, 4) | DSP(4, 1) | DSP(5, 2) | DSP(6, 4) | DSP(7, 1) | DSP(8, 4)
                 | DSP(9, 4) | DSP(10, 4),
    kPiSetThemeTextColor = kD0DispatchedPascalStackBased | RESULT_SIZE(SIZE_CODE(4))
                 | DISPATCHED_STACK_ROUTINE_SELECTOR_SIZE(kTwoByteCode) | DSP(1, 2) | DSP(2, 2) | DSP(3, 1)
};
_Static_assert(kPiLayerRoot == 0xF8 && kPiLayerSwap == 0x3F8 && kPiLayerSet == 0x3C8 && kPiLayerNew == 0x3D7E8
               && kPiNewFeaturesDialog == 0x0FDE7FB8 && kPiSetThemeTextColor == 0x1AB8,
               "a popup procInfo is not the value worked out by hand");

static UniversalProcPtr gTrapLayer, gTrapDialog, gTrapAppearance;

/* The three traps, read from the trap table at every use (a patch installed since is followed), each checked against
 * _Unimplemented (Apple's TrapAvailable). */
static Boolean PopTraps(char *why, int cap)
{
    UniversalProcPtr u = NGetTrapAddress((UInt16)kTrapUnimpl, ToolTrap);
    gTrapLayer      = NGetTrapAddress((UInt16)kTrapLayer, ToolTrap);
    gTrapDialog     = NGetTrapAddress((UInt16)kTrapDialog, ToolTrap);
    gTrapAppearance = NGetTrapAddress((UInt16)kTrapAppearance, ToolTrap);
    if (gTrapLayer == NULL || gTrapLayer == u) snprintf(why, (size_t)cap, "trap 0xA829 (the Layer Manager) is missing");
    else if (gTrapDialog == NULL || gTrapDialog == u) snprintf(why, (size_t)cap, "trap 0xAA68 (DialogDispatch) is missing");
    else if (gTrapAppearance == NULL || gTrapAppearance == u)
        snprintf(why, (size_t)cap, "trap 0xAA74 (the Appearance Manager) is missing");
    else return true;
    return false;
}

static KlLayer LyRoot(void)
{
    return (KlLayer)CallUniversalProc(gTrapLayer, kPiLayerRoot, (long)kSelLayerRoot);
}
static KlLayer LySwap(KlLayer l)
{
    return (KlLayer)CallUniversalProc(gTrapLayer, kPiLayerSwap, (long)kSelLayerSwap, l);
}
static void LySet(KlLayer l)
{
    (void)CallUniversalProc(gTrapLayer, kPiLayerSet, (long)kSelLayerSet, l);
}
static OSErr LyNew(KlLayer *l, Boolean visible, Boolean neverActive, WindowPtr behind, long refCon)
{
    return (OSErr)CallUniversalProc(gTrapLayer, kPiLayerNew, (long)kSelLayerNew, l, (long)visible, (long)neverActive,
                                    behind, refCon);
}
static DialogPtr DlgNewFeatures(const Rect *r, ConstStr255Param title, Boolean visible, short procID, WindowPtr behind,
                                Boolean goAway, long refCon, Handle items, UInt32 flags)
{
    return (DialogPtr)CallUniversalProc(gTrapDialog, kPiNewFeaturesDialog, (long)kSelNewFeaturesDialog, (void *)NULL,
                                        r, title, (long)visible, (long)procID, behind, (long)goAway, refCon, items,
                                        flags);
}
static OSStatus ApSetThemeTextColor(short color, short depth, Boolean isColor)
{
    return (OSStatus)CallUniversalProc(gTrapAppearance, kPiSetThemeTextColor, (long)kSelSetThemeTextColor, (long)color,
                                       (long)depth, (long)isColor);
}

/* Toolbox drawing only in the front application's pass: the Notification Manager can call the response in another
 * process's, and a faceless background one has no QuickDraw of its own. */
static Boolean FrontNow(void)
{
    ProcessSerialNumber cur, front;
    Boolean same = false;
    if (GetCurrentProcess(&cur) != noErr || GetFrontProcess(&front) != noErr) return false;
    if (SameProcess(&cur, &front, &same) != noErr) return false;
    return same;
}

/* An icon resource of the extension's own file, copied into the system heap. TASK LEVEL, kInitialize: the 68K INIT
 * is running from the file then, so it is the current resource file; it closes after INIT time. */
static Handle IconCopy(ResType t, short id)
{
    Handle r = Get1Resource(t, id), c = NULL;
    Size   n;
    if (r == NULL) return NULL;
    n = GetHandleSize(r);
    if (*r != NULL && n > 0) {
        c = NewHandleSys(n);
        if (c != NULL) { HLock(r); BlockMoveData(*r, *c, n); HUnlock(r); }
    }
    ReleaseResource(r);
    return c;
}

/* The two icon suites (dim 128, bright 129), each from its 'icl8' and its 'ICN#' (the mask); the number made. */
static int LoadIcons(void)
{
    static const ResType kTypes[2] = { 'icl8', 'ICN#' };
    int i, k, made = 0;
    for (i = 0; i < 2; i++) {
        IconSuiteRef s = NULL;
        THz z = GetZone();
        OSErr e;
        int got = 0;
        SetZone(SystemZone());
        e = NewIconSuite(&s);
        SetZone(z);
        if (e != noErr || s == NULL) {
            Lg("!! the popup: NewIconSuite %d", (int)e);
            continue;
        }
        for (k = 0; k < 2; k++) {
            Handle h = IconCopy(kTypes[k], (short)(128 + i));
            if (h == NULL) continue;
            if (AddIconToSuite(h, s, kTypes[k]) == noErr) got++;
            else DisposeHandle(h);
        }
        if (got == 2) { gIcon[i] = s; made++; }
        else (void)DisposeIconSuite(s, true);
    }
    return made;
}

/* The label, as the engine draws it: the system font and size, one line high, centered, from y = 5. */
static void PopLabel(void)
{
    static const char kLabel[] = "Keyboard Backlight";     /* clearer than "Keyboard Light" */
    FontInfo fi;
    Rect r;
    TextFont(*(volatile SInt16 *)0x0BA6);                  /* SysFontFam  */
    TextSize(*(volatile SInt16 *)0x0BA8);                  /* SysFontSize */
    GetFontInfo(&fi);
    SetRect(&r, 0, 5, 200, (short)(5 + fi.ascent + fi.descent + fi.leading));
    TETextBox(kLabel, (long)sizeof kLabel - 1, &r, teCenter);
}

/* The two icons, where the engine plots its pair: the low one at (10, 18), the high one at (158, 18). Each result
 * comes back for the log (1 = no icon to plot). */
static void PopIcons(OSErr res[2])
{
    Rect r;
    res[0] = res[1] = 1;
    if (gIcon[0] != NULL) { SetRect(&r, 10, 18, 42, 50); res[0] = PlotIconSuite(&r, kAlignNone, kTransformNone, gIcon[0]); }
    if (gIcon[1] != NULL) { SetRect(&r, 158, 18, 190, 50); res[1] = PlotIconSuite(&r, kAlignNone, kTransformNone, gIcon[1]); }
}

/* Take it down with its layer, as the engine's dispose does: the root layer current, the dialog, then the layer. */
static void PopHide(const char *why, UInt8 code)
{
    THz z = GetZone();
    GrafPtr port;
    KlLayer was;
    char t[80];
    if (!PopTraps(t, (int)sizeof t)) { Lg("!! popup: NOT taken down: %s", t); return; }
    SetZone(SystemZone());
    GetPort(&port);
    was = LySwap(LyRoot());
    if (gPop.dlg != NULL) DisposeDialog(gPop.dlg);
    if (gPop.layer != NULL) DisposeWindow((WindowPtr)gPop.layer);
    LySet(was);
    SetPort(port);
    SetZone(z);
    if (gPop.dlg != NULL) {
        UInt32 t = TickCount();                             /* up for; and since the newest key, which set the time */
        gPopHidden++;
        if (code) Lg("    popup: down after %lu ticks, %lu after the newest light key: %s (0x%02X)",
                     (unsigned long)(t - gPop.shownAt), (unsigned long)(t - gPop.wantAt), why, code);
        else Lg("    popup: down after %lu ticks, %lu after the newest light key: %s",
                (unsigned long)(t - gPop.shownAt), (unsigned long)(t - gPop.wantAt), why);
    }
    gPop.dlg = NULL;
    gPop.bar = NULL;
    gPop.layer = NULL;
}

/* Move the bar of the popup that is up, as the engine's update does. */
static void PopBar(int q, int level)
{
    THz z = GetZone();
    GrafPtr port;
    GDHandle gdWas = GetGDevice(), gd = GetMainDevice();
    KlLayer was;
    RGBColor fore, back;
    SetZone(SystemZone());
    GetPort(&port);
    if (gd != NULL) SetGDevice(gd);
    was = LySwap(LyRoot());
    LySet(gPop.layer);
    SetPort(gPop.dlg);
    GetForeColor(&fore);
    GetBackColor(&back);
    if (gPop.bar != NULL) SetControlValue(gPop.bar, (SInt16)(q * 4));
    RGBForeColor(&fore);
    RGBBackColor(&back);
    LySet(was);
    SetPort(port);
    SetGDevice(gdWas);
    SetZone(z);
    gPop.q = q;
    gPopMoved++;
    Lg("    popup: bar %d of 100 (level %d)", q * 4, level);
}

/* Put it up, call for call as the engine's show does (its 0x384-0x8b8). */
static void PopCreate(int q, int level)
{
    THz z = GetZone();
    GrafPtr port;
    GDHandle gdWas = GetGDevice(), gd = GetMainDevice();
    KlLayer was;
    OSErr e = noErr;
    OSStatus tc = 0;
    Rect r, g, lr = { 0, 0, 0, 0 };
    short h = 0, v = 0, depth = 0;
    RGBColor fore, back;
    OSErr icons[2] = { 1, 1 };
    if (gd == NULL) { gPopSkipped++; Lg("    popup: not shown: no main screen"); return; }
    g = (**gd).gdRect;
    SetZone(SystemZone());
    GetPort(&port);
    SetGDevice(gd);
    was = LySwap(LyRoot());
    e = LyNew(&gPop.layer, true, true, (WindowPtr)-1L, 'KbLt');
    if (e == noErr && gPop.layer != NULL) {
        lr = ((GrafPtr)gPop.layer)->portRect;
        LySet(gPop.layer);
        SetRect(&r, 0, 0, 200, 52);
        gPop.dlg = DlgNewFeatures(&r, "\p", false, dBoxProc, (WindowPtr)-1L, false, 0, NULL,
                                  kDialogFlagsUseThemeBackground);
        if (gPop.dlg != NULL) {
            h = (short)(g.left + (g.right - g.left) / 2 - 100);
            v = (short)(g.bottom - 62);
            MoveWindow(gPop.dlg, h, v, false);
            SelectWindow(gPop.dlg);
            SetPort(gPop.dlg);
            ShowHide(gPop.dlg, true);
            BeginUpdate(gPop.dlg);
            EndUpdate(gPop.dlg);
            GetForeColor(&fore);
            GetBackColor(&back);
            depth = (**(**gd).gdPMap).pixelSize;
            tc = ApSetThemeTextColor(kThemeTextColorDialogActive, depth, depth > 0);
            PopLabel();
            PopIcons(icons);
            SetRect(&r, 50, 28, 150, 41);
            gPop.bar = NewControl(gPop.dlg, &r, "\p", true, (SInt16)(q * 4), 0, 100, kControlProgressBarProc, 0);
            gPop.q = q;
            RGBForeColor(&fore);
            RGBBackColor(&back);
        }
    }
    LySet(was);
    SetPort(port);
    SetGDevice(gdWas);
    SetZone(z);
    if (gPop.dlg == NULL) {
        gPopSkipped++;
        Lg("!! popup: not shown: NewLayer %d, layer 0x%08lX, NewFeaturesDialog NULL", (int)e, (unsigned long)gPop.layer);
        if (gPop.layer != NULL) PopHide("", 0);           /* the layer alone */
        gPop.layer = NULL;
        return;
    }
    gPop.shownAt = TickCount();
    gPopShown++;
    Lg("    popup: up at (%d, %d), 200 x 52, on the main screen (%d, %d)-(%d, %d) at %d bits: bar %d of 100 (level %d)",
       h, v, g.left, g.top, g.right, g.bottom, depth, q * 4, level);
    Lg("      layer 0x%08lX (its portRect (%d, %d)-(%d, %d)), dialog 0x%08lX, bar 0x%08lX; SetThemeTextColor %ld; "
       "PlotIconSuite %d, %d; %lu ticks after the key, %lu retries for the front application so far",
       (unsigned long)gPop.layer, lr.left, lr.top, lr.right, lr.bottom, (unsigned long)gPop.dlg,
       (unsigned long)gPop.bar, (long)tc, (int)icons[0], (int)icons[1], (unsigned long)(gPop.shownAt - gPop.wantAt),
       (unsigned long)gPopWaits);
}

/* Show it at the level the keys ask for, or move its bar; up for KL_POP_TICKS more. Apple's own conditions first. */
static void PopShow(int level)
{
    long r = 0;
    char why[80];
    int q = KlBarQ(level);
    if (Gestalt('SAVR', &r) == noErr && (r & 2)) {
        gPopSkipped++;
        Lg("    popup: not shown: Gestalt 'SAVR' 0x%08lX, bit 1 (a screen saver is on)", (unsigned long)r);
        return;
    }
    r = 0;
    if (Gestalt('appr', &r) != noErr || !(r & 1)) {
        gPopSkipped++;
        Lg("    popup: not shown: no Appearance Manager (Gestalt 'appr' 0x%08lX)", (unsigned long)r);
        return;
    }
    if (*(volatile SInt16 *)0x0BAA == 0) {
        gPopSkipped++;
        Lg("    popup: not shown: the menu bar is hidden (MBarHeight 0: a full-screen game)");
        return;
    }
    if (!PopTraps(why, (int)sizeof why)) { gPopSkipped++; Lg("    popup: not shown: %s", why); return; }
    if (gPop.dlg != NULL) PopBar(q, level);
    else PopCreate(q, level);
    if (gPop.dlg != NULL) {
        gPop.hideAt = TickCount() + KL_POP_TICKS;
        ArmPop(KL_POP_TICKS);
    }
}

/* THE POPUP'S PASS, after the light's: a light key shows it (or moves its bar), another button's popup or the time
 * takes it down. Every Toolbox call waits for a pass in the front application (a retry every KL_POP_RETRY ticks); a
 * key's popup is dropped when no such pass has come KL_POP_WAIT ticks after the newest key, and when the pass comes
 * later than the popup would have stayed up (KL_POP_TICKS: e.g. a game that seldom gives the system a pass). The
 * light itself waits on none of this. */
static void PopupPass(void)
{
    UInt32 now = TickCount();
    if (!gPop.want && !gPop.hideNow && gPop.dlg == NULL) return;
    if (!FrontNow()) {
        if (gPop.want && now - gPop.wantAt > KL_POP_WAIT) {
            gPop.want = false;
            gPopDropped++;
            Lg("    popup: dropped: no task-level pass in the front application within %d ticks of the key",
               KL_POP_WAIT);
        }
        /* A retry only for work that is due now; a popup that is merely up waits for its own timer. */
        if (gPop.want || gPop.hideNow || (gPop.dlg != NULL && (SInt32)(now - gPop.hideAt) >= 0)) {
            gPopWaits++;
            ArmPopWait(KL_POP_RETRY);
        }
        return;
    }
    if (gPop.hideNow) {
        gPop.hideNow = false;
        if (gPop.dlg != NULL) PopHide("a button whose popup is Apple's", gPop.hideCode);
    }
    if (gPop.want) {
        gPop.want = false;
        if (now - gPop.wantAt > KL_POP_TICKS) {             /* it would already have gone: not shown late */
            gPopDropped++;
            Lg("    popup: dropped: the front application's pass came %lu ticks after the key, past the popup's "
               "own %d", (unsigned long)(now - gPop.wantAt), KL_POP_TICKS);
        } else PopShow(gKl.target);
    }
    if (gPop.dlg != NULL) {
        if ((SInt32)(now - gPop.hideAt) >= 0) PopHide("the time", 0);
        else ArmPop(gPop.hideAt - now);
    }
}

#ifdef KL_QTEST
/* QTEST: Apple's own popup to compare with, the way the Bluetooth driver and the FW800 companion bring it up: trap
 * 0xABEC, press then release, Apple's procInfo 0xE0 (pascal short (void *)), the volume buttons 0x12 up, 0x11 down. */
enum { kPiButton = kPascalStackBased | RESULT_SIZE(SIZE_CODE(2)) | STACK_ROUTINE_PARAMETER(1, SIZE_CODE(4)) };
_Static_assert(kPiButton == 0xE0, "the Button Manager's procInfo is not Apple's 0xE0");
static void QtVolume(void)
{
    typedef struct { unsigned short kind, which; unsigned long rsvd; } BmBlk;   /* the FW800 companion's MedBlk */
    UniversalProcPtr t = NGetTrapAddress(0xABEC, ToolTrap), u = NGetTrapAddress((UInt16)kTrapUnimpl, ToolTrap);
    BmBlk b;
    short e6, e7;
    unsigned short which;
    if (gQtVolume == 0) return;
    which = gQtVolume > 0 ? 0x12 : 0x11;
    gQtVolume = 0;
    if (t == NULL || t == u) { Lg("  QTEST: trap 0xABEC is missing: no Apple popup to compare"); return; }
    b.kind = 6; b.which = which; b.rsvd = 0;
    e6 = (short)CallUniversalProc(t, kPiButton, &b);
    b.kind = 7; b.which = which; b.rsvd = 0;
    e7 = (short)CallUniversalProc(t, kPiButton, &b);
    Lg("  QTEST: Apple's volume %s through trap 0xABEC at TickCount %lu: press %d, release %d",
       which == 0x12 ? "up" : "down", (unsigned long)TickCount(), (int)e6, (int)e7);
}
#endif

#ifdef KL_QTEST
static void QtPass(void)
{
    QtVolume();
    if (gQtReinitWanted != 1) return;
    gQtReinitWanted = 2;
    Lg("  QTEST: calling ADBReInit (the wake's rebuild of the ADB table)");
    LogAdbTable("    before: ");
    LogFlush();
    ADBReInit();
    Lg("  QTEST: ADBReInit returned; JADBProc before %lu, after %lu", (unsigned long)gJadbPre, (unsigned long)gJadbPost);
    LogAdbTable("    after: ");
}
#endif

/* THE TASK-LEVEL PASS: the Notification Manager calls it after a post. */
static pascal void KlNmResp(NMRecPtr r)
{
    char st[32];
    (void)NMRemove(r);
    gPosted = 0;                                           /* after the remove: a post from here on is a new one */
    gPasses++;
    if (gPasses == 1) {
        LgStamp(st, sizeof st);
        Lg("--- the first task-level pass, %s (%lu s after the load)", st,
           (unsigned long)((TickCount() - gLoadTicks) / 60));
    }
    Drain();
    HookPass();
#ifdef KL_QTEST
    QtPass();
#endif
    LightPass();
    PopupPass();
    LogFlush();
}

/* ------------------------------------------------------------------------------------ installation ------- */

static long PropRead(const RegEntryID *e, const char *name, void *buf, long cap)
{
    RegPropertyValueSize sz = 0, got;
    if (RegistryPropertyGetSize(e, name, &sz) != noErr) return -1;
    if ((long)sz > cap) return (long)sz;
    got = sz;
    if (sz > 0 && RegistryPropertyGet(e, name, buf, &got) != noErr) return -1;
    return (long)sz;
}
#ifndef KL_QTEST
static Boolean PropU32(const RegEntryID *e, const char *name, UInt32 *out)
{
    UInt32 v[16];
    long n = PropRead(e, name, v, (long)sizeof v);
    if (n < 4 || n > (long)sizeof v) return false;
    *out = v[0];
    return true;
}
#endif
static void PropStr(const RegEntryID *e, const char *name, char *out, long cap)
{
    char raw[256];
    long n = PropRead(e, name, raw, (long)sizeof raw), i, o = 0;
    out[0] = 0;
    if (n <= 0 || n > (long)sizeof raw) return;
    for (i = 0; i < n && o < cap - 1; i++) {
        char c = raw[i];
        if (c == 0) { if (i + 1 < n && raw[i + 1] != 0) out[o++] = '|'; }
        else out[o++] = (c >= 32 && c < 127) ? c : '?';
    }
    out[o] = 0;
}
#ifndef KL_QTEST                                           /* the Mac's build only: FindLmu's helpers, then FindLmu */
static Boolean NameHas(const char *s, const char *needle)
{
    size_t n = strlen(needle), i, j;
    for (i = 0; s[i]; i++) {
        for (j = 0; j < n; j++) {
            char a = s[i + j], c = needle[j];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
            if (a != c) break;
        }
        if (j == n) return true;
    }
    return false;
}
static Boolean ParentOf(const RegEntryID *e, RegEntryID *parent)
{
    RegEntryIter it;
    Boolean done = false;
    OSStatus err;
    if (RegistryEntryIterateCreate(&it) != noErr) return false;
    err = RegistryEntryIterateSet(&it, e);
    if (err == noErr) err = RegistryEntryIterate(&it, kRegIterParents, parent, &done);
    RegistryEntryIterateDispose(&it);
    return err == noErr && !done;
}

/* The LMU and its KeyWest controller, from the Name Registry (AlBook Probe's FindLmu and LightPrepare). */
static Boolean FindLmu(char *why, int whyCap)
{
    RegEntryIter it;
    RegEntryID node, lmu, cur, par;
    Boolean done = false, first = true, found = false, kw = false;
    UInt32 reg = 0, kwAddr = 0, kwStep = 0x10, kwRate = 25;
    char name[48], compat[128], path[200];
    int up;
    if (RegistryEntryIterateCreate(&it) != noErr) {
        snprintf(why, (size_t)whyCap, "no Name Registry iterator");
        return false;
    }
    for (;;) {
        OSStatus err = RegistryEntryIterate(&it, first ? kRegIterDescendants : kRegIterContinue, &node, &done);
        first = false;
        if (err != noErr || done) break;
        PropStr(&node, "name", name, (long)sizeof name);
        PropStr(&node, "compatible", compat, (long)sizeof compat);
        if ((!strcmp(name, "lmu-controller") || !strcmp(name, "lmu-micro") || NameHas(compat, "lmu"))
            && PropU32(&node, "reg", &reg)) {
            (void)RegistryEntryIDCopy(&node, &lmu);
            found = true;
        }
        (void)RegistryEntryIDDispose(&node);
        if (found) break;
    }
    RegistryEntryIterateDispose(&it);
    if (!found) { snprintf(why, (size_t)whyCap, "no lmu-controller or lmu-micro node"); return false; }
    memset(path, 0, sizeof path);
    if (RegistryCStrEntryToPath(&lmu, path, (RegPathNameSize)(sizeof path - 1)) != noErr) strcpy(path, "?");
    gChan = (int)((reg >> 8) & 0xF);
    gAddr7 = (UInt8)((reg & 0xFF) >> 1);
    Lg("  the light controller: %s, reg 0x%03lX = channel %d, 7-bit address 0x%02X", path, (unsigned long)reg, gChan,
       gAddr7);
    cur = lmu;
    for (up = 0; up < 4 && !kw; up++) {
        if (!ParentOf(&cur, &par)) break;
        if (up > 0) (void)RegistryEntryIDDispose(&cur);
        PropStr(&par, "compatible", compat, (long)sizeof compat);
        if (NameHas(compat, "keywest-i2c") && PropU32(&par, "AAPL,address", &kwAddr) && kwAddr) {
            kw = true;
            if (!PropU32(&par, "AAPL,address-step", &kwStep)) kwStep = 0x10;
            if (!PropU32(&par, "AAPL,i2c-rate", &kwRate)) kwRate = 25;
            memset(path, 0, sizeof path);
            if (RegistryCStrEntryToPath(&par, path, (RegPathNameSize)(sizeof path - 1)) != noErr) strcpy(path, "?");
        }
        cur = par;
    }
    if (up > 0) (void)RegistryEntryIDDispose(&cur);
    (void)RegistryEntryIDDispose(&lmu);
    if (!kw) { snprintf(why, (size_t)whyCap, "no KeyWest controller above the light controller's node"); return false; }
    {
        UInt32 st = kwStep ? kwStep : 0x10;
        int sh = 0;
        while (!(st & 1) && sh < 16) { st >>= 1; sh++; }
        gKw.base = kwAddr;
        gKw.shift = sh;
    }
    gRate = KwRateBits(kwRate);
    Lg("  its controller: %s, KeyWest at 0x%08lX, step 0x%lX, AAPL,i2c-rate %lu kHz", path, (unsigned long)kwAddr,
       (unsigned long)kwStep, (unsigned long)kwRate);
    return true;
}
#endif

/* Allocate in the system heap. TASK LEVEL (INIT time). */
static Boolean MakeParts(void)
{
    THz z = GetZone();
    SetZone(SystemZone());
    gSvcUPP = NewRoutineDescriptor((ProcPtr)(void (*)(void))KlSvc, uppADBServiceRoutineProcInfo, kPowerPCISA);
    gNmUPP  = NewNMUPP(KlNmResp);
    gChkUPP = NewTimerUPP(KlChkTask);
    gGapUPP = NewTimerUPP(KlGapTask);
    gPopUPP = NewTimerUPP(KlPopTask);
    gPopWaitUPP = NewTimerUPP(KlPopWaitTask);
    gJadbRD = NewRoutineDescriptor((ProcPtr)KlJadb, kJadbProcInfo, kPowerPCISA);
    gNM     = (NMRecPtr)NewPtrSysClear((Size)sizeof(NMRec));
    gIsland = (UInt16 *)NewPtrSysClear(24);
    SetZone(z);
    if (!gSvcUPP || !gNmUPP || !gChkUPP || !gGapUPP || !gPopUPP || !gPopWaitUPP || !gJadbRD || !gNM || !gIsland)
        return false;
    gNM->qType = nmType;
    gNM->nmMark = 0;
    gNM->nmIcon = NULL;
    gNM->nmSound = NULL;
    gNM->nmStr = NULL;
    gNM->nmResp = gNmUPP;
    gNM->nmRefCon = 0x4B624C74L;                           /* 'KbLt'; silent: no mark, icon, sound or text */
    return true;
}

/* JADBProc -> island: JSR our descriptor (D0 in, D0 out unchanged), then JMP the hook that was there (RTS if none).
 * The memory recipe (QEMU-validated; the Bluetooth driver's on hardware): a UInt16 array, BlockMove, then
 * MakeDataExecutable and an explicit FlushCodeCacheRange (this fragment's BlockMove may be DriverServicesLib's). */
static void ChainJadb(void)
{
    UInt16 isl[12];
    UInt32 rd = (UInt32)gJadbRD, old = *kJADBProc;
    int i;
    for (i = 0; i < 12; i++) isl[i] = 0x4E71;              /* NOP */
    isl[0] = 0x4EB9; isl[1] = (UInt16)(rd >> 16); isl[2] = (UInt16)rd;
    if (old) { isl[3] = 0x4EF9; isl[4] = (UInt16)(old >> 16); isl[5] = (UInt16)old; }
    else isl[3] = 0x4E75;
    BlockMove(isl, gIsland, 24);
    MakeDataExecutable(gIsland, 24);
    (void)FlushCodeCacheRange(gIsland, 24);
    gOldJadb = old;
    *kJADBProc = (UInt32)gIsland;
    Lg("  JADBProc: was 0x%08lX; now our island at 0x%08lX (JSR 0x%08lX, then %s 0x%08lX)", (unsigned long)old,
       (unsigned long)gIsland, (unsigned long)rd, old ? "JMP" : "RTS; nothing at", (unsigned long)old);
}

static void KlInstall(void)                                 /* TASK LEVEL: DoDriverIO kInitialize, INIT time */
{
    char model[64];
    RegEntryID root;
    ADBDataBlock b;
    Boolean changed;
    gLoadTicks = TickCount();
    Lg("  the resident part: built " __DATE__ " " __TIME__ "; TickCount %lu", (unsigned long)gLoadTicks);
    {   /* the KeyWest's wait (0.2d2): 117 ms in UpTime's units / 2^16, and 2 for the units' rounding */
        AbsoluteTime w = DurationToAbsolute(117 * durationMillisecond);
        gKwWait = ((w.hi << 16) | (w.lo >> 16)) + 2;
        Lg("  the KeyWest's waits end after %lu x 2^16 UpTime units (117 ms = 0x%08lX%08lX of them, + 2)",
           (unsigned long)gKwWait, (unsigned long)w.hi, (unsigned long)w.lo);
    }
    model[0] = 0;
    if (RegistryCStrEntryLookup(NULL, "Devices:device-tree", &root) == noErr) {
        PropStr(&root, "model", model, (long)sizeof model);
        (void)RegistryEntryIDDispose(&root);
    }
    Lg("  this Mac: %s", model[0] ? model : "(no model property)");

#ifdef KL_QTEST
    gLmuReady = true;
    Lg("  QTEST: no light controller is looked for; its writes are simulated");
#else
    {
        char why[120];
        UInt8 regs[7];
        if (!FindLmu(why, (int)sizeof why)) {
            Lg("  %s: Keyboard Light stands down: nothing is installed", why);
            LogFlush();
            return;
        }
        KwReadRegs(&gKw, regs);
        Lg("  the KeyWest controller now:");
        KwSnapshot(regs, "    ");
        if (regs[KW_IER] & KW_IRQ_MASK) {
            Lg("  IER 0x%02X: a driver runs this controller by interrupt, and a polled transfer could race it: Keyboard "
               "Light stands down: nothing is installed", regs[KW_IER]);
            LogFlush();
            return;
        }
    }
    gLmuReady = true;
#endif
    LogAdbTable("  ");
    memset(&b, 0, sizeof b);
    if (FindDevice(&b) < 0) {
        Lg("  %s is not in the ADB table: Keyboard Light stands down: nothing is installed", DEVICE_WHAT);
        LogFlush();
        return;
    }
    if (!MakeParts()) {
        Lg("!! the system heap refused a routine descriptor, the NM record or the island: Keyboard Light stands down");
        LogFlush();
        return;
    }
    Lg("  routines: ADB 0x%08lX, NM 0x%08lX, the checks 0x%08lX / 0x%08lX, JADBProc 0x%08lX; NM record 0x%08lX",
       (unsigned long)gSvcUPP, (unsigned long)gNmUPP, (unsigned long)gChkUPP, (unsigned long)gGapUPP,
       (unsigned long)gJadbRD, (unsigned long)gNM);
    (void)TryHook("at load", &changed);
    ChainJadb();
    memset(&gChkTM, 0, sizeof gChkTM);
    gChkTM.tmAddr = gChkUPP;
    InsXTime((QElemPtr)&gChkTM);
    PrimeTime((QElemPtr)&gChkTM, kChkMs);
    memset(&gGapTM, 0, sizeof gGapTM);
    gGapTM.tmAddr = gGapUPP;
    InsXTime((QElemPtr)&gGapTM);
    memset(&gPopTM, 0, sizeof gPopTM);
    gPopTM.tmAddr = gPopUPP;
    InsXTime((QElemPtr)&gPopTM);
    memset(&gPopWaitTM, 0, sizeof gPopWaitTM);
    gPopWaitTM.tmAddr = gPopWaitUPP;
    InsXTime((QElemPtr)&gPopWaitTM);
    {
        short rf = CurResFile();
        int n = LoadIcons();
        Lg("  the popup: %d of 2 icons copied from resource file %d%s; its timers 0x%08lX / 0x%08lX", n, (int)rf,
           n == 2 ? "" : " (!! it shows without the missing ones)", (unsigned long)gPopUPP, (unsigned long)gPopWaitUPP);
    }
    Lg("  the 2 s check is running; the first task-level pass writes level 0 (off), then logs every packet");
    PostNM();
    LogFlush();
}

/* -------------------------------------------------------------- native-driver shape (NECQuiet's) ---- */
typedef struct { UInt8 len; char s[31]; } DStr31;
typedef struct { UInt8 a, b, c, d; } DNumVer;
typedef struct { OSType category, type; DNumVer version; } DServiceInfo;
typedef struct {
    OSType sig; UInt32 descVersion; DStr31 nameInfoStr; DNumVer typeVersion;
    UInt32 driverRuntime; DStr31 driverName; UInt32 reserved[8];
    UInt32 nServices; DServiceInfo service0;
} ResidentDriverDesc;
ResidentDriverDesc TheDriverDescription = {
    0x6d74656aUL /* 'mtej' */, 0,
    { 11, "kbdl,resdnt" }, { KL_VERS_MAJOR, KL_VERS_MINOR, KL_VERS_STAGE_BYTE, KL_VERS_REV },
    0x00000003UL,
    { 12, "KbdLightDrvr" }, { 0,0,0,0,0,0,0,0 }, 1,
    { 0x6e647276UL /*'ndrv'*/, 0x6d697363UL /*'misc'*/, { KL_VERS_MAJOR, KL_VERS_MINOR, KL_VERS_STAGE_BYTE, KL_VERS_REV } }
};

/* Called by the 68K INIT through Mixed Mode, in the TRANSIENT copy: make this fragment resident, which runs
 * DoDriverIO(kInitialize) in the resident copy. */
void InstallMe(void)
{
    Handle h; Ptr img; Size sz; RegEntryID devices, node; DriverRefNum ref = 0; OSErr err;
    h = Get1Resource('PPC ', 128);
    if (h == NULL) { Lg("!! InstallMe: Get1Resource('PPC ',128) is NULL: nothing installed"); LogFlush(); return; }
    sz = GetHandleSize(h);
    img = NewPtrSys(sz);
    if (img == NULL) { Lg("!! InstallMe: NewPtrSys(%ld) failed: nothing installed", (long)sz); LogFlush(); return; }
    HLock(h); BlockMoveData(*h, img, sz); HUnlock(h);
    (void)HoldMemory(img, sz);                              /* VM: the resident code never pages out */
    if (RegistryCStrEntryLookup(NULL, "Devices", &devices) != noErr) {
        Lg("!! InstallMe: no Devices node: nothing installed"); LogFlush(); DisposePtr(img); return;
    }
    err = RegistryCStrEntryCreate(&devices, "KeyboardLight", &node);
    (void)RegistryEntryIDDispose(&devices);
    if (err != noErr) {
        Lg("!! InstallMe: creating Devices:KeyboardLight: error %d: nothing installed", (int)err);
        LogFlush(); DisposePtr(img); return;
    }
    err = InstallDriverFromMemory(img, (long)sz, "\pKbdLightDrvr", &node, 48, 127, &ref);
    Lg("  (InstallMe: InstallDriverFromMemory %d%s, driver %d)", (int)err,
       err == noErr ? ": the resident copy's kInitialize ran above" : ": NOT INSTALLED", (int)ref);
    LogFlush();
}

OSErr DoDriverIO(AddressSpaceID spaceID, IOCommandID cmdID, IOCommandContents contents, IOCommandCode code,
                 IOCommandKind kind)
{
    OSErr err = noErr;
    (void)spaceID; (void)contents;
    switch (code) {
    case kInitializeCommand: KlInstall(); err = noErr; break;   /* always noErr: a failure stands down, never unloads */
    case kOpenCommand: case kCloseCommand:
    case kFinalizeCommand: case kSupersededCommand:
    case kReplaceCommand: case kKillIOCommand:  err = noErr; break;
    case kReadCommand: case kWriteCommand:      err = ioErr; break;
    case kControlCommand: err = noErr; break;
    case kStatusCommand:  err = statusErr; break;
    default:              err = paramErr; break;
    }
    if (kind & kImmediateIOCommandKind) return err;
    return (OSErr)IOCommandIsComplete(cmdID, (short)err);
}
