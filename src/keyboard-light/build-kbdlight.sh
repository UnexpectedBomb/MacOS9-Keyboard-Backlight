#!/bin/bash
# build-kbdlight.sh -- Keyboard Light, in two toolchains, packed by Rez. Written 2026-12-17 (run 42).
#
#   ./build-kbdlight.sh          the Mac's build   -> build/normal/Keyboard Backlight Extension(.bin)
#   ./build-kbdlight.sh qtest    QEMU's (KL_QTEST) -> build/qtest/Keyboard Backlight Extension(.bin)   NEVER for a Mac
#   ./build-kbdlight.sh --pack <tested Keyboard Backlight Extension .bin>
#                                                  -> build/pack/Keyboard Backlight Extension(.bin)
#                                that file's code, its 'INIT' and 'PPC ' 128, byte for byte, packed again with this
#                                kbdlight.r: nothing is compiled. For a change to the other resources alone, so that
#                                the code stays the code that was tested (2026-12-26: Get Info's text, the description)
#
#   1. PowerPC fragment  kbdlight_resident.pef  (cmake: MakePEF + main -> DoDriverIO)
#   2. 68K INIT          kbdlight_init.flt      (m68k-apple-macos-gcc -Wl,--mac-flat)
#   3. Rez               "$NAME" (type INIT; resource fork) and "$NAME.bin" (MacBinary)
#   4. the custom icon   its own Finder icon: hasCustomIcon set, then check-icon.py
#   5. what OS 9 shows   check-vers.py: the number alone in Get Info, Extensions Manager and Apple System Profiler;
#                        check-desc.py: the description under Extensions Manager's "Show Item Information"; with --pack
#                        also: the code in the new file is the given file's
# The file was "Keyboard Light" through 0.1d1 (run 42), and is "Keyboard Backlight Extension" since 2026-12-17 (run 43).
# The log keeps its first name, "Keyboard Light Log". Two copies under two names would both load and fight over the
# ADB hook: keep one.
# The tools (check-icon.py, bin-resource.py and the others) are in scripts/ at the top of the repository.
# Recovery from a bad extension: hold Shift at startup (extensions off), then remove it.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
TOOLS="$HERE/../../scripts"
RB="$HOME/Retro68-build"
M68KGCC="$RB/toolchain-m68k/bin/m68k-apple-macos-gcc"
REZ="$RB/toolchain/bin/Rez"
RINC="$RB/toolchain-m68k/m68k-apple-macos/RIncludes"
LIBRETRO_R="$(dirname "$(find "$HOME/Retro68" "$RB" -name Retro68.r 2>/dev/null | head -1)")"
TC="$RB/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake"

VARIANT="${1:-normal}"
PACK=""; DEF=""; CFLAGS_ARG=""
case "$VARIANT" in
  normal) ;;
  qtest)  DEF="-DKL_QTEST"; CFLAGS_ARG="-DCMAKE_C_FLAGS=-DKL_QTEST" ;;
  --pack) PACK="${2:?usage: build-kbdlight.sh --pack <tested Keyboard Backlight Extension .bin>}"; VARIANT="pack"
          [ -f "$PACK" ] || { echo "FATAL: no such file: $PACK"; exit 1; } ;;
  *) echo "usage: $0 [normal|qtest|--pack <tested Keyboard Backlight Extension .bin>]"; exit 2 ;;
esac
BD="$HERE/build/$VARIANT"
NAME="Keyboard Backlight Extension"
mkdir -p "$BD"
if [ -n "$PACK" ]; then     # first: the file given may be build/pack's own, which the rm below removes
    python3 -I "$TOOLS/bin-resource.py" "$PACK" "INIT" 128 "$BD/.given.flt"
    python3 -I "$TOOLS/bin-resource.py" "$PACK" "PPC " 128 "$BD/.given.pef"
fi
rm -f "$BD/kbdlight_resident.pef" "$BD/kbdlight_init.flt" "$BD/$NAME" "$BD/$NAME.bin" "$BD/$NAME.dsk" "$BD/$NAME.rez.bin" \
      "$BD/Keyboard Light" "$BD/Keyboard Light.bin" "$BD/Keyboard Light.dsk"     # (the old name's, never stale)

if [ -n "$PACK" ]; then
echo "=== 1, 2. skipped: the code is that of $PACK ==="
cp "$BD/.given.pef" "$BD/kbdlight_resident.pef"
cp "$BD/.given.flt" "$BD/kbdlight_init.flt"
ls -l "$BD/kbdlight_resident.pef" "$BD/kbdlight_init.flt"
else
echo "=== 1. kbdlight_resident.pef ($VARIANT) ==="
cmake -S "$HERE" -B "$BD" -DCMAKE_TOOLCHAIN_FILE="$TC" $CFLAGS_ARG >/dev/null
if ! cmake --build "$BD" --target kbdlight_pef > "$BD/pef-build.log" 2>&1; then
    command grep -E 'warning|error' "$BD/pef-build.log" || tail -20 "$BD/pef-build.log"
    echo "FATAL: the PowerPC build failed (all of it: $BD/pef-build.log)"; exit 1
