/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_PROCEDURAL_SOUND_H
#define MACVENTURE_PROCEDURAL_SOUND_H

#include "common/array.h"
#include "common/stream.h"

namespace MacVenture {

struct NoiseProfile {
	NoiseProfile(uint16 count = 0, uint16 mask = 0, byte level = 0, byte step = 0, uint32 frequency = 0) : samples(count), runMask(mask), amplitude(level), decrement(step), rate(frequency) {}
	uint16 samples;
	uint16 runMask;
	byte amplitude;
	byte decrement;
	uint32 rate;
};

/** Recognize bounded noise-program layouts without executing native code. */
inline bool readNoiseProfile(Common::SeekableReadStream &stream, uint32 size, NoiseProfile &profile) {
	if (size < 0xa0 || uint64(size) > uint64(stream.size()))
		return false;
	stream.seek(0);
	if (stream.readUint32BE() != 0x0c400000)
		return false;
	NoiseProfile candidate;
	uint32 maskPosition;
	switch (stream.readUint16BE()) {
	case 0x666e:
		candidate = NoiseProfile(1024, 7, 255, 1, 0x2000);
		maskPosition = 0x94;
		break;
	case 0x6666:
		candidate = NoiseProfile(262, 3, 224, 0, 0x8000);
		maskPosition = 0x8c;
		break;
	case 0x6670:
		candidate = NoiseProfile(256, 3, 255, 2, 0x2000);
		maskPosition = 0x96;
		break;
	default:
		return false;
	}
	stream.seek(0xa);
	if (stream.readUint16BE() != 0x203c || stream.readUint32BE() != uint32(candidate.samples) + 10)
		return false;
	stream.seek(0x18);
	if (stream.readUint16BE() != 0x297c || stream.readUint32BE() != uint32(candidate.samples) + 6 || stream.readUint16BE() != 0x24)
		return false;
	stream.seek(0x28);
	if (stream.readUint16BE() != 0x4258 || stream.readUint16BE() != 0x20fc || stream.readUint32BE() != candidate.rate ||
		stream.readUint16BE() != 0x343c || stream.readUint16BE() != candidate.samples ||
		stream.readUint16BE() != 0x163c || stream.readUint16BE() != candidate.amplitude)
		return false;
	stream.seek(candidate.decrement ? 0x4a : 0x44);
	const uint16 step = candidate.decrement == 1 ? 0x5303 : candidate.decrement == 2 ? 0x5503
																					 : 0x60f2;
	if (stream.readUint16BE() != step)
		return false;
	stream.seek(maskPosition);
	if (stream.readUint16BE() != 0x0240 || stream.readUint16BE() != candidate.runMask || stream.err())
		return false;
	profile = candidate;
	return true;
}

/** Generate anew for each play, consuming the caller's shared random words. */
template<class RandomWord>
bool generateNoise(const NoiseProfile &profile, RandomWord nextWord, Common::Array<byte> &output) {
	if (!profile.samples || profile.samples > 16 * 1024 || (profile.runMask != 3 && profile.runMask != 7) ||
		!profile.rate || profile.rate > 0x10000)
		return false;
	Common::Array<byte> decoded;
	decoded.reserve(profile.samples);
	byte amplitude = profile.amplitude;
	while (decoded.size() < profile.samples) {
		for (uint phase = 0; phase < 2 && decoded.size() < profile.samples; ++phase) {
			const uint count = (uint16(nextWord()) & profile.runMask) + 1;
			const byte value = phase ? byte(-amplitude) : amplitude;
			for (uint i = 0; i < count && decoded.size() < profile.samples; ++i)
				decoded.push_back(value);
		}
		if (amplitude != 128)
			amplitude -= profile.decrement;
	}
	output.swap(decoded);
	return true;
}

} // namespace MacVenture

#endif
