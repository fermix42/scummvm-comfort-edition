// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_CLICK_H
#define MACVENTURE_AMIGA_CLICK_H

#include "common/scummsys.h"

namespace MacVenture {

/** Button-down timing, independent of gesture completion and selection state. */
class AmigaClickHistory {
public:
	bool press(uint32 timestamp, uint32 interval) {
		const bool doubleClick = _valid && uint32(timestamp - _previous) < interval;
		_previous = timestamp;
		_valid = true;
		return doubleClick;
	}

	void reset() { _valid = false; }

private:
	uint32 _previous = 0;
	bool _valid = false;
};

} // namespace MacVenture

#endif
