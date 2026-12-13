/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef MACVENTURE_FOURTONES_H
#define MACVENTURE_FOURTONES_H

#include "common/array.h"
#include "common/stream.h"

namespace MacVenture {

/** Decode a four-voice waveform program without executing its native code. */
inline bool decodeFourTone(Common::SeekableReadStream &stream, uint32 size, Common::Array<byte> &output) {
	if (size < 256 || size > uint64(stream.size()))
		return false;
	stream.seek(0);
	if (stream.readUint32BE() != 0x0c400000)
		return false;
	const uint16 entry = stream.readUint16BE();
	uint32 wavePosition = 0x5e;
	uint32 notesPosition = 0x82;
	uint32 ratesPosition = 0x86;
	uint32 waitPosition = 0xd0;
	bool longWait = false;
	if (entry == 0x671c) {
		wavePosition = 0x70;
		notesPosition = 0xaa;
		ratesPosition = 0xae;
		waitPosition = 0xf8;
	} else if (entry == 0x6700 && stream.readUint16BE() == 0x000e) {
		wavePosition = 0x90;
		notesPosition = 0xb4;
		ratesPosition = 0xb8;
		waitPosition = 0x10a;
		longWait = true;
	} else if (entry != 0x670c) {
		return false;
	}
	auto relativeAddress = [&stream, size](uint32 position, uint16 opcode) -> int32 {
		stream.seek(position);
		if (stream.readUint16BE() != opcode)
			return -1;
		const int32 target = int32(position + 2) + stream.readSint16BE();
		return target >= 0 && uint32(target) < size ? target : -1;
	};
	const int32 notes = relativeAddress(notesPosition, 0x41fa);
	const int32 rates = relativeAddress(ratesPosition, 0x45fa);
	if (rates < 0 || notes <= rates || ((notes - rates) & 3))
		return false;
	const uint32 rateCount = (notes - rates) / 4;
	if (rateCount > 256)
		return false;
	uint32 rateTable[256];
	stream.seek(rates);
	for (uint i = 0; i < rateCount; ++i)
		rateTable[i] = stream.readUint32BE();
	byte waveforms[4][256];
	uint32 noteLimit = size;
	for (uint voice = 0; voice < 4; ++voice) {
		const int32 wave = relativeAddress(wavePosition + voice * 8, 0x41fa);
		if (wave < 0 || uint32(wave) > size - 256)
			return false;
		noteLimit = MIN<uint32>(noteLimit, wave);
		stream.seek(wave);
		if (stream.read(waveforms[voice], 256) != 256)
			return false;
	}
	stream.seek(waitPosition);
	if (stream.readUint16BE() != (longWait ? 0x207c : 0x307c))
		return false;
	const uint32 ticks = longWait ? stream.readUint32BE() : stream.readUint16BE();
	if (!ticks || ticks > 3600 || uint32(notes) >= noteLimit)
		return false;
	const uint32 samplesPerChord = uint32(ticks) * 370;
	const uint32 maxSamples = 16 * 1024 * 1024;
	uint32 phases[4] = {0, 0, 0, 0};
	Common::Array<byte> decoded;
	stream.seek(notes);
	while (uint64(stream.pos()) < noteLimit) {
		const byte first = stream.readByte();
		if (first == 0xff) {
			output.swap(decoded);
			return true;
		}
		if (uint64(stream.pos()) + 3 > noteLimit || samplesPerChord > maxSamples - decoded.size())
			return false;
		byte keys[4] = {first, stream.readByte(), stream.readByte(), stream.readByte()};
		for (uint voice = 0; voice < 4; ++voice) {
			if (keys[voice] >= rateCount)
				return false;
		}
		for (uint32 sample = 0; sample < samplesPerChord; ++sample) {
			int sum = 0;
			for (uint voice = 0; voice < 4; ++voice) {
				phases[voice] += rateTable[keys[voice]];
				sum += int(waveforms[voice][(phases[voice] >> 16) & 0xff]) - 128;
			}
			decoded.push_back(byte(sum / 4 + 128));
		}
	}
	return false;
}

} // End of namespace MacVenture

#endif
