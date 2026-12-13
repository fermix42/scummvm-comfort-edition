// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_CONSOLE_H
#define MACVENTURE_AMIGA_CONSOLE_H

#include "common/algorithm.h"
#include "common/array.h"
#include "common/str.h"

namespace MacVenture {

/** Proportional controls count paragraph separators separately from glyphs. */
inline uint32 amigaConsoleScrollLength(const Common::String &document, bool omitInitialReturn = false) {
	uint32 length = document.size() - (omitInitialReturn && !document.empty() && document[0] == '\n' ? 1 : 0);
	for (uint i = 0; i + 1 < document.size(); ++i) {
		if (document[i] == '\n' && document[i + 1] == '\n') {
			length += 3;
			++i;
		}
	}
	return length;
}

enum AmigaConsoleScrollMode {
	kAmigaConsoleScrollBackward,
	kAmigaConsoleScrollForward,
	kAmigaConsoleReflow
};

/** Resolve a proportional character offset without starting inside a word. */
inline uint32 amigaConsoleScrollCharacter(const Common::String &document, uint32 page, uint16 pot,
										  AmigaConsoleScrollMode mode = kAmigaConsoleScrollBackward) {
	if (pot < 3000)
		pot = 0;
	const uint32 maximum = document.size() > page ? document.size() - page : 0;
	const bool roundForward = mode != kAmigaConsoleScrollBackward;
	const uint32 bias = mode == kAmigaConsoleReflow ? 32767 : 65534;
	uint32 offset = uint32((uint64(pot) * maximum + bias) / 65535);
	if (pot && roundForward && offset && offset < document.size() &&
		document[offset - 1] != ' ' && document[offset - 1] != '\n') {
		while (offset < document.size() && document[offset] != ' ' && document[offset] != '\n')
			++offset;
	}
	while (offset < document.size() && document[offset] == ' ')
		++offset;
	if (!roundForward && offset < document.size() && document[offset] != '\n') {
		while (offset && document[offset - 1] != ' ' && document[offset - 1] != '\n')
			--offset;
	}
	return offset;
}

/** The old Amiga history uses word-run units, independently of its knob body. */
inline uint32 amigaLegacyConsoleUnit(const Common::String &document, uint32 position) {
	if (document[position] == '\n')
		return position ? 4 : 0;
	if (document[position] == ' ')
		return position && document[position - 1] == ' ' ? 0 : 3;
	return 1;
}

inline uint32 amigaLegacyConsoleScrollCharacter(const Common::String &document, uint32 page, uint16 pot, bool backward) {
	if (pot < 3000)
		pot = 0;
	if (document.empty() || !pot || document.size() <= page)
		return 0;
	const uint32 last = MIN<uint32>(document.size() - 1, document.size() - page);
	uint32 extent = 0;
	for (uint32 i = 0; i <= last; ++i)
		extent += amigaLegacyConsoleUnit(document, i);
	const uint32 target = uint32(uint64(pot) * extent / 65535);
	uint32 position = 0, units = 0;
	while (position < document.size() && units < target) {
		units += amigaLegacyConsoleUnit(document, position);
		++position;
	}
	if (backward) {
		while (position && position < document.size() && (document[position] == ' ' || document[position] == '\n'))
			--position;
	} else {
		while (position < document.size() && document[position] == ' ')
			++position;
	}
	if (position < document.size() && document[position] != '\n') {
		while (position && document[position - 1] != ' ' && document[position - 1] != '\n')
			--position;
	}
	return position;
}

/** Lay out Latin-1 console text and retain document offsets for pagination. */
inline void layoutAmigaConsole(const Common::String &document, uint columns,
							   Common::Array<Common::String> &lines, Common::Array<uint32> &starts, bool includeParagraphReturn = false, bool collapseFirstWordSpace = false) {
	Common::String legacyText;
	if (collapseFirstWordSpace)
		legacyText = document;
	const Common::String &text = collapseFirstWordSpace ? legacyText : document;
	lines.clear();
	starts.clear();
	columns = MAX<uint>(1, columns);
	uint start = 0;
	while (start < text.size()) {
		if (collapseFirstWordSpace) {
			uint wordEnd = start;
			while (wordEnd < text.size() && text[wordEnd] != ' ' && text[wordEnd] != '\n')
				++wordEnd;
			uint gapEnd = wordEnd;
			while (gapEnd < text.size() && text[gapEnd] == ' ')
				++gapEnd;
			if (start && gapEnd > wordEnd + 1)
				legacyText.erase(wordEnd + 1, gapEnd - wordEnd - 1);
		}
		const bool carriedSpace = collapseFirstWordSpace && start > 1 && text[start - 1] == ' ' && text[start - 2] == ' ';
		const uint width = MAX<uint>(1, columns - (includeParagraphReturn && start && (text[start - 1] == '\n' || carriedSpace) ? 1 : 0));
		uint end = start;
		uint space = start;
		while (end < text.size() && text[end] != '\n' && end - start < width) {
			if (text[end] == ' ')
				space = end;
			++end;
		}
		// A word at the width boundary wraps even at a paragraph/document end.
		if (end - start == width && space > start)
			end = space;
		lines.push_back(text.substr(start, end - start));
		starts.push_back(start);
		start = end + ((end < text.size() && (text[end] == '\n' || text[end] == ' ')) ? 1 : 0);
		if (end < text.size() && text[end] == ' ') {
			while (start < text.size() && text[start] == ' ')
				++start;
		}
	}
}

} // namespace MacVenture

#endif
