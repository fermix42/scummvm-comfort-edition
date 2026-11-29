/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef AGI_RANDOM_ST10_H
#define AGI_RANDOM_ST10_H

#include "common/scummsys.h"

namespace Agi {

// KQ2 ST 1.0 $4d88/$4daa/$03fa/$700c. The host supplies only initial
// entropy; every subsequent interpreter consumer shares this 16-bit state.
class AtariST10Random {
	uint16 _state = 0;
	uint32 _draws = 0;

public:
	void setState(uint16 state) {
		_state = state;
		_draws = 0;
	}
	void initialize(uint16 entropy) {
		setState(entropy);
		next();
		next();
	}
	byte next() {
		_state = uint16(uint32(_state) * 0x7c4dU + 1);
		++_draws;
		return byte(_state ^ (_state >> 8));
	}
	byte script() {
		byte value;
		do {
			value = next();
		} while (value > 250);
		return value;
	}
	byte direction() { return next() % 9; }
	uint16 state() const { return _state; }
	uint32 draws() const { return _draws; }
};

} // namespace Agi
#endif
