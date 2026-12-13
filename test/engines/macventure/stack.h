/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/script.h"

class MacVentureStackTestSuite : public CxxTest::TestSuite {
public:
	void test_full_stack_preserves_values_on_overflow() {
		MacVenture::EngineState state;
		for (int i = 0; i < 256; ++i)
			state.push(i);
		TS_ASSERT(!state.failed());
		state.push(999);
		TS_ASSERT(state.failed());
		TS_ASSERT_EQUALS(state.size(), 256);
		for (int i = 255; i >= 0; --i)
			TS_ASSERT_EQUALS(state.pop(), i);
	}

	void test_deep_index_access_preserves_word_patterns() {
		MacVenture::EngineState state;
		for (int i = 0; i < 256; ++i)
			state.push(int16(0x8000 + i));
		TS_ASSERT_EQUALS(state.peek(255), int16(0x8000));
		state.poke(255, -1);
		TS_ASSERT_EQUALS(state.peek(255), -1);
		TS_ASSERT_EQUALS(state.peek(0), int16(0x80ff));
		TS_ASSERT(!state.failed());
		state.clear();
		TS_ASSERT_EQUALS(state.size(), 0);
		TS_ASSERT(!state.failed());
	}

	void test_underflow_does_not_move_cursor() {
		MacVenture::EngineState state;
		TS_ASSERT_EQUALS(state.pop(), 0);
		TS_ASSERT(state.failed());
		TS_ASSERT_EQUALS(state.size(), 0);
		state.clear();
		TS_ASSERT(!state.failed());
		state.push(-1);
		TS_ASSERT_EQUALS(state.pop(), -1);
	}

	void test_invalid_offsets_preserve_live_words() {
		MacVenture::EngineState state;
		state.push(123);
		TS_ASSERT_EQUALS(state.peek(-256), 0);
		TS_ASSERT(state.failed());
		state.poke(1, 456);
		TS_ASSERT_EQUALS(state.peek(0), 123);
		TS_ASSERT_EQUALS(state.size(), 1);
	}

	void test_signed_offsets_preserve_written_frame_cells() {
		MacVenture::EngineState state;
		state.push(0x1111);
		state.push(0x2222);
		state.push(0x3333);
		state.pop();
		state.pop();
		TS_ASSERT_EQUALS(state.peek(-2), 0x3333);
		state.poke(-2, 0x4444);
		TS_ASSERT_EQUALS(state.peek(-2), 0x4444);
		TS_ASSERT_EQUALS(state.peek(0), 0x1111);
		TS_ASSERT_EQUALS(state.size(), 1);
		TS_ASSERT(!state.failed());
		state.clear();
		TS_ASSERT_EQUALS(state.peek(-2), 0x2222);
		TS_ASSERT_EQUALS(state.peek(-3), 0x4444);
		TS_ASSERT_EQUALS(state.size(), 0);
		TS_ASSERT(!state.failed());
	}

	void test_frame_access_rejects_both_allocation_boundaries() {
		MacVenture::EngineState state;
		state.push(123);
		state.poke(-255, 456);
		TS_ASSERT_EQUALS(state.peek(-255), 456);
		TS_ASSERT(!state.failed());
		state.poke(-256, 999);
		TS_ASSERT(state.failed());
		TS_ASSERT_EQUALS(state.peek(-255), 456);
		TS_ASSERT_EQUALS(state.peek(0), 123);
		state.clear();
		TS_ASSERT_EQUALS(state.peek(0), 0);
		TS_ASSERT(state.failed());
	}
};
