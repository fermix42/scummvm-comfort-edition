// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_MENU_SOUND_H
#define MACVENTURE_AMIGA_MENU_SOUND_H

#include "common/scummsys.h"

namespace MacVenture {

enum AmigaMenuSoundPolicy {
	kNoAmigaMenuSound,
	kDejaVu2MenuSound,
	kShadowgateMenuSound
};

/** Counter state belongs to native-equivalent menu messages, not raw gestures. */
class AmigaMenuSoundCounter {
public:
	void nonMenuEvent() { _counter = 0; }
	int32 counter() const { return _counter; }

	/** Return an ordinary cue ID, or -1 when this selection produces no sound. */
	int16 select(AmigaMenuSoundPolicy policy, uint16 menu, uint16 item) {
		if (menu != 0 || (policy != kShadowgateMenuSound && (policy != kDejaVu2MenuSound || item != 1)))
			return -1;
		// Do not let pathological repeated input wrap back into the sound window.
		if (_counter < 0x7fffffff)
			++_counter;
		const int32 first = policy == kDejaVu2MenuSound ? 15 : 16;
		const int32 last = policy == kDejaVu2MenuSound ? 34 : 38;
		return _counter >= first && _counter <= last ? int16(_counter - 15) : -1;
	}

private:
	int32 _counter = -1;
};

} // namespace MacVenture

#endif
