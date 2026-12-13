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

#ifndef MACVENTURE_SAVEFORMAT_H
#define MACVENTURE_SAVEFORMAT_H

#include "common/array.h"
#include "common/rect.h"
#include "common/str.h"
#include "common/stream.h"

namespace MacVenture {

enum { kSavedAmigaConsoleHistorySize = 2000 };

struct SavedWindowState {
	uint16 reference = 0;
	uint16 object = 0;
	Common::Rect bounds;
	Common::Point scroll;
	bool visible = false;
};

/** Optional CE snapshot tail; the legacy world prefix remains unchanged. */
struct SaveExtras {
	bool present = false;
	uint16 platform = 0; // 0: existing Macintosh saves, 1: Amiga
	uint32 randomSeed = 0;
	uint16 randomKind = 0; // 0: legacy Common::RandomSource, 1: Macintosh words, 2: Amiga
	uint16 font = 0;
	uint16 fontSize = 12;
	uint16 activeReference = 0;
	uint16 activeObject = 0;
	uint32 consoleScroll = 0;
	bool amigaConsoleStatePresent = false;     // Optional version 4 Amiga view state.
	uint32 amigaConsoleCharacter = 0xffffffff; // Sentinel retains the paginated row view.
	uint16 amigaConsolePot = 0;
	uint16 amigaConsoleBody = 65535;
	bool amigaConsoleHistoryPresent = false; // Optional version 5 encoded history.
	Common::Array<byte> amigaConsoleHistory;
	uint16 amigaConsoleReader = 0, amigaConsoleWriter = 0;
	bool amigaConsoleWrapped = false, amigaConsoleActive = false;
	Common::Array<SavedWindowState> windows;
	Common::String input;
};

inline bool validSaveExtras(const SaveExtras &state) {
	if (state.amigaConsoleHistoryPresent &&
		(!state.amigaConsoleStatePresent || state.platform != 1 || state.amigaConsoleHistory.size() != kSavedAmigaConsoleHistorySize ||
		 state.amigaConsoleReader >= kSavedAmigaConsoleHistorySize || state.amigaConsoleWriter >= kSavedAmigaConsoleHistorySize ||
		 (!state.amigaConsoleWrapped && state.amigaConsoleReader > state.amigaConsoleWriter)))
		return false;
	if (state.amigaConsoleStatePresent && (!state.platform ||
										   (state.amigaConsoleCharacter != 0xffffffff && state.amigaConsoleCharacter > 1024 * 1024)))
		return false;
	if (state.platform > 1 || state.randomKind > 2 || (state.randomKind == 2 && state.platform != 1) || (state.randomKind == 1 && state.randomSeed >= 0x7fffffff))
		return false;
	if (state.windows.size() > 256 || state.input.size() > 1024 * 1024 ||
		state.fontSize < (state.platform ? 8 : 9) || state.fontSize > 32 || state.consoleScroll > 0x7FFFFFFF)
		return false;
	uint32 area = 0;
	for (uint i = 0; i < state.windows.size(); ++i) {
		const SavedWindowState &window = state.windows[i];
		if (!window.reference || window.reference > 0x85 || window.bounds.width() < 16 ||
			window.bounds.height() < 16 || window.bounds.width() > 4096 || window.bounds.height() > 4096)
			return false;
		if (state.platform && (window.reference > 0x84 || window.bounds.left < 0 || window.bounds.top < 0 ||
							   window.bounds.right > 320 || window.bounds.bottom > 200))
			return false;
		if (state.platform) {
			int minWidth = 32;
			if (window.reference < 0x80 || window.reference == 0x83)
				minWidth = 30;
			else if (window.reference == 0x80)
				minWidth = 120;
			const int minHeight = window.reference == 0x80 ? 38 : 24;
			if (window.bounds.width() < minWidth || window.bounds.height() < minHeight)
				return false;
		}
		area += uint32(window.bounds.width()) * window.bounds.height();
		if (area > 16 * 1024 * 1024)
			return false;
		for (uint j = 0; j < i; ++j) {
			if (state.windows[j].reference == window.reference ||
				(window.reference < 0x80 && state.windows[j].reference < 0x80 && state.windows[j].object == window.object))
				return false;
		}
	}
	if (state.platform) {
		bool staticWindows[5] = {};
		for (const auto &window : state.windows) {
			if (window.reference >= 0x80 && window.reference <= 0x84)
				staticWindows[window.reference - 0x80] = true;
		}
		for (bool present : staticWindows) {
			if (!present)
				return false;
		}
	}
	if (state.activeReference) {
		bool found = false;
		for (const auto &window : state.windows)
			found |= window.reference == state.activeReference && window.object == state.activeObject;
		if (!found)
			return false;
	}
	return true;
}

/** Read and validate before publishing any live game or interface state. */
inline bool readSaveExtras(Common::SeekableReadStream &stream, SaveExtras &state) {
	const int64 start = stream.pos();
	const int64 remaining = stream.size() - start;
	state = SaveExtras();
	if (remaining < 0)
		return false;
	if (remaining < 4) {
		const byte magic[] = {'M', 'V', 'C', 'E'};
		bool partialMagic = remaining != 0;
		for (int64 i = 0; i < remaining; ++i)
			partialMagic &= stream.readByte() == magic[i];
		stream.seek(start);
		return !partialMagic;
	}
	const uint32 first = stream.readUint32BE();
	if (first != MKTAG('M', 'V', 'C', 'E')) {
		stream.seek(start);
		return true;
	}
	if (remaining < 14 || stream.readUint32BE() != MKTAG('S', 'A', 'V', 'E'))
		return false;
	const uint16 version = stream.readUint16BE();
	if (version != 1 && version != 2 && version != 3 && version != 4 && version != 5)
		return false;
	const uint32 fixedLength = version == 1 ? 22 : version == 2 ? 24
											   : version == 3   ? 26
											   : version == 4   ? 34
																: 2040;
	const uint32 length = stream.readUint32BE();
	if (length < fixedLength || length > 2 * 1024 * 1024 || int64(length) > stream.size() - stream.pos())
		return false;
	SaveExtras candidate;
	candidate.present = true;
	candidate.randomSeed = stream.readUint32BE();
	if (version >= 2)
		candidate.randomKind = stream.readUint16BE();
	if (version >= 3)
		candidate.platform = stream.readUint16BE();
	candidate.font = stream.readUint16BE();
	candidate.fontSize = stream.readUint16BE();
	candidate.activeReference = stream.readUint16BE();
	candidate.activeObject = stream.readUint16BE();
	candidate.consoleScroll = stream.readUint32BE();
	if (version >= 4) {
		candidate.amigaConsoleStatePresent = true;
		candidate.amigaConsoleCharacter = stream.readUint32BE();
		candidate.amigaConsolePot = stream.readUint16BE();
		candidate.amigaConsoleBody = stream.readUint16BE();
	}
	if (version >= 5) {
		candidate.amigaConsoleHistoryPresent = true;
		candidate.amigaConsoleReader = stream.readUint16BE();
		candidate.amigaConsoleWriter = stream.readUint16BE();
		const uint16 flags = stream.readUint16BE();
		if (flags & ~3U)
			return false;
		candidate.amigaConsoleWrapped = (flags & 1) != 0;
		candidate.amigaConsoleActive = (flags & 2) != 0;
		for (uint i = 0; i < kSavedAmigaConsoleHistorySize; ++i)
			candidate.amigaConsoleHistory.push_back(stream.readByte());
	}
	const uint16 count = stream.readUint16BE();
	const uint32 inputLength = stream.readUint32BE();
	if (count > 256 || inputLength > 1024 * 1024 || fixedLength + uint64(count) * 18 + inputLength != length)
		return false;
	for (uint i = 0; i < count; ++i) {
		SavedWindowState window;
		window.reference = stream.readUint16BE();
		window.object = stream.readUint16BE();
		window.bounds.left = stream.readSint16BE();
		window.bounds.top = stream.readSint16BE();
		window.bounds.right = stream.readSint16BE();
		window.bounds.bottom = stream.readSint16BE();
		window.scroll.x = stream.readSint16BE();
		window.scroll.y = stream.readSint16BE();
		const uint16 visible = stream.readUint16BE();
		if (visible > 1)
			return false;
		window.visible = visible != 0;
		candidate.windows.push_back(window);
	}
	for (uint32 i = 0; i < inputLength; ++i)
		candidate.input += char(stream.readByte());
	if (stream.err() || !validSaveExtras(candidate))
		return false;
	state = candidate;
	return true;
}

inline bool writeSaveExtras(Common::WriteStream &stream, const SaveExtras &state) {
	if (!validSaveExtras(state))
		return false;
	stream.writeUint32BE(MKTAG('M', 'V', 'C', 'E'));
	stream.writeUint32BE(MKTAG('S', 'A', 'V', 'E'));
	const bool macRandom = state.randomKind == 1;
	stream.writeUint16BE(state.amigaConsoleHistoryPresent ? 5 : state.amigaConsoleStatePresent ? 4
															: state.platform                   ? 3
															: macRandom                        ? 2
																							   : 1);
	stream.writeUint32BE((state.amigaConsoleHistoryPresent ? 2040 : state.amigaConsoleStatePresent ? 34
																: state.platform                   ? 26
																: macRandom                        ? 24
																								   : 22) +
						 state.windows.size() * 18 + state.input.size());
	stream.writeUint32BE(state.randomSeed);
	if (macRandom || state.platform)
		stream.writeUint16BE(state.randomKind);
	if (state.platform)
		stream.writeUint16BE(state.platform);
	stream.writeUint16BE(state.font);
	stream.writeUint16BE(state.fontSize);
	stream.writeUint16BE(state.activeReference);
	stream.writeUint16BE(state.activeObject);
	stream.writeUint32BE(state.consoleScroll);
	if (state.amigaConsoleStatePresent) {
		stream.writeUint32BE(state.amigaConsoleCharacter);
		stream.writeUint16BE(state.amigaConsolePot);
		stream.writeUint16BE(state.amigaConsoleBody);
	}
	if (state.amigaConsoleHistoryPresent) {
		stream.writeUint16BE(state.amigaConsoleReader);
		stream.writeUint16BE(state.amigaConsoleWriter);
		stream.writeUint16BE((state.amigaConsoleWrapped ? 1 : 0) | (state.amigaConsoleActive ? 2 : 0));
		for (byte value : state.amigaConsoleHistory)
			stream.writeByte(value);
	}
	stream.writeUint16BE(state.windows.size());
	stream.writeUint32BE(state.input.size());
	for (const auto &window : state.windows) {
		stream.writeUint16BE(window.reference);
		stream.writeUint16BE(window.object);
		stream.writeSint16BE(window.bounds.left);
		stream.writeSint16BE(window.bounds.top);
		stream.writeSint16BE(window.bounds.right);
		stream.writeSint16BE(window.bounds.bottom);
		stream.writeSint16BE(window.scroll.x);
		stream.writeSint16BE(window.scroll.y);
		stream.writeUint16BE(window.visible ? 1 : 0);
	}
	stream.write(state.input.c_str(), state.input.size());
	return !stream.err();
}

} // End of namespace MacVenture

#endif
