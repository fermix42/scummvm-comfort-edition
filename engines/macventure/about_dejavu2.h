/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_ABOUT_DEJAVU2_H
#define MACVENTURE_ABOUT_DEJAVU2_H

#include "common/array.h"
#include "common/endian.h"
#include "common/util.h"

namespace MacVenture {

struct AboutPlacement {
	int16 picture;
	int16 mask;
	int16 x;
	int16 y;
};

/** Decode bounded resource placements without publishing partial output. */
inline bool decodeAboutPlacements(const Common::Array<byte> &data, Common::Array<AboutPlacement> &output) {
	if (data.empty() || data.size() % 8 || data.size() > 64 * 8)
		return false;
	Common::Array<AboutPlacement> placements;
	for (uint i = 0; i < data.size(); i += 8) {
		AboutPlacement placement = {int16(READ_BE_UINT16(data.data() + i)), int16(READ_BE_UINT16(data.data() + i + 2)),
									int16(READ_BE_UINT16(data.data() + i + 4)), int16(READ_BE_UINT16(data.data() + i + 6))};
		placements.push_back(placement);
	}
	output.swap(placements);
	return true;
}

/** Presentation-local arithmetic; never consumes the gameplay random source. */
class AboutLocalRandom {
public:
	explicit AboutLocalRandom(uint32 seed) : _seed(seed) {}
	uint16 next() {
		_seed = _seed * 1103515245U + 12345U;
		return uint16((_seed >> 16) & 0x7fff);
	}
	uint32 seed() const { return _seed; }

private:
	uint32 _seed;
};

/** Shuffle credits, consuming the final modulo-one draw as well. */
inline bool shuffleAboutCredits(uint count, AboutLocalRandom &random, Common::Array<uint> &output) {
	if (!count || count > 64)
		return false;
	Common::Array<uint> order;
	for (uint i = 0; i < count; ++i)
		order.push_back(i);
	for (uint i = count; i; --i) {
		const uint index = random.next() % i;
		SWAP(order[i - 1], order[index]);
	}
	output.swap(order);
	return true;
}

} // namespace MacVenture

#endif
