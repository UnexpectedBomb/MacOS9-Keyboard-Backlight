# Notices

Keyboard Backlight Extension as a whole is under the GNU General Public License, version 2; see [LICENSE](LICENSE). Some source files name
a license in their first lines, and that one is theirs. All the others are under the license of the whole.

Copyright (c) 2026 UnexpectedBomb, except for the parts below.

## Linux: the I2C bus

`src/keywest/keywest_i2c.h` reads and writes on Apple's KeyWest I2C controllers. Its two central functions are ported from Linux v6.12,
[arch/powerpc/platforms/powermac/low_i2c.c](https://github.com/torvalds/linux/blob/v6.12/arch/powerpc/platforms/powermac/low_i2c.c):

```text
SPDX-License-Identifier: GPL-2.0-or-later

Copyright (C) 2003-2005 Ben. Herrenschmidt (benh@kernel.crashing.org)
```

The file says what was changed, and when.

## Linux: the network chips' names

`src/albook-probe/probe_logic.h` has the names and numbers of network chips and of their registers as in Linux's
[drivers/net/sungem_phy.c](https://github.com/torvalds/linux/blob/v6.12/drivers/net/sungem_phy.c) and
[include/linux/sungem_phy.h](https://github.com/torvalds/linux/blob/v6.12/include/linux/sungem_phy.h), (c) 2002-2007 Benjamin
Herrenschmidt, and [drivers/net/ethernet/sun/sungem.h](https://github.com/torvalds/linux/blob/v6.12/drivers/net/ethernet/sun/sungem.h),
(C) 2000 David S. Miller. Those files are under version 2 of the license only, and that is why the extension as a whole is, too. The
extension does not use this part; [BUILD.md](BUILD.md) says why it is here.

## Apple: the icon's puzzle piece

The Finder icon is Mac OS 9's own picture for an extension, a puzzle piece by Apple, with a keyboard and a sun drawn into it.

## References

These were read to learn how the hardware works:

- **The light's controller:** [pommed](https://web.archive.org/web/2010/http://www.technologeek.org/projects/pommed/) 1.39 and pbbuttonsd
  0.7.9, two Linux programs for the keys of Apple's laptops, and Paul Collins's kblevel of 2006.
- **The keys' numbers:** Linux's `drivers/macintosh/adbhid.c`.
- **The Apple Desktop Bus after a sleep:** `ADBMgr.a` in the System 7.1-era sources in Elliot Nunn's [boot3](https://github.com/elliotnunn/boot3).
- **The popup:** Mac OS 9.2.2's own, whose calls to the Toolbox this one follows. None of Apple's code is here.
