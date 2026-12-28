# MacOS9-Keyboard-Backlight

**A Mac OS 9 extension that makes the keyboard light of the aluminum PowerBook G4 work, with its own keys.** Apple's lit keyboards came
after Mac OS 9, so Mac OS 9 has no driver for them: the light stays off, and its three keys do nothing. With Keyboard Backlight
Extension they work, with the same kind of popup that Mac OS 9 shows for the volume and brightness keys.

> **Status: 1.0, the first release.** It works on real hardware, on one 15-inch PowerBook G4 1.5 GHz (PowerBook5,4) running Mac OS
> 9.2.2. What runs there is the last test build before it, the same code under another version number. No other PowerBook has been
> tried. It is a hobby project, offered as-is.

## The keys

| Key | What it does |
|---|---|
| **F8** | turns the light off, or on again at its last level |
| **F9** | dims it |
| **F10** | brightens it |

Press them without the fn key. There are 17 levels from off to full. The light is off each time the PowerBook starts up, and the first F8
turns it on at half. After a sleep it comes back at the level it had.

## Compatible PowerBooks

| PowerBook | Model identifier | Keyboard Backlight Extension |
|---|---|---|
| 15-inch 1.5 GHz, 2004 | PowerBook5,4 | **Tested,** works |
| 15-inch 1.33 GHz, 2004 | PowerBook5,4 | **Expected,** if its keyboard has the light, which was an option |
| 17-inch 1.5 GHz, 2004 | PowerBook5,5 | **Expected** |
| 17-inch 1.33 GHz, late 2003 | PowerBook5,3 | **Expected** |
| 15-inch 1.25 GHz, late 2003 | PowerBook5,2 | **Expected** |
| 17-inch 1.0 GHz, early 2003 | PowerBook5,1 | **Expected** |
| 15-inch 1.0 GHz, late 2003 | PowerBook5,2 | **Expected,** if its keyboard has the light, which was an option |
| 15- and 17-inch of 2005 | PowerBook5,6 to 5,9 | Most likely not: their keyboard is on USB |
| all 12-inch models | PowerBook6,1, 6,2, 6,4 and 6,8 | No: their keyboard has no light |

**Tested** means that I ran it on that PowerBook. **Expected** means that nobody has tried it there yet, but it has the same kind of light and
keyboard.

Up to 2004 the keyboard is on the Apple Desktop Bus, and that is where the extension waits for the three keys. In the 15- and 17-inch models of 2005
Apple moved it to USB. There the extension should do nothing at all.

**To find the model identifier,** choose About This Mac from the Apple menu in Mac OS X, and click More Info. It is in the hardware
overview, in the line Model Identifier or Machine Model.

## What you need

- **A PowerBook that already runs Mac OS 9.2.2.** Apple made none of these for Mac OS 9, so each needs a patched Mac OS ROM file.
  [MacOS9-G4-Laptop-ROMs](https://github.com/UnexpectedBomb/MacOS9-G4-Laptop-ROMs) has mine for the PowerBook5,1 and 5,4, and says what is
  known about the others. The extension was only ever run with the PowerBook5,4's, but it uses nothing of it.
- **If you use my temperature module for the Control Strip,**
  [MacOS9-G4-CPU-Temp](https://github.com/UnexpectedBomb/MacOS9-G4-CPU-Temp), version 2.0 or later of it, and virtual memory off in the
  Memory control panel. The light and the temperature sensors are on the same internal bus, and only then do the two programs take turns
  on it.

## Install

1. Download `KeyboardBacklight_1.0.bin` from [Releases](../../releases), and expand it with StuffIt Expander.
2. Drop **Keyboard Backlight Extension** into the **Extensions** folder in the System Folder, and restart.

To remove it, drag it out of the Extensions folder and restart.

## Good to know

- In a game that fills the whole screen the popup should not appear, as with Mac OS 9's own popups.
- The extension writes `Keyboard Light Log` in the System Folder. It lists each press of the keyboard's special keys (brightness, volume and
  light), and never what you type. The log starts over when it has passed 2 MB.
- Install only one copy. Two copies under different names would fight over the keys.

## If something goes wrong

- **The PowerBook does not finish starting up:** hold Shift during startup, which turns all extensions off, and take the extension out.
- **The light does not react:** open an [issue](../../issues) with your PowerBook's model and the `Keyboard Light Log`. On a Mac where the
  extension does not find the light or the keys, it installs nothing, and the log says what was missing.

## How it works

The PowerBook's keyboard sends its special keys to Mac OS 9 as buttons on the Apple Desktop Bus. Apple's software knows the ones for volume
and brightness, and ignores those for the light. The extension puts its own routine in front of Apple's. Apple's routine still gets every
button, so the volume and brightness keys work as before, and the extension acts on the three for the light: it sends the new level to
the light's controller, a small chip on an I2C bus. A wake from sleep sets up the Apple Desktop Bus again, so the extension puts its
routine back each time, and sends the level again.

The popup is drawn the way Mac OS 9 draws its own, at the same place and for the same time.

## Building

See [BUILD.md](BUILD.md). The release file is built from this source.

## Credits and license

Developed by UnexpectedBomb, with engineering assistance from Claude (Anthropic).

Released under the **GNU General Public License, version 2**; see [LICENSE](LICENSE). The code that talks to the I2C bus is ported from
the Linux kernel, which has that license. [NOTICES.md](NOTICES.md) says what comes from where:

- **Benjamin Herrenschmidt** wrote Linux's driver for this I2C bus.
- The authors of **pommed** and **pbbuttonsd**, and **Paul Collins** with kblevel, found out how the light's controller works.
- **[Retro68](https://github.com/autc04/Retro68)** is the compiler and toolchain.

Mac OS and PowerBook are trademarks of Apple Inc. This is an independent, unofficial project, not affiliated with or endorsed by Apple.

## Related

- [MacOS9-G4-Laptop-ROMs](https://github.com/UnexpectedBomb/MacOS9-G4-Laptop-ROMs): Mac OS 9 on the 17- and 15-inch PowerBook G4
  (PowerBook5,1 and 5,4) and the 14-inch iBook G4 (PowerBook6,7), with everything each of them needs
- [MacOS9-CPU-Speed](https://github.com/UnexpectedBomb/MacOS9-CPU-Speed): full, half or automatic processor speed on these laptops
- [MacOS9-Radeon-R3xx](https://github.com/UnexpectedBomb/MacOS9-Radeon-R3xx): 3D games and faster windows on the Mobility Radeon 9600 and 9700
- [MacOS9-Sleep-Assistant](https://github.com/UnexpectedBomb/MacOS9-Sleep-Assistant): sleep and wake for G4 Macs with an NEC USB chip
