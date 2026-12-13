/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/tick_clock.h"

class MacVentureTickClockTestSuite : public CxxTest::TestSuite {
public:
	void test_amiga_dos_delay_units_and_safe_nonpositive_intervals() {
		TS_ASSERT_EQUALS(MacVenture::amigaDosDelayMillis(1), 20U);
		TS_ASSERT_EQUALS(MacVenture::amigaDosDelayMillis(8), 160U);
		TS_ASSERT_EQUALS(MacVenture::amigaDosDelayMillis(50), 1000U);
		TS_ASSERT_EQUALS(MacVenture::amigaDosDelayMillis(32767), 655340U);
		TS_ASSERT_EQUALS(MacVenture::amigaDosDelayMillis(0), 0U);
		TS_ASSERT_EQUALS(MacVenture::amigaDosDelayMillis(-1), 0U);
		TS_ASSERT_EQUALS(MacVenture::amigaDosDelayMillis(-32768), 0U);
	}

	void test_waits_target_tick_boundaries_instead_of_fixed_durations() {
		MacVenture::MacTickClock clock;
		TS_ASSERT_EQUALS(clock.waitMillis(0, 3), 50U);
		TS_ASSERT_EQUALS(clock.waitMillis(62, 3), 38U);
		TS_ASSERT_EQUALS(clock.waitMillis(109, 3), 41U);
		TS_ASSERT_EQUALS(clock.waitMillis(1016, 1), 1U);
	}

	void test_fractional_tick_periods_do_not_accumulate_rounding_error() {
		MacVenture::MacTickClock clock;
		TS_ASSERT_EQUALS(clock.waitMillis(0, 20), 334U);
		TS_ASSERT_EQUALS(clock.waitMillis(334, 20), 333U);
		TS_ASSERT_EQUALS(clock.waitMillis(667, 20), 333U);
	}

	void test_backend_wrap_preserves_the_extended_tick_phase() {
		MacVenture::MacTickClock clock;
		clock.observe(0xfffffff0U);
		clock.observe(20);
		TS_ASSERT_EQUALS(clock.waitMillis(20, 3), 34U);
		TS_ASSERT_EQUALS(clock.waitMillis(20, 3), 34U);
	}

	void test_nonpositive_and_maximum_signed_word_intervals() {
		MacVenture::MacTickClock clock;
		TS_ASSERT_EQUALS(clock.waitMillis(999, 0), 0U);
		TS_ASSERT_EQUALS(clock.waitMillis(1000, -32768), 0U);
		TS_ASSERT_EQUALS(clock.waitMillis(1000, 32767), 546117U);
	}
};
