/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_CONSOLE_DOCUMENT_H
#define MACVENTURE_CONSOLE_DOCUMENT_H

#include "common/algorithm.h"
#include "common/array.h"
#include "common/ustr.h"

namespace MacVenture {

struct ConsoleTrim {
	uint32 characters = 0;
	uint32 rows = 0;
};

/** Plan a prefix removal without deleting the first visible line.
 * Line starts and the result use Unicode character indices, never UTF-8 bytes.
 * Malformed layout or a missing paragraph boundary preserves the result.
 */
inline bool planConsoleTrim(const Common::U32String &text, uint32 incomingCharacters,
							const Common::Array<uint32> &lineStarts, uint32 firstVisibleRow, ConsoleTrim &result) {
	if (lineStarts.empty() || lineStarts[0] != 0)
		return false;
	for (uint i = 0; i < lineStarts.size(); ++i) {
		if (lineStarts[i] > text.size() || (i && lineStarts[i] < lineStarts[i - 1]))
			return false;
	}

	uint32 candidate = 0;
	while (candidate < text.size() && uint64(text.size()) + incomingCharacters - candidate > 1024) {
		uint32 end = candidate;
		while (end < text.size() && text[end] != '\r' && text[end] != '\n')
			++end;
		if (end == text.size())
			return false;
		candidate = end + 1;
	}

	ConsoleTrim planned;
	if (candidate) {
		uint32 row = MIN<uint32>(firstVisibleRow, lineStarts.size() - 1);
		while (row && lineStarts[row] > candidate)
			--row;
		if (row && lineStarts[row]) {
			planned.characters = lineStarts[row];
			planned.rows = row;
		}
	}
	result = planned;
	return true;
}

/** Append a console return unless two returns already end the document. */
inline bool appendConsoleReturn(Common::U32String &text) {
	if (text.size() < 2)
		return false;
	const uint32 last = text.size() - 1;
	const bool endsReturn = text[last] == '\r' || text[last] == '\n';
	const bool previousReturn = text[last - 1] == '\r' || text[last - 1] == '\n';
	if (endsReturn && previousReturn)
		return false;
	text += '\n';
	return true;
}

} // namespace MacVenture

#endif
