/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef SCI_GRAPHICS_MACMONO_H
#define SCI_GRAPHICS_MACMONO_H

#include "common/scummsys.h"

namespace Sci {

// Locate a monochrome pattern bank in the game's Macintosh data resource.
// The bank contains sixteen 12x8 patterns in padded big-endian words. Keep
// the game's patterns in its resources rather than distributing asset data.
inline int findMacSci0Patterns(const byte *data, uint32 size) {
	if (size < 256)
		return -1;
	int found = -1;
	for (uint32 offset = 0; offset <= size - 256; offset += 2) {
		bool valid = true;
		for (uint i = 0; i < 128 && valid; ++i) {
			const uint16 word = (data[offset + 2 * i] << 8) | data[offset + 2 * i + 1];
			valid = (word & 0xf000) == 0xf000;
			if (i < 8)
				valid = valid && word == 0xffff;
			if (i >= 120)
				valid = valid && word == 0xf000;
		}
		if (valid) {
			if (found >= 0)
				return -1; // An ambiguous resource is not a usable pattern bank.
			found = offset;
		}
	}
	return found;
}

inline byte macSci0MonoPixel(const uint16 *patterns, byte color, int x, int y) {
	return (patterns[(color & 15) * 8 + (y & 7)] & (1 << (11 - x % 12))) ? 0 : 1;
}

inline byte macSci0MonoCelPixel(const uint16 *patterns, byte color, int x, int y) {
	return (patterns[(color & 15) * 8 + (y & 7)] & (1 << (7 - (x & 7)))) ? 0 : 15;
}

} // namespace Sci

#endif
