# Building Keyboard Backlight Extension

## What you need

- A Mac running macOS, with [Retro68](https://github.com/autc04/Retro68) built for **both** targets, PowerPC and 68K. The scripts
  expect the source in `~/Retro68` and the build in `~/Retro68-build`, the PowerPC compiler in `toolchain/` and the 68K one in
  `toolchain-m68k/`. Retro68 puts both into `toolchain/`, so give that folder its second name once:
  `ln -s toolchain ~/Retro68-build/toolchain-m68k`. The release was built with GCC 12.2.0 from Retro68's commit 83b9c8d2c5.
  Retro68 of December 2026 has GCC 16.1, which I have not tried.
- With Homebrew's Boost 1.90 that commit stops at once, because Boost has no separate `system` library any more. Take the word
  `system` out of the line `find_package(Boost COMPONENTS ...)` in the `CMakeLists.txt` of Retro68's `ConvertObj`, `PEFTools`,
  `ResourceFiles` and `Rez`.
- Apple's Universal Interfaces 3.4, put into Retro68 before it is built (Retro68's README says how). The interfaces that come
  with Retro68 lack some of the headers used here, such as `NameRegistry.h` and `DriverServices.h`.
- CMake 3.13 or later, and Python 3.

## Build

```bash
src/keyboard-light/build-kbdlight.sh
```

The result is `src/keyboard-light/build/normal/Keyboard Backlight Extension.bin`, a MacBinary file to copy to the Mac and expand with
StuffIt Expander. The script stops at the first failure, and when the finished file's name, type, version, description or icon is not
what it should be.

`build-kbdlight.sh qtest` makes a second variant, in which an ordinary keyboard stands in for the PowerBook's, for the emulator QEMU.
Never install that one on a Mac.

## Checks

The logic of the keys, the levels and the popup's bar is in `kbdlight_logic.h`, which needs no Mac. Its test runs that very file:

```bash
cd src/keyboard-light/sim && cc -Wall -Wextra -O1 -o test_logic test_logic.c && ./test_logic
```

Mac OS 9 hangs when a program calls the File Manager or asks for memory from an interrupt. `irq-audit.py` follows every call from the
routines that run at interrupt level, and names each one that must not be made there. Run it after every change:

```bash
python3 -I src/keyboard-light/irq-audit.py
```

## Reproducing the release

| release file | bytes | md5 |
|---|---|---|
| `KeyboardBacklight_1.0.bin` | 159,616 | `5fdc4717caa8a076300e7317c1848eef` |

Your build has another md5. It differs in these things only:

- the date and time of the build, in the program and in the MacBinary header;
- the paths of two source files of Retro68's C library, `dtoa.c` and `mprec.c`, which the compiler leaves in the program. In the release,
  the name of the account they were built under is replaced by a neutral word of the same length.

## Source

| file | what it is |
|---|---|
| `src/keyboard-light/kbdlight_init.c` | the 68K INIT that Mac OS 9 runs at startup: it opens the log and starts the PowerPC part |
| `src/keyboard-light/kbdlight_resident.c` | the PowerPC part that stays: the keys, the light, the popup, the log |
| `src/keyboard-light/kbdlight_logic.h` | the keys and levels, without hardware or Mac OS |
| `src/keyboard-light/kbdlight.r`, `kbdlight_ver.h` | the resources, and the version |
| `src/keyboard-light/kbdlight_icons.r`, `make-icons.py` | the popup's two icons, and the script that draws them |
| `src/keyboard-light/keyboard_backlight_icon.r` | the Finder icon |
| `src/keywest/keywest_i2c.h` | reads and writes on the KeyWest I2C bus, ported from Linux |
| `src/albook-probe/probe_logic.h` | network chips' registers, from a test program of mine. The extension does not use it, but the release carries it, so it is here too |
| `scripts/` | the build's helpers and checks |

## Reading the comments

- **"Keyboard Light"** is the extension's first name. Its log still has it.
- **Numbered runs,** such as "run 41", are tests on my hardware. "The AlBook" is the PowerBook5,4.
- **AlBook Probe, CPU Speed, Sleep Assistant and NECQuiet** are other programs of mine. Some are in
  [my other repositories](https://github.com/UnexpectedBomb?tab=repositories), and some were only for tests.
- **[measured]** means seen in a log, and **[read]** seen in code.
