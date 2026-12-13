// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "macventure/amiga_console.h"
#include "macventure/amiga_console_input.h"

class AmigaConsoleTestSuite : public CxxTest::TestSuite {
public:
	void test_legacy_continue_mouse_click_advances_once() {
		MacVenture::AmigaConsoleInputSession input;
		input.begin(MacVenture::kLegacyConsoleInput);
		TS_ASSERT_EQUALS(input.mouse(true, true, true), MacVenture::kAdvanceConsoleInput);
		TS_ASSERT_EQUALS(input.mouse(true, true, false), MacVenture::kIgnoreConsoleInput);
		TS_ASSERT_EQUALS(input.mouse(true, true, true), MacVenture::kAdvanceConsoleInput);
		TS_ASSERT_EQUALS(input.mouse(true, true, false), MacVenture::kIgnoreConsoleInput);
	}

	void test_legacy_continue_key_release_does_not_advance_again() {
		MacVenture::AmigaConsoleInputSession input;
		input.begin(MacVenture::kLegacyConsoleInput);
		TS_ASSERT_EQUALS(input.key(false), MacVenture::kAdvanceConsoleInput);
		TS_ASSERT_EQUALS(input.key(true), MacVenture::kIgnoreConsoleInput);
		input.focusPrompt(false);
		TS_ASSERT_EQUALS(input.key(false), MacVenture::kIgnoreConsoleInput);
	}

	void test_exact_width_word_wraps_before_paragraph_end() {
		Common::Array<Common::String> lines;
		Common::Array<uint32> starts;
		MacVenture::layoutAmigaConsole("word one.\n\n", 9, lines, starts);
		TS_ASSERT_EQUALS(lines.size(), 3U);
		TS_ASSERT_EQUALS(lines[0], "word");
		TS_ASSERT_EQUALS(lines[1], "one.");
		TS_ASSERT_EQUALS(lines[2], "");
		TS_ASSERT_EQUALS(starts[0], 0U);
		TS_ASSERT_EQUALS(starts[1], 5U);
		TS_ASSERT_EQUALS(starts[2], 10U);
	}

	void test_exact_width_word_wraps_before_document_end() {
		Common::Array<Common::String> lines;
		Common::Array<uint32> starts;
		MacVenture::layoutAmigaConsole("one two", 7, lines, starts);
		TS_ASSERT_EQUALS(lines.size(), 2U);
		TS_ASSERT_EQUALS(lines[0], "one");
		TS_ASSERT_EQUALS(lines[1], "two");
		TS_ASSERT_EQUALS(starts[1], 4U);
	}

	void test_short_block_retains_blank_row_for_pagination() {
		Common::Array<Common::String> lines;
		Common::Array<uint32> starts;
		MacVenture::layoutAmigaConsole("hello\n\n", 36, lines, starts);
		TS_ASSERT_EQUALS(lines.size(), 2U);
		TS_ASSERT_EQUALS(lines[0], "hello");
		TS_ASSERT_EQUALS(lines[1], "");
		TS_ASSERT_EQUALS(starts[1], 6U);
	}

	void test_long_word_and_minimum_width_make_progress() {
		Common::Array<Common::String> lines;
		Common::Array<uint32> starts;
		MacVenture::layoutAmigaConsole("abcdefg", 3, lines, starts);
		TS_ASSERT_EQUALS(lines.size(), 3U);
		TS_ASSERT_EQUALS(lines[0], "abc");
		TS_ASSERT_EQUALS(lines[1], "def");
		TS_ASSERT_EQUALS(lines[2], "g");
		MacVenture::layoutAmigaConsole("ab", 0, lines, starts);
		TS_ASSERT_EQUALS(lines.size(), 2U);
		TS_ASSERT_EQUALS(lines[0], "a");
		TS_ASSERT_EQUALS(lines[1], "b");
	}

	void test_wrapped_spaces_do_not_indent_the_next_row() {
		Common::Array<Common::String> lines;
		Common::Array<uint32> starts;
		MacVenture::layoutAmigaConsole("one  two\n\n", 5, lines, starts);
		TS_ASSERT_EQUALS(lines.size(), 3U);
		TS_ASSERT_EQUALS(lines[1], "two");
		TS_ASSERT_EQUALS(starts[1], 5U);
	}

	void test_manual_scroll_and_reflow_preserve_word_boundaries() {
		const Common::String document = "alpha beta gamma delta";
		TS_ASSERT_EQUALS(MacVenture::amigaConsoleScrollCharacter(document, 6, 24576), 6U);
		TS_ASSERT_EQUALS(MacVenture::amigaConsoleScrollCharacter(document, 6, 24576,
																 MacVenture::kAmigaConsoleScrollForward),
						 11U);
		TS_ASSERT_EQUALS(MacVenture::amigaConsoleScrollCharacter(document, 6, 24576,
																 MacVenture::kAmigaConsoleReflow),
						 6U);
		TS_ASSERT_EQUALS(MacVenture::amigaConsoleScrollCharacter(document, 6, 65535), 17U);
		TS_ASSERT_EQUALS(MacVenture::amigaConsoleScrollCharacter(document, 30, 65535), 0U);
		TS_ASSERT_EQUALS(MacVenture::amigaConsoleScrollCharacter("", 0, 65535), 0U);
	}
};
