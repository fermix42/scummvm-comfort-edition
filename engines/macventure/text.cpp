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

#include "macventure/text.h"

#include "common/ustr.h"

namespace MacVenture {
TextAsset::TextAsset(MacVentureEngine *engine, ObjID objid, ObjID source, ObjID target, Container *container, bool isOld, const HuffmanLists *huffman, uint depth) {
	_id = objid;
	_sourceObj = source;
	_targetObj = target;
	_container = container;
	_huffman = huffman;
	_isOld = isOld;
	_engine = engine;
	_depth = depth;
	if (_depth >= 32) {
		warning("MacVenture: Text nesting limit reached at asset %u", _id);
		return;
	}

	if (_isOld) {
		decodeOld();
	} else {
		decodeHuffman();
	}
}

void TextAsset::decodeOld() {
	Common::SeekableReadStream *res = _container->getItem(_id);
	if (!res || res->size() < 2) {
		delete res;
		warning("MacVenture: Missing old text asset %u", _id);
		return;
	}
	Common::BitStream8MSB stream(res, DisposeAfterUse::YES);
	const uint16 tokenCount = stream.getBits<16>();
	bool lowercase = false;
	_decoded.clear();
	for (uint16 i = 0; i < tokenCount; ++i) {
		if (stream.size() - stream.pos() < 5) {
			warning("MacVenture: Truncated old text asset %u", _id);
			return;
		}
		const byte val = stream.getBits<5>();
		if (val == 0) {
			_decoded += ' ';
		} else if (val <= 0x1A) {
			_decoded += char(val + (lowercase ? 0x60 : 0x40));
			lowercase = true;
		} else if (val == 0x1B) {
			_decoded += lowercase ? '.' : ',';
			lowercase = true;
		} else if (val == 0x1C) {
			_decoded += lowercase ? '\'' : '"';
			lowercase = true;
		} else if (val == 0x1D) {
			if (stream.size() - stream.pos() < 16)
				return;
			ObjID subval = stream.getBits<16>();
			if (subval & 0x8000) {
				_decoded += getNoun(subval ^ 0xFFFF);
			} else {
				TextAsset child(_engine, subval, _sourceObj, _targetObj, _container, _isOld, _huffman, _depth + 1);
				_decoded += *child.decode();
			}
			lowercase = true;
		} else if (val == 0x1E) {
			if (stream.size() - stream.pos() < 8)
				return;
			const char literal = stream.getBits<8>();
			if (_engine->isAmiga() && !literal)
				_decoded.append(&literal, &literal + 1);
			else
				_decoded += Common::String(Common::U32String(&literal, 1, _engine->isAmiga() ? Common::kLatin1 : Common::kMacRoman));
			lowercase = true;
		} else {
			lowercase = !lowercase;
		}
	}
	debugC(3, kMVDebugText, "Decoded string [%d] (old encoding): %s", _id, _decoded.c_str());
}

void TextAsset::decodeHuffman() {
	_decoded = Common::String("");
	Common::SeekableReadStream *res = _container->getItem(_id);
	if (!res || res->size() == 0) {
		delete res;
		warning("MacVenture: Missing Huffman text asset %u", _id);
		return;
	}
	Common::BitStream8MSB stream(res, DisposeAfterUse::YES);
	uint16 strLen = 0;
	if (stream.getBit()) {
		strLen = stream.getBits<15>();
	} else {
		strLen = stream.getBits<7>();
	}
	uint32 mask = 0;
	uint32 symbol = 0;
	char c;
	for (uint16 i = 0; i < strLen; i++) {
		mask = stream.peekBits<16>();

		uint32 entry;
		// Find the length index
		for (entry = 0; entry < _huffman->getNumEntries(); entry++) {
			if (mask < _huffman->getMask(entry)) {
				break;
			}
		}

		stream.skip(_huffman->getLength(entry));

		symbol = _huffman->getSymbol(entry);

		if (symbol == 1) { // 7-bit ascii
			c = stream.getBits<7>();
			_decoded += c;
		} else if (symbol == 2) { // Composite
			if (stream.getBit()) { // TextID
				ObjID embedId = stream.getBits<15>();

				TextAsset embedded(_engine, embedId, _sourceObj, _targetObj, _container, _isOld, _huffman, _depth + 1);
				_decoded += *embedded.decode();
			} else { //Composite obj string
				ObjID embedId = stream.getBits<8>();
				_decoded += getNoun(embedId);
			}
		} else { // Plain ascii
			c = symbol & 0xFF;
			_decoded += Common::String(c);
		}
	}
	debugC(3, kMVDebugText, "Decoded string [%d] (new encoding): %s", _id, _decoded.c_str());
}
Common::String TextAsset::getNoun(ObjID subval) {
	ObjID obj;
	Common::String name;
	if (subval & 8) {
		obj = _targetObj;
	} else {
		obj = _sourceObj;
	}
	if ((subval & 3) == 1) {
		uint idx = _engine->getPrefixNdx(obj);
		idx = ((idx >> 4) & 3) + 1;
		name = _engine->getNoun(idx);
	} else {
		// HACK, there should be a pool of assets or something like in the GUI
		name = *TextAsset(_engine, obj, _sourceObj, _targetObj, _container, _isOld, _huffman, _depth + 1).decode();
		switch (subval & 3) {
		case 2:
			name = _engine->getPrefixString(0, obj) + name;
			break;
		case 3:
			name = _engine->getPrefixString(2, obj) + name;
			break;
		default:
			break;
		}
	}
	if (_engine->isAmiga()) {
		if (!name.empty() && (subval & 4) && name[0] >= 'a' && name[0] <= 'z')
			name.setChar(name[0] - ('a' - 'A'), 0);
		return name;
	}
	if (name.size() && (subval & 4)) {
		Common::U32String characters(name);
		uint32 first = characters[0];
		// Macintosh noun casing uses a limited repertoire, not Unicode folding.
		if (first >= 'a' && first <= 'z') {
			first -= 'a' - 'A';
		} else {
			switch (first) {
			case 0x00e0:
				first = 0x00c0;
				break;
			case 0x00e4:
				first = 0x00c4;
				break;
			case 0x00e3:
				first = 0x00c3;
				break;
			case 0x00e5:
				first = 0x00c5;
				break;
			case 0x00e7:
				first = 0x00c7;
				break;
			case 0x00e9:
				first = 0x00c9;
				break;
			case 0x00f1:
				first = 0x00d1;
				break;
			case 0x00f6:
				first = 0x00d6;
				break;
			case 0x00f5:
				first = 0x00d5;
				break;
			case 0x00fc:
				first = 0x00dc;
				break;
			case 0x00e6:
				first = 0x00c6;
				break;
			case 0x00f8:
				first = 0x00d8;
				break;
			case 0x0153:
				first = 0x0152;
				break;
			default:
				break;
			}
		}
		characters[0] = first;
		name = Common::String(characters);
	}

	return name;
}

} // End of namespace MacVenture
