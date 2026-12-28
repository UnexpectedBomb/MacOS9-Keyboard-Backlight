/* kbdlight_ver.h -- Keyboard Light's version, read by both the C sources and kbdlight.r (Rez), so the log's banner
 * and Get Info cannot disagree.
 * 0.2d2 (run 50): the light's transfer runs inside a secondary interrupt handler, one at a time with CPU Speed
 * 0.1d4's heat brake reads and the CPU temperature module's on the same controller.
 * 1.0 (2026-12-20, after run 51): the first release, the file "Keyboard Backlight Extension" 1.0. It is 0.2d2's code
 * (runs 50 and 51) at the release stage; nothing in the code depends on the stage. It still logs every packet of the
 * buttons device (the keyboard's special keys, not its typing) to "Keyboard Light Log" (the name kept from run 42),
 * which starts over once it passes 2 MB (kbdlight_init.c).
 * 2026-12-26, still 1.0: Get Info shows the number alone, as in all my extensions since 2026-12-22 (before, a description
 * followed it). Only the 'vers' text changed: the code is 1.0's, byte for byte (build-kbdlight.sh --pack). What the file does is
 * said by its name and its README. */
#define KL_VERSION     "1.0"
#define KL_VERS_MAJOR  0x01
#define KL_VERS_MINOR  0x00
#define KL_VERS_STAGE  release              /* 0x80; Retro68's multiversal 'vers' type has no "final" */
#define KL_VERS_STAGE_BYTE 0x80             /* the same stage, for C (the driver description, kbdlight_resident.c);
                                               through 0.2d2 a literal 0x20 there */
#define KL_VERS_REV    0
#define KL_VERS_LONG   KL_VERSION           /* Get Info's; checked by scripts/check-vers.py in build-kbdlight.sh */
#define KL_LOG_NAME    "Keyboard Light Log"
