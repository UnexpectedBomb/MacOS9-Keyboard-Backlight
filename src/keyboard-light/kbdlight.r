/* Keyboard Light (the file is "Keyboard Backlight Extension" since run 43): the 68K INIT code resource
 * (kbdlight_init.flt) and the resident PowerPC fragment (kbdlight_resident.pef) as 'PPC ' (128), which the INIT
 * loads with Get1Resource. The 'vers' numbers and strings come from kbdlight_ver.h, the C sources' own, so Get Info
 * and the log's banner agree. The popup's icons ('icl8' and 'ICN#' 128 and 129) are make-icons.py's
 * kbdlight_icons.r; the resident part copies them at start-up.
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include "Retro68.r"
#include "Types.r"
#include "Balloons.r"
#include "kbdlight_ver.h"
#include "kbdlight_icons.r"
/* The file's own Finder icon (2026-12-17, made in Iconographer from the popup's icons): the family at -16455, generated
 * by scripts/custom-icon-to-r.py from a file that wore it. The other half, the hasCustomIcon Finder flag, is set by
 * build-kbdlight.sh (scripts/set-custom-icon.py). */
#include "keyboard_backlight_icon.r"

type 'INIT' {
	RETRO68_CODE_TYPE
};

resource 'INIT' (128, locked) {
	dontBreakAtEntry, $$read("kbdlight_init.flt");
};

data 'PPC ' (128) {
	$$read("kbdlight_resident.pef")
};

resource 'vers' (1, "Keyboard Backlight Extension") {
	KL_VERS_MAJOR,
	KL_VERS_MINOR,
	KL_VERS_STAGE,
	KL_VERS_REV,
	verUS,
	KL_VERSION,
	KL_VERS_LONG
};

/* The description, since 2026-12-26: what Extensions Manager shows under "Show Item Information" and Balloon Help over
 * the file. 'hfdr' -5696 (kHMHelpID), one string, laid out as ATI's own extensions have it: at most 255 characters, the
 * file's name first, no version, and \r for a new line (Rez makes \n a line feed). build-kbdlight.sh checks it with
 * check-desc.py. */
resource 'hfdr' (-5696, purgeable) {
	HelpMgrVersion, hmDefaultOptions, 0, 0,
	{
		HMStringItem {
			"Keyboard Backlight Extension\r\rMakes the keyboard light keys of the 15-inch PowerBook G4 (PowerBook5,4) "
			"work: F8 turns the light on or off, F9 dims it and F10 brightens it. The light is off each time the "
			"computer starts up."
		}
	}
};
