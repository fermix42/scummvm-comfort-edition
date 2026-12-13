/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/wordops.h"

class MacVentureWordTestSuite : public CxxTest::TestSuite {
public:
	void test_stack_indices_match_wrapped_byte_addresses() {
		for (uint32 index = 0; index <= 0xFFFF; ++index) {
			const uint32 byteOffset = (index * 2) % 0x10000;
			const int32 signedOffset = byteOffset < 0x8000 ? int32(byteOffset) : int32(byteOffset) - 0x10000;
			TS_ASSERT_EQUALS(MacVenture::stackWordIndex(uint16(index)), signedOffset / 2);
		}
	}

	void test_roman_equality_preserves_diacritics() {
		TS_ASSERT(MacVenture::equalRomanText("Open Door", "OPEN door"));
		TS_ASSERT(MacVenture::equalRomanText("\203", "\216"));
		TS_ASSERT(MacVenture::equalRomanText("\256", "\276"));
		TS_ASSERT(!MacVenture::equalRomanText("e", "\216"));
		TS_ASSERT(!MacVenture::equalRomanText("door", "doors"));
	}

	void test_unsigned_division_and_overflow() {
		TS_ASSERT_EQUALS(MacVenture::wordQuotient(0x8000, 2), 0x4000);
		TS_ASSERT_EQUALS(MacVenture::wordQuotient(0xFFFF, 2), 0x7FFF);
		TS_ASSERT_EQUALS(MacVenture::wordQuotient(0xFFFF, 0x8000), 1);
		TS_ASSERT_EQUALS(MacVenture::wordQuotient(300U * 300, 10), 9000);
		TS_ASSERT_EQUALS(MacVenture::wordQuotient(400U * 200, 4), 20000);
		TS_ASSERT_EQUALS(MacVenture::wordQuotient(200000, 2), 3392);
	}

	void test_random_word_domain() {
		TS_ASSERT_EQUALS(MacVenture::scaleRandomWord(0, 0xFFFF), 0);
		TS_ASSERT_EQUALS(MacVenture::scaleRandomWord(1, 0xFFFF), 0);
		TS_ASSERT_EQUALS(MacVenture::scaleRandomWord(2, 0x8000), 1);
		TS_ASSERT_EQUALS(MacVenture::scaleRandomWord(0x8000, 0xFFFF), 32767);
		TS_ASSERT_EQUALS(MacVenture::scaleRandomWord(0xFFFF, 0xFFFF), 65534);
	}

	void test_signed_random_layout_range() {
		TS_ASSERT_EQUALS(MacVenture::scaleSignedRandomWord(100, 0), 0);
		TS_ASSERT_EQUALS(MacVenture::scaleSignedRandomWord(100, 16384), 50);
		TS_ASSERT_EQUALS(MacVenture::scaleSignedRandomWord(100, -16384), 50);
		TS_ASSERT_EQUALS(MacVenture::scaleSignedRandomWord(100, -32768), 100);
		TS_ASSERT_EQUALS(MacVenture::scaleSignedRandomWord(0xFFFF, -32768), 0xFFFF);
	}

	void test_fibonacci_word_wrap() {
		TS_ASSERT_EQUALS(MacVenture::fibonacciWord(0), 0);
		TS_ASSERT_EQUALS(MacVenture::fibonacciWord(1), 1);
		TS_ASSERT_EQUALS(MacVenture::fibonacciWord(2), 1);
		TS_ASSERT_EQUALS(MacVenture::fibonacciWord(3), 2);
		TS_ASSERT_EQUALS(MacVenture::fibonacciWord(16), 987);
		TS_ASSERT_EQUALS(MacVenture::fibonacciWord(24), 46368);
		TS_ASSERT_EQUALS(MacVenture::fibonacciWord(25), 9489);
	}

	void test_word_boundaries() {
		TS_ASSERT(MacVenture::containsWord("a blue orb.", "orb"));
		TS_ASSERT(MacVenture::containsWord("orb", "orb"));
		TS_ASSERT(!MacVenture::containsWord("orbs", "orb"));
		TS_ASSERT(!MacVenture::containsWord("absorb", "orb"));
		TS_ASSERT(!MacVenture::containsWord("orb[", "orb"));
		TS_ASSERT(MacVenture::containsWord("orb1", "orb"));
		TS_ASSERT(MacVenture::containsWord("orbs orb", "orb"));
		TS_ASSERT(MacVenture::containsWord("", ""));
		TS_ASSERT(!MacVenture::containsWord("orb", ""));
	}

	void test_overlap_uses_intersection_area() {
		const Common::Rect object(0, 0, 10, 10);
		TS_ASSERT_EQUALS(MacVenture::intersectionPercent(object, object), 100);
		TS_ASSERT_EQUALS(MacVenture::intersectionPercent(object, Common::Rect(9, 0, 19, 10)), 10);
		TS_ASSERT_EQUALS(MacVenture::intersectionPercent(object, Common::Rect(10, 0, 20, 10)), 0);
		TS_ASSERT_EQUALS(MacVenture::intersectionPercent(object, Common::Rect(-20, -20, 20, 20)), 100);
		TS_ASSERT_EQUALS(MacVenture::intersectionPercent(Common::Rect(), object), 0);
	}

	void test_drop_overlap_depends_on_destination_not_old_scroll_position() {
		const Common::Rect viewport(512, 342);
		const int positions[] = {0, 200, 1300, 30000};
		for (int position : positions) {
			const Common::Rect object(20, position, 30, position + 10);
			TS_ASSERT(MacVenture::translatedRectIntersects(object, Common::Point(40, 120 - position), viewport));
		}
	}

	void test_drop_overlap_retains_partial_edges() {
		const Common::Rect object(0, 0, 10, 10);
		const Common::Rect viewport(512, 342);
		TS_ASSERT(MacVenture::translatedRectIntersects(object, Common::Point(-9, 0), viewport));
		TS_ASSERT(!MacVenture::translatedRectIntersects(object, Common::Point(-10, 0), viewport));
		TS_ASSERT(MacVenture::translatedRectIntersects(object, Common::Point(511, 341), viewport));
		TS_ASSERT(!MacVenture::translatedRectIntersects(object, Common::Point(512, 0), viewport));
	}

	void test_drop_overlap_does_not_wrap_negative_coordinates() {
		const Common::Rect object(-32768, -32768, -32758, -32758);
		TS_ASSERT(!MacVenture::translatedRectIntersects(object, Common::Point(-32768, -32768), Common::Rect(512, 342)));
		TS_ASSERT(!MacVenture::translatedRectIntersects(Common::Rect(), Common::Point(), Common::Rect(512, 342)));
	}
};
