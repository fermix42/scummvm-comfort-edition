// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_TEXT_H
#define MACVENTURE_AMIGA_TEXT_H

#include "common/str.h"
#include "common/ustr.h"

namespace MacVenture {

/** Engine text is UTF-8; Amiga comparison services operate on Latin-1 bytes. */
inline Common::String amigaComparisonBytes(const Common::String &text, bool compact = false) {
	const Common::String bytes = Common::U32String(text, Common::kUtf8).encode(Common::kLatin1);
	Common::String result;
	for (byte value : bytes) {
		if (!value)
			break;
		if (value >= 'a' && value <= 'z')
			value -= 'a' - 'A';
		// The older substring service retains only positive signed bytes > space.
		if (!compact || (value > 0x20 && value < 0x80))
			result += char(value);
	}
	return result;
}

inline bool compareAmigaText(const Common::String &left, const Common::String &right,
							 bool substring, bool compactHaystack = false) {
	const Common::String haystack = amigaComparisonBytes(left, compactHaystack);
	const Common::String needle = amigaComparisonBytes(right);
	if (haystack.empty() || needle.empty())
		return false;
	return substring ? haystack.contains(needle) : haystack == needle;
}
} // namespace MacVenture
#endif
