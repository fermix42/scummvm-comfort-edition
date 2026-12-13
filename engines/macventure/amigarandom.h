// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGARANDOM_H
#define MACVENTURE_AMIGARANDOM_H

#include "common/scummsys.h"

namespace MacVenture {

/** Amiga interpreter random state. Every 32-bit state, including zero, is valid. */
class AmigaRandom {
public:
	uint32 getSeed() const { return _seed; }
	void setSeed(uint32 seed) { _seed = seed; }

	/** A zero bound returns a raw word; other bounds return [0, bound). */
	uint16 next(uint16 bound) {
		uint16 remaining = uint16(bound - 1);
		do {
			const bool carry = (_seed & 0x80000000) != 0;
			_seed <<= 1;
			if (carry || !_seed)
				_seed ^= 0x1d872b41;
			remaining >>= 1;
		} while (remaining);
		const uint16 word = uint16(_seed);
		return bound ? uint16((uint32(word) * bound) >> 16) : word;
	}

private:
	uint32 _seed = 0;
};
} // namespace MacVenture
#endif
