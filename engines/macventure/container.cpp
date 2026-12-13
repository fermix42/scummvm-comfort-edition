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

/*
 * Based on
 * WebVenture (c) 2010, Sean Kasun
 * https://github.com/mrkite/webventure, http://seancode.com/webventure/
 *
 * Used with explicit permission from the author
 */

#include "macventure/container.h"

#include "common/macresman.h"
#include "common/memstream.h"

namespace MacVenture {

// Length codes need look-ahead, not four more bytes of actual input. The last
// code can end in a partial word. A short read followed by seek(-4) would move
// backwards before that word (and readUint32BE leaves unread bytes undefined).
static uint32 peekLengthWord(Common::SeekableReadStream *stream) {
	const int64 position = stream->pos();
	const int64 remaining = stream->size() - position;
	if (remaining <= 0)
		error("CONTAINER: Truncated length table");
	byte bytes[4] = {0, 0, 0, 0};
	const uint32 count = remaining < 4 ? (uint32)remaining : 4;
	if (stream->read(bytes, count) != count || !stream->seek(position, SEEK_SET))
		error("CONTAINER: Unable to read length table");
	return ((uint32)bytes[0] << 24) | ((uint32)bytes[1] << 16) | ((uint32)bytes[2] << 8) | bytes[3];
}

Container::Container(const Common::Path &filename, bool amiga) {
	_amiga = amiga;
	_soundOffsets = false;
	_filename = filename;

	if (!_file.open(_filename)) {
		error("CONTAINER: Could not open %s", _filename.toString().c_str());
	}

	_res = Common::MacResManager::openFileOrDataFork(_filename);
	if (!_res || _res->size() < 4 || _res->size() > 0x7fffffff)
		error("CONTAINER: Invalid data fork");
	_header = _res->readUint32BE();
	_simplified = false;

	for (uint i = 0; i < 16; ++i) {
		_huff.push_back(0);
	}

	for (uint i = 0; i < 16; ++i) {
		_lens.push_back(0);
	}

	if (_amiga && filename.baseName().hasPrefix("sounds.")) {
		const uint32 table = _header & 0x7fffffff;
		if (!(_header & 0x80000000) || table < 4 || uint64(table) + 2 > uint64(_res->size()))
			error("CONTAINER: Invalid Amiga sound index");
		_res->seek(table);
		_numObjs = _res->readUint16BE();
		if (!_numObjs || uint64(table) + 2 + uint64(_numObjs) * 4 != uint64(_res->size()))
			error("CONTAINER: Truncated Amiga sound index");
		for (uint i = 0; i < _numObjs; ++i) {
			const uint32 offset = _res->readUint32BE();
			if (offset < 4 || offset > table || (i && offset < _offsets.back()))
				error("CONTAINER: Invalid Amiga sound extent");
			_offsets.push_back(offset);
		}
		_offsets.push_back(table);
		_soundOffsets = true;
		return;
	}
	if (!(_header & 0x80000000)) {
		// Is simplified container
		_simplified = true;
		const uint32 dataLen = uint32(_res->size()) - sizeof(_header);
		_lenObjs = _header;
		if (!_lenObjs || (!_amiga && dataLen % _lenObjs))
			error("CONTAINER: Invalid fixed item size");
		_numObjs = _amiga ? uint16(uint32(_res->size()) / _lenObjs) : dataLen / _lenObjs;
	} else {
		_header &= 0x7fffffff;
		if (_header < 4 || uint64(_header) + 0x30 > uint64(_res->size()))
			error("CONTAINER: Invalid table offset");
		_res->seek(_header, SEEK_SET);
		_numObjs = _res->readUint16BE();

		for (uint i = 0; i < 15; ++i) {
			_huff[i] = _res->readUint16BE();
			if (i && _huff[i] < _huff[i - 1])
				error("CONTAINER: Unsorted length codes");
		}

		for (uint i = 0; i < 16; ++i) {
			_lens[i] = _res->readByte();
		}

		// Read groups
		uint numGroups = _numObjs / 64;
		if ((_numObjs % 64) > 0) {
			numGroups++;
		}
		if (uint64(_header) + 0x30 + numGroups * 6 > uint64(_res->size()))
			error("CONTAINER: Truncated group table");

		for (uint i = 0; i < numGroups; ++i) {
			ItemGroup group = {};

			// Place myself in the correct position to read group
			_res->seek(_header + (i * 6) + 0x30, SEEK_SET);
			byte b1, b2, b3;
			b1 = _res->readByte();
			b2 = _res->readByte();
			b3 = _res->readByte();
			group.bitOffset = (b1 << 16) + (b2 << 8) + (b3 << 0);

			b1 = _res->readByte();
			b2 = _res->readByte();
			b3 = _res->readByte();
			group.offset = (b1 << 16) + (b2 << 8) + (b3 << 0);
			if (uint64(_header) * 8 + group.bitOffset >= uint64(_res->size()) * 8)
				error("CONTAINER: Invalid length offset");
			uint64 dataEnd = uint64(group.offset) + sizeof(_header);

			// Place the bit reader in the correct position
			// group.bitOffset indicates the offset from the start of the subHeader
			_res->seek(_header + (group.bitOffset >> 3), SEEK_SET);
			uint32 bits = group.bitOffset & 7;

			for (uint j = 0; j < 64 && i * 64 + j < _numObjs; ++j) {
				uint32 length = 0;
				uint32 mask = 0;
				mask = peekLengthWord(_res);
				mask >>= (16 - bits);
				mask &= 0xFFFF;
				debugC(4, kMVDebugContainer, "Load mask of object &%d:%d is %x", i, j, mask);
				// Look in the Huffman table
				int x = 0;
				for (x = 0; x < 15; x++) {
					if (_huff[x] > mask) {
						break;
					}
				}

				// I will opt to copy the code from webventure,
				// But according to the docs, this call should suffice:
				// length = bitStream.getBits(_lens[x]);
				// The problem is that _lens[] usually contains values larger
				// Than 32, so we have to read them with the method below

				//This code below, taken from the implementation, seems to give the same results.

				uint32 bitSize = _lens[x];
				const uint32 codeBits = (bitSize & 0xF) + ((bitSize >> 4) ? (bitSize >> 4) - 1 : 0);
				const int64 codeEnd = _res->pos() * 8 + bits + codeBits;
				const bool shortFinalCode = codeEnd > _res->size() * 8;
				if (shortFinalCode && (!_amiga || i * 64 + j + 1 != _numObjs || codeEnd - _res->size() * 8 > 7))
					error("CONTAINER: Truncated length code");
				bits += bitSize & 0xF;
				if (bits & 0x10) {
					bits &= 0xF;
					_res->seek(2, SEEK_CUR);
				}
				bitSize >>= 4;
				if (bitSize) {
					length = peekLengthWord(_res);
					bitSize--;
					if (bitSize == 0) {
						length = 0;
					} else {
						length >>= (32 - bitSize) - bits;
					}
					length &= (1 << bitSize) - 1;
					length |= 1 << bitSize;
					bits += bitSize;
					if (bits & 0x10) {
						bits &= 0xF;
						_res->seek(2, SEEK_CUR);
					}
				}
				group.lengths[j] = length;
				dataEnd += length;
				if (dataEnd > _header || (shortFinalCode && dataEnd != _header))
					error("CONTAINER: Item exceeds data region");
				debugC(4, kMVDebugContainer, "Load legth of object %d:%d is %d", i, j, length);
			}
			_groups.push_back(group);
		}
	}
}

Container::~Container() {

	if (_file.isOpen())
		_file.close();

	if (_res)
		delete _res;
}

uint32 Container::getItemByteSize(uint32 id) {
	if (id >= _numObjs)
		error("CONTAINER: Invalid item index");
	if (_soundOffsets)
		return _offsets[id + 1] - _offsets[id];
	if (_simplified) {
		const uint64 offset = 4 + uint64(id) * _lenObjs;
		if (offset >= uint64(_res->size()))
			return 0;
		return MIN<uint32>(_lenObjs, uint32(_res->size() - offset));
	} else {
		uint32 groupID = (id >> 6);
		uint32 objectIndex = id & 0x3f; // Index within the group
		return _groups[groupID].lengths[objectIndex];
	}
}

Common::SeekableReadStream *Container::getItem(uint32 id) {
	const uint32 size = getItemByteSize(id);
	if (!size)
		return new Common::MemoryReadStream(nullptr, 0);
	if (_soundOffsets) {
		_res->seek(_offsets[id]);
	} else if (_simplified) {
		_res->seek((id * _lenObjs) + sizeof(_header), SEEK_SET);
	} else {
		uint32 groupID = (id >> 6);
		uint32 objectIndex = id & 0x3f; // Index within the group

		uint32 offset = 0;
		for (uint i = 0; i < objectIndex; i++) {
			offset += _groups[groupID].lengths[i];
		}
		_res->seek(_groups[groupID].offset + offset + sizeof(_header), SEEK_SET);
	}

	return _res->readStream(size);
}


} // End of namespace MacVenture
