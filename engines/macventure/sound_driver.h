/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_SOUND_DRIVER_H
#define MACVENTURE_SOUND_DRIVER_H

#include "common/array.h"
#include "common/endian.h"
#include "common/util.h"

namespace MacVenture {

enum CustomSoundKind {
	kRepeatingSample,
	kSampleAndNoise
};

struct CustomSoundProfile {
	CustomSoundKind kind;
	Common::Array<byte> samples;
	uint32 suffixStart;
};

/** Decode immutable custom-sound samples without consuming playback RNG.
 * Rejected resources leave the previous profile intact. The two supported
 * profiles require a neutral padding codeword and a bounded held-sample table.
 */
inline bool decodeCustomSoundProfile(const Common::Array<byte> &resource, CustomSoundProfile &result) {
	if (resource.size() < 6 || resource.size() > 16 * 1024 * 1024)
		return false;
	const byte mode = resource[5];
	if (mode != 0x1a && mode != 0x18)
		return false;
	const uint table = mode == 0x1a ? 0x220 : 0x252;
	if (resource.size() < table + 26 || resource[table + 8] != 0x80)
		return false;
	const uint32 declared = READ_BE_UINT32(resource.data() + table + 16);
	const uint16 divisor = uint16(READ_BE_UINT32(resource.data() + table + 22) >> 8);
	if (declared <= 6 || !divisor)
		return false;
	const uint32 packed = declared - 6;
	const uint repeat = 256 / divisor;
	if (!repeat || uint64(table) + 26 + packed > resource.size() ||
		uint64(packed) * 2 * repeat > 16 * 1024 * 1024 || (mode == 0x18 && packed <= 4096))
		return false;
	CustomSoundProfile decoded;
	decoded.kind = mode == 0x1a ? kRepeatingSample : kSampleAndNoise;
	decoded.suffixStart = mode == 0x18 ? 4096 * 2 * repeat : 0;
	decoded.samples.reserve(packed * 2 * repeat);
	for (uint32 i = 0; i < packed; ++i) {
		const byte value = resource[table + 26 + i];
		for (uint nibble = 0; nibble < 2; ++nibble) {
			const byte sample = resource[table + ((value >> (nibble * 4)) & 15)];
			for (uint hold = 0; hold < repeat; ++hold)
				decoded.samples.push_back(sample);
		}
	}
	result = decoded;
	return true;
}

/**
 * Serialized custom sound state, advanced once per emulated sound callback.
 * The caller owns synchronization for starting, advancing and stopping playback.
 * The immutable profile must outlive playback. Random words come from the
 * caller's shared generator; constructing, stopping and idle ticks consume none.
 * Output contains unsigned 8-bit PCM writes, not resampled host audio. An empty
 * frame represents a delay without device writes. Undefined padding uses 0x80.
 */
class CustomSoundDriver {
public:
	CustomSoundDriver() : _profile(nullptr), _phase(kStopped), _cursor(0), _left(0), _delay(0), _amplitude(254) {}

	template<class RandomWord>
	bool start(const CustomSoundProfile &profile, RandomWord &nextWord) {
		if (profile.samples.empty() || profile.samples.size() > 16 * 1024 * 1024 ||
			(profile.kind != kRepeatingSample && profile.kind != kSampleAndNoise) ||
			(profile.kind == kSampleAndNoise && profile.suffixStart >= profile.samples.size()))
			return false;
		_profile = &profile;
		_cursor = 0;
		_delay = 0;
		_amplitude = 254;
		_left = profile.kind == kRepeatingSample ? (uint16(nextWord()) & 3) + 3 : 4;
		_phase = kSamples;
		return true;
	}

	void stop() {
		_profile = nullptr;
		_phase = kStopped;
	}

	bool isActive() const { return _phase != kStopped; }
	uint remainingPasses() const { return _left; }
	uint delayTicks() const { return _delay; }
	byte noiseAmplitude() const { return _amplitude; }

	/** Return one callback's writes; a successful final callback may stop playback. */
	template<class RandomWord>
	bool nextFrame(RandomWord &nextWord, Common::Array<byte> &output) {
		output.clear();
		if (!isActive())
			return false;
		if (_phase == kSampleEnded) {
			if (_profile->kind == kRepeatingSample) {
				appendPadding(output, kFrameSamples);
				_delay = (uint16(nextWord()) & 31) + 1;
				--_left;
				_cursor = 0;
				_phase = kDelay;
				return true;
			}
			if (--_left) {
				_cursor = _profile->suffixStart;
				_phase = kSamples;
			} else {
				_phase = kNoise;
			}
		}
		if (_phase == kDelay) {
			if (_delay) {
				--_delay;
				return true;
			}
			if (!_left) {
				appendPadding(output, kFrameSamples);
				stop();
				return true;
			}
			_phase = kSamples;
		}
		if (_phase == kSamples) {
			const uint count = MIN<uint>(kFrameSamples, _profile->samples.size() - _cursor);
			for (uint i = 0; i < count; ++i)
				output.push_back(_profile->samples[_cursor++]);
			appendPadding(output, kFrameSamples - count);
			if (_cursor == _profile->samples.size())
				_phase = kSampleEnded;
			return true;
		}
		while (output.size() < kFrameSamples) {
			for (uint phase = 0; phase < 2; ++phase) {
				const byte value = phase ? byte(-_amplitude) : _amplitude;
				const uint count = ((uint16(nextWord()) & 7) + 1) * 8;
				for (uint i = 0; i < count && output.size() < kFrameSamples; ++i)
					output.push_back(value);
				if (output.size() == kFrameSamples)
					return true;
			}
			if (_amplitude == 128) {
				// The terminating callback adds a complete padding block.
				appendPadding(output, kFrameSamples);
				stop();
				return true;
			}
			_amplitude -= 2;
		}
		return true;
	}

private:
	enum Phase { kStopped,
				 kSamples,
				 kSampleEnded,
				 kDelay,
				 kNoise };
	enum { kFrameSamples = 370 };
	static void appendPadding(Common::Array<byte> &output, uint count) {
		for (uint i = 0; i < count; ++i)
			output.push_back(0x80);
	}
	const CustomSoundProfile *_profile;
	Phase _phase;
	uint32 _cursor;
	uint _left;
	uint _delay;
	byte _amplitude;
};

} // namespace MacVenture

#endif
