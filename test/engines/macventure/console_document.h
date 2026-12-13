/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "macventure/console_document.h"

class MacVentureConsoleDocumentTestSuite : public CxxTest::TestSuite {
public:
	void test_visible_line_is_preserved_for_oversized_append() {
		Common::U32String text("first\nsecond\nlast\n");
		Common::Array<uint32> starts;
		for (uint32 value : {0U, 6U, 13U, 18U})
			starts.push_back(value);
		MacVenture::ConsoleTrim trim;
		TS_ASSERT(MacVenture::planConsoleTrim(text, 2000, starts, 2, trim));
		TS_ASSERT_EQUALS(trim.characters, 13U);
		TS_ASSERT_EQUALS(trim.rows, 2U);
		TS_ASSERT(MacVenture::planConsoleTrim(text, 2000, starts, 0, trim));
		TS_ASSERT_EQUALS(trim.characters, 0U);
		TS_ASSERT_EQUALS(trim.rows, 0U);
	}

	void test_trim_stops_at_a_line_start_before_the_paragraph_cut() {
		Common::U32String text("first\nsecond\nlast\n");
		Common::Array<uint32> starts;
		for (uint32 value : {0U, 4U, 8U, 13U})
			starts.push_back(value);
		MacVenture::ConsoleTrim trim;
		TS_ASSERT(MacVenture::planConsoleTrim(text, 1012, starts, 3, trim));
		TS_ASSERT_EQUALS(trim.characters, 4U);
		TS_ASSERT_EQUALS(trim.rows, 1U);
	}

	void test_invalid_layout_and_unterminated_search_do_not_publish_a_trim() {
		MacVenture::ConsoleTrim trim;
		trim.characters = 7;
		trim.rows = 3;
		Common::Array<uint32> starts;
		starts.push_back(0);
		starts.push_back(9);
		TS_ASSERT(!MacVenture::planConsoleTrim(Common::U32String("text\n"), 2000, starts, 1, trim));
		TS_ASSERT_EQUALS(trim.characters, 7U);
		TS_ASSERT_EQUALS(trim.rows, 3U);
		starts[1] = 2;
		TS_ASSERT(!MacVenture::planConsoleTrim(Common::U32String("text"), 2000, starts, 1, trim));
		TS_ASSERT_EQUALS(trim.characters, 7U);
		TS_ASSERT_EQUALS(trim.rows, 3U);
	}

	void test_character_indices_and_bounded_returns() {
		Common::U32String text;
		text += 0x00e9;
		TS_ASSERT(!MacVenture::appendConsoleReturn(text));
		text += 0x00e9;
		TS_ASSERT(MacVenture::appendConsoleReturn(text));
		TS_ASSERT(MacVenture::appendConsoleReturn(text));
		TS_ASSERT(!MacVenture::appendConsoleReturn(text));
		TS_ASSERT_EQUALS(text.size(), 4U);
		Common::Array<uint32> starts;
		starts.push_back(0);
		starts.push_back(3);
		MacVenture::ConsoleTrim trim;
		TS_ASSERT(MacVenture::planConsoleTrim(text, 2000, starts, 1, trim));
		TS_ASSERT_EQUALS(trim.characters, 3U);
		TS_ASSERT_EQUALS(trim.rows, 1U);
	}
};
