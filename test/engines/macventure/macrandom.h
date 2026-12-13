/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/macrandom.h"

class MacVentureMacRandomTestSuite : public CxxTest::TestSuite {
public:
	void test_word_and_state_vectors() {
		MacVenture::MacRandom random;
		const uint32 states[] = {16807, 282475249, 1622650073, 984943658, 1144108930};
		const uint16 words[] = {0x41a7, 0x3af1, 0xacd9, 0x0c2a, 0xb782};
		for (uint i = 0; i < ARRAYSIZE(states); ++i) {
			TS_ASSERT_EQUALS(random.nextWord(), words[i]);
			TS_ASSERT_EQUALS(random.getSeed(), states[i]);
		}
	}
	void test_signed_minimum_word_maps_to_zero_without_changing_stored_state() {
		MacVenture::MacRandom random;
		TS_ASSERT(random.setSeed(958682087));
		TS_ASSERT_EQUALS(random.nextWord(), 0);
		TS_ASSERT_EQUALS(random.getSeed(), 32768U);
	}
	void test_zero_state_and_invalid_restore() {
		MacVenture::MacRandom random;
		TS_ASSERT(random.setSeed(0));
		TS_ASSERT_EQUALS(random.nextWord(), 0);
		TS_ASSERT(!random.setSeed(0x80000000));
		TS_ASSERT_EQUALS(random.getSeed(), 0U);
	}
	void test_restoring_state_reproduces_future_words() {
		MacVenture::MacRandom random;
		for (uint i = 0; i < 37; ++i)
			random.nextWord();
		MacVenture::MacRandom restored;
		TS_ASSERT(restored.setSeed(random.getSeed()));
		for (uint i = 0; i < 100; ++i)
			TS_ASSERT_EQUALS(random.nextWord(), restored.nextWord());
	}
};
