/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_MACRANDOM_H
#define MACVENTURE_MACRANDOM_H

#include "common/scummsys.h"

namespace MacVenture {

/** Application-owned Macintosh random words; zero is a valid fixed state. */
class MacRandom {
public:
	MacRandom() : _seed(1) {}
	uint32 getSeed() const { return _seed; }
	bool setSeed(uint32 seed) {
		if (seed >= 0x7fffffff)
			return false;
		_seed = seed;
		return true;
	}
	uint16 nextWord() {
		_seed = uint32((uint64(_seed) * 16807) % 0x7fffffff);
		const uint16 word = uint16(_seed);
		return word == 0x8000 ? 0 : word;
	}

private:
	uint32 _seed;
};

} // namespace MacVenture

#endif
