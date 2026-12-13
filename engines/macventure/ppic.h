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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef MACVENTURE_PPIC_H
#define MACVENTURE_PPIC_H

#include "common/array.h"
#include "common/bitstream.h"

namespace MacVenture {

/** Apply the forward in-place row predictor within the owned bitmap buffer. */
inline void applyPPICVerticalPredictor(Common::Array<byte> &data, uint rowBytes, uint height, uint lag, bool amiga) {
	if (height <= lag)
		return;
	const uint64 offset = uint64(rowBytes) * lag;
	uint64 count = uint64(rowBytes) * (height - lag);
	if (amiga)
		count &= 0xffff;
	if (offset > data.size())
		return;
	count = MIN<uint64>(count, data.size() - offset);
	for (uint32 i = 0; i < count; ++i)
		data[uint32(offset) + i] ^= data[i];
}

struct PPICHuff {
	uint16 masks[17];
	uint16 lens[17];
	uint8 symbols[17];
};

/** Stateful nibble/repeat decoder for bounded PPIC resource streams. */
class PPICHuffmanDecoder {
public:
	PPICHuffmanDecoder() { reset(); }
	void reset() {
		_repeat = _last = 0;
		_failed = false;
	}
	bool failed() const { return _failed; }

	byte read(const PPICHuff &table, Common::BitStream8MSB &stream) {
		if (_failed)
			return 0;
		if (_repeat) {
			--_repeat;
			return rotateLast();
		}
		if (stream.pos() >= stream.size())
			return fail();
		const uint32 remaining = stream.size() - stream.pos();
		const uint lookahead = MIN<uint32>(16, remaining);
		const uint16 prefix = uint16(stream.peekBits(lookahead) << (16 - lookahead));
		uint index = 0;
		while (index < 16 && table.masks[index + 1] <= prefix)
			++index;
		if (!table.lens[index] || table.lens[index] > remaining)
			return fail();
		stream.skip(table.lens[index]);
		const byte value = table.symbols[index];
		if (value != 0xFF) {
			if (value > 15)
				return fail();
			_last = uint16((_last << 8) | value);
			return value;
		}
		if (stream.size() - stream.pos() < 4)
			return fail();
		if (!stream.getBit()) {
			_last &= 0xFF;
			_last |= _last << 8;
		}
		uint16 count = stream.getBits<3>();
		if (count < 3) {
			if (stream.size() - stream.pos() < 4)
				return fail();
			count = uint16((count << 4) | stream.getBits<4>());
			if (count < 8) {
				if (stream.size() - stream.pos() < 8)
					return fail();
				count = uint16((count << 8) | stream.getBits<8>());
			}
		}
		if (count < 2)
			return fail();
		_repeat = count - 2;
		return rotateLast();
	}

private:
	byte rotateLast() {
		_last = uint16((_last << 8) | (_last >> 8));
		return byte(_last);
	}
	byte fail() {
		_failed = true;
		return 0;
	}
	uint16 _repeat, _last;
	bool _failed;
};

} // End of namespace MacVenture

#endif
