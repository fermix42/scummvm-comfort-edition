/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_SAMPLED_SOUND_H
#define MACVENTURE_SAMPLED_SOUND_H

#include "common/array.h"
#include "common/endian.h"

namespace MacVenture {

struct SampledSoundData {
	Common::Array<byte> samples;
	uint32 rateFixed;
};

/** Decode the low-nibble-first 0x10 layout; leave output unchanged on failure. */
inline bool decodeSound10Samples(const Common::Array<byte> &resource, SampledSoundData &output) {
	const uint dataOffset = 0x1b2;
	if (resource.size() < dataOffset || resource.size() > 16 * 1024 * 1024 || resource[5] != 0x10)
		return false;
	const uint32 declaredLength = READ_BE_UINT32(resource.data() + 0x1a8);
	if (declaredLength < 6)
		return false;
	// The packed length includes the mode/rate header, not just sample bytes.
	const uint32 packedBytes = declaredLength - 6;
	if (packedBytes > 8 * 1024 * 1024 || packedBytes > resource.size() - dataOffset)
		return false;
	SampledSoundData decoded;
	decoded.rateFixed = READ_BE_UINT32(resource.data() + 0x1ae);
	if (!decoded.rateFixed)
		return false;
	decoded.samples.resize(packedBytes * 2);
	for (uint32 i = 0; i < packedBytes; ++i) {
		const byte packed = resource[dataOffset + i];
		decoded.samples[i * 2] = resource[0x198 + (packed & 15)];
		decoded.samples[i * 2 + 1] = resource[0x198 + (packed >> 4)];
	}
	output = decoded;
	return true;
}

} // namespace MacVenture

#endif