fi
command grep -E 'warning|patch-pef-main' "$BD/pef-build.log" || true
[ -s "$BD/kbdlight_resident.pef" ] || { echo "FATAL: kbdlight_resident.pef not built"; exit 1; }
ls -l "$BD/kbdlight_resident.pef"

echo "=== 2. kbdlight_init.flt (68K INIT) ==="
"$M68KGCC" -Wall -Wno-multichar -O2 $DEF -I"$HERE" -Wl,--mac-flat "$HERE/kbdlight_init.c" -o "$BD/kbdlight_init.flt"
ls -l "$BD/kbdlight_init.flt"
fi

echo "=== 3. Rez -> $NAME ==="
cp "$HERE/kbdlight.r" "$BD/pack.r"
cp "$HERE/kbdlight_ver.h" "$BD/kbdlight_ver.h"
( cd "$BD" && "$REZ" -I"$LIBRETRO_R" -I"$RINC" -I"$HERE" pack.r \
    -o "$NAME.bin" --cc "$NAME.dsk" --cc "$NAME" -t INIT -c kbLt )
ls -l "$BD/$NAME.bin" "$BD/$NAME"

# The Finder icon, as the ATI R3xx extensions wear theirs: Rez put the family at -16455 (keyboard_backlight_icon.r); set-custom-icon.py sets hasCustomIcon and recomputes the MacBinary CRC, writing a new
# file, and the fork-ful copy (QEMU's) gets the flag in its FinderInfo (bytes 8-9 = fdFlags). The .dsk keeps Rez's.
echo "=== 4. the custom icon ==="
mv "$BD/$NAME.bin" "$BD/$NAME.rez.bin"
python3 -I "$TOOLS/set-custom-icon.py" "$BD/$NAME.rez.bin" "$BD/$NAME.bin" --name "$NAME"
rm -f "$BD/$NAME.rez.bin"
FI="$(xattr -px com.apple.FinderInfo "$BD/$NAME" | tr -d ' \n')"
FI="$(python3 -I -c 'import sys; h=bytearray.fromhex(sys.argv[1]); h[8]|=0x04; print(h.hex())' "$FI")"
xattr -wx com.apple.FinderInfo "$FI" "$BD/$NAME"
python3 -I "$TOOLS/check-icon.py" "$BD/$NAME.bin" "$HERE/keyboard_backlight_icon.r"
[ "$(xattr -p com.apple.FinderInfo "$BD/$NAME" 2>/dev/null | head -c 8)" = "INITkbLt" ] || \
    { echo "FATAL: the fork-ful copy is not INIT/kbLt"; exit 1; }
[ $(( 0x$(xattr -px com.apple.FinderInfo "$BD/$NAME" | tr -d ' \n' | cut -c17-18) & 4 )) = 4 ] || \
    { echo "FATAL: the fork-ful copy lacks hasCustomIcon"; exit 1; }

echo "=== 5. the version: the number alone in Get Info, Extensions Manager and ASP (the rule of 2026-12-22) ==="
NUM="$(sed -n 's/^#define KL_VERSION *"\([^"]*\)".*/\1/p' "$HERE/kbdlight_ver.h")"
[ -n "$NUM" ] || { echo "FATAL: no KL_VERSION in kbdlight_ver.h"; exit 1; }
python3 -I "$TOOLS/check-vers.py" "$BD/$NAME.bin" "$NUM" || { echo "FATAL: the 'vers' is not $NUM alone"; exit 1; }
python3 -I "$TOOLS/check-desc.py" "$BD/$NAME.bin" || { echo "FATAL: no good description for Extensions Manager"; exit 1; }
if [ -n "$PACK" ]; then     # the code, read back out of the new file
    python3 -I "$TOOLS/bin-resource.py" "$BD/$NAME.bin" "INIT" 128 "$BD/.new.flt"
    python3 -I "$TOOLS/bin-resource.py" "$BD/$NAME.bin" "PPC " 128 "$BD/.new.pef"
    cmp "$BD/.given.flt" "$BD/.new.flt" && cmp "$BD/.given.pef" "$BD/.new.pef" || \
        { echo "FATAL: the code changed in packing"; exit 1; }
    rm -f "$BD/.given.flt" "$BD/.given.pef" "$BD/.new.flt" "$BD/.new.pef"
    echo "the code is the given file's, byte for byte"
fi
echo "=== done ($VARIANT): md5 .bin $(md5 -q "$BD/$NAME.bin"), pef $(md5 -q "$BD/kbdlight_resident.pef") ==="
