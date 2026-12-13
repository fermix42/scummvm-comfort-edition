/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_ABOUT_MUSIC_H
#define MACVENTURE_ABOUT_MUSIC_H

#include "common/array.h"
#include "common/endian.h"

namespace MacVenture {

struct AboutMusic {
	Common::Array<byte> samples;
	Common::Array<uint32> markers;
	uint32 openingTicks = 0;
	uint32 terminalTicks = 0;
};

/** Decode the bounded four-voice score; native instructions are never executed. */
inline bool decodeUninvitedAboutMusic(const Common::Array<byte> &program, AboutMusic &output) {
	if (program.size() < 0xf1e || program.size() > 65536 || READ_BE_UINT32(program.data()) != 0x61000278 ||
		READ_BE_UINT16(program.data() + 0x462) != 0x41fa || READ_BE_UINT16(program.data() + 0x486) != 0x43fa)
		return false;
	const int32 wave = 0x464 + int16(READ_BE_UINT16(program.data() + 0x464));
	const int32 score = 0x488 + int16(READ_BE_UINT16(program.data() + 0x488));
	if (wave < 0 || uint32(wave) > program.size() - 256 || score < 0)
		return false;
	uint32 position = score;
	AboutMusic decoded;
	uint32 phases[4] = {0, 0, 0, 0};
	uint32 rates[4] = {0, 0, 0, 0};
	uint32 ticks = 0;
	auto readRates = [&]() {
		if (position > program.size() || program.size() - position < 16)
			return false;
		for (uint voice = 0; voice < 4; ++voice) {
			rates[voice] = READ_BE_UINT32(program.data() + position);
			position += 4;
		}
		return true;
	};
	auto append = [&](uint32 duration) {
		const uint32 limit = 16 * 1024 * 1024;
		if (duration > 3600 || uint64(duration) * 370 > limit - decoded.samples.size())
			return false;
		for (uint32 sample = 0; sample < duration * 370; ++sample) {
			int mixed = 0;
			for (uint voice = 0; voice < 4; ++voice) {
				phases[voice] += rates[voice];
				mixed += int(program[wave + ((phases[voice] >> 16) & 255)]) - 128;
			}
			decoded.samples.push_back(byte(128 + mixed / 4));
		}
		ticks += duration;
		return true;
	};
	if (!append(60))
		return false;
	for (uint chord = 0; chord < 8; ++chord) {
		if (!readRates() || !append(10))
			return false;
		if (chord % 4 < 3) {
			for (uint voice = 0; voice < 4; ++voice)
				rates[voice] = 0;
			if (!append(2))
				return false;
		} else if (!append(60)) {
			return false;
		}
	}
	decoded.openingTicks = ticks;
	if (!append(1))
		return false;
	uint counter = 1;
	uint32 lastDuration = 0;
	for (uint event = 0; event < 256 && counter < 44; ++event) {
		if (position > program.size() || program.size() - position < 20)
			return false;
		const uint16 duration = uint16(READ_BE_UINT32(program.data() + position));
		position += 4;
		if (!duration || !readRates())
			return false;
		if (duration != 2) {
			++counter;
			decoded.markers.push_back(ticks);
		}
		lastDuration = duration;
		if (!append(duration))
			return false;
	}
	if (counter != 44 || lastDuration > 58 || position > program.size() || program.size() - position < 40)
		return false;
	decoded.terminalTicks = decoded.markers.back();
	if (uint16(READ_BE_UINT32(program.data() + position)) != 2)
		return false;
	position += 4;
	if (!readRates() || !append(2) || uint16(READ_BE_UINT32(program.data() + position)) != 0)
		return false;
	position += 4;
	if (!readRates() || !append(58 - lastDuration) || !readRates() || !append(58) || !readRates() || !append(70))
		return false;
	output.samples.swap(decoded.samples);
	output.markers.swap(decoded.markers);
	output.openingTicks = decoded.openingTicks;
	output.terminalTicks = decoded.terminalTicks;
	return true;
}

} // End of namespace MacVenture

#endif
