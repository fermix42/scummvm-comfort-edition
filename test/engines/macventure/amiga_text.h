// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "engines/macventure/amiga_text.h"

class MacVentureAmigaTextTestSuite : public CxxTest::TestSuite {
public:
	void testEmptyInputsAndSubstringWithoutWordBoundaries() {
		TS_ASSERT(!MacVenture::compareAmigaText("", "", false));
		TS_ASSERT(!MacVenture::compareAmigaText("abc", "", true));
		TS_ASSERT(!MacVenture::compareAmigaText("", "abc", true));
		TS_ASSERT(MacVenture::compareAmigaText("Candle", "AND", true));
		TS_ASSERT(MacVenture::compareAmigaText("ababa", "ABA", true));
		TS_ASSERT(MacVenture::compareAmigaText("a,b.c!", "B.C", true));
		TS_ASSERT(MacVenture::compareAmigaText("aBcd", "AbCD", false));
		TS_ASSERT(!MacVenture::compareAmigaText("abc", "abcd", true));
	}
	void testAsciiFoldingKeepsLatin1BytesAndNullTermination() {
		const char bytes[] = {char(0x80), char(0x8e), char(0xe9), char(0xff)};
		const Common::String text = Common::U32String(bytes, 4, Common::kLatin1).encode(Common::kUtf8);
		TS_ASSERT_EQUALS(MacVenture::amigaComparisonBytes(text), Common::String(bytes, 4));
		TS_ASSERT(!MacVenture::compareAmigaText("\xc3\xa9", "\xc3\x89", false));
		const char embedded[] = {'a', 0, 'b'};
		TS_ASSERT(MacVenture::compareAmigaText(Common::String(embedded, 3), "A", false));
	}
	void testOlderHaystackCompactionUsesSignedBytesOnly() {
		const char bytes[] = {'a', ' ', char(0xe9), '\t', 'b', '.', 'c'};
		const Common::String text = Common::U32String(bytes, 7, Common::kLatin1).encode(Common::kUtf8);
		TS_ASSERT(MacVenture::compareAmigaText(text, "AB.C", true, true));
		TS_ASSERT(!MacVenture::compareAmigaText(text, "AB.C", true, false));
		TS_ASSERT(!MacVenture::compareAmigaText("a b", "a b", true, true));
	}
};
