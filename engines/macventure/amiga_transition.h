// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_TRANSITION_H
#define MACVENTURE_AMIGA_TRANSITION_H

#include "common/scummsys.h"
#include "common/rect.h"

namespace MacVenture {

/** Finite pixel-copy order, independent of the game random-number stream. */
class AmigaTransitionOrder {
public:
	AmigaTransitionOrder() : _state(1), _done(false) {}

	bool next(Common::Point &point) {
		while (!_done) {
			const bool carry = _state & 1;
			_state >>= 1;
			if (carry)
				_state ^= 0x6000;
			_done = _state == 1;
			const uint x = _state & 255;
			const uint y = _state >> 8;
			if (x < 160 && y < 100) {
				point = Common::Point(x, y);
				return true;
			}
		}
		return false;
	}

private:
	uint16 _state;
	bool _done;
};

} // namespace MacVenture

#endif
