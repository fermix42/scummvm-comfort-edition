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

#ifndef MACVENTURE_WORDOPS_H
#define MACVENTURE_WORDOPS_H

#include "common/scummsys.h"
#include "common/rect.h"
#include "common/str.h"
#include "common/ustr.h"

namespace MacVenture {

/** Return the low destination word of an unsigned long/word division.
 * The caller must reject a zero divisor. On quotient overflow, DIVU leaves
 * the destination unchanged, so its original low word remains observable.
 */
inline uint16 wordQuotient(uint32 dividend, uint16 divisor) {
	assert(divisor);
	const uint32 quotient = dividend / divisor;
	return uint16(quotient > 0xFFFF ? dividend : quotient);
}

/** Convert a stack word index through a signed sixteen-bit byte offset. */
inline int16 stackWordIndex(uint16 index) {
	const int32 wordOffset = index & 0x7FFF;
	return int16(wordOffset >= 0x4000 ? wordOffset - 0x8000 : wordOffset);
}

inline uint16 scaleRandomWord(uint16 maximum, uint16 sample) {
	return uint16((uint32(maximum) * sample) >> 16);
}

inline uint16 scaleSignedRandomWord(uint16 maximum, int16 sample) {
	const uint32 magnitude = sample < 0 ? uint32(-int32(sample)) : uint32(sample);
	return uint16((uint32(maximum) * magnitude) >> 15);
}

inline uint16 fibonacciWord(uint16 count) {
	uint16 previous = 0;
	uint16 current = 1;
	while (count--) {
		const uint16 next = uint16(previous + current);
		previous = current;
		current = next;
	}
	return previous;
}

/** Fold the uppercase letters represented by the Macintosh Roman encoding. */
inline uint32 foldRomanCharacter(uint32 character) {
	if ((character >= 'A' && character <= 'Z') ||
		(character >= 0xC0 && character <= 0xD6) ||
		(character >= 0xD8 && character <= 0xDE))
		return character + 0x20;
	if (character == 0x152)
		return 0x153;
	if (character == 0x178)
		return 0xFF;
	return character;
}

/** Compare Roman text without case, retaining diacritic distinctions. */
inline bool equalRomanText(const Common::String &left, const Common::String &right) {
	const Common::U32String decodedLeft(left, Common::kMacRoman);
	const Common::U32String decodedRight(right, Common::kMacRoman);
	if (decodedLeft.size() != decodedRight.size())
		return false;
	for (uint i = 0; i < decodedLeft.size(); ++i) {
		if (foldRomanCharacter(decodedLeft[i]) != foldRomanCharacter(decodedRight[i]))
			return false;
	}
	return true;
}

/** Search already case-folded strings using the VM's byte boundaries. */
inline bool containsWord(const Common::String &text, const Common::String &word) {
	uint32 start = 0;
	while (start <= text.size()) {
		const uint32 position = word.empty() ? start : text.find(word, start);
		if (position == Common::String::npos)
			return false;
		const uint32 end = position + word.size();
		if ((position == 0 || byte(text[position - 1]) <= 0x40) &&
			(end == text.size() || byte(text[end]) <= 0x40))
			return true;
		start = position + 1;
	}
	return false;
}

/** Test the destination bounds without narrowing a translated coordinate. */
inline bool translatedRectIntersects(const Common::Rect &object, Common::Point delta, const Common::Rect &viewport) {
	if (object.isEmpty() || viewport.isEmpty())
		return false;
	const int32 left = int32(object.left) + delta.x;
	const int32 top = int32(object.top) + delta.y;
	const int32 right = int32(object.right) + delta.x;
	const int32 bottom = int32(object.bottom) + delta.y;
	return left < viewport.right && right > viewport.left &&
		   top < viewport.bottom && bottom > viewport.top;
}

inline uint16 intersectionPercent(const Common::Rect &object, const Common::Rect &other) {
	if (object.isEmpty() || !object.intersects(other))
		return 0;
	const Common::Rect intersection = object.findIntersectingRect(other);
	const uint32 area = uint32(object.width()) * object.height();
	const uint32 overlap = uint32(intersection.width()) * intersection.height();
	return uint16(overlap * 100 / area);
}

} // End of namespace MacVenture

#endif
