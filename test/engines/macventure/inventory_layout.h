/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/inventory_layout.h"

class MacVentureInventoryLayoutTestSuite : public CxxTest::TestSuite {
public:
	void test_compact_cascade_preserves_early_origins_and_wraps_at_edge() {
		const Common::Point baseline(4, 48), step(3, 26);
		const Common::Rect desktop(512, 342);
		TS_ASSERT(MacVenture::inventoryWindowOrigin(baseline, step, 0, desktop, false) == baseline);
		TS_ASSERT(MacVenture::inventoryWindowOrigin(baseline, step, 10, desktop, false) == Common::Point(34, 308));
		TS_ASSERT(MacVenture::inventoryWindowOrigin(baseline, step, 11, desktop, false) == Common::Point(7, 48));
		TS_ASSERT(MacVenture::inventoryWindowOrigin(baseline, step, 12, desktop, false) == Common::Point(10, 74));
	}

	void test_large_desktop_uses_supplied_settings_without_changing_compact_defaults() {
		TS_ASSERT(MacVenture::inventoryWindowOrigin(Common::Point(4, 41), Common::Point(25, 26),
													16, Common::Rect(640, 480), false) == Common::Point(404, 457));
		TS_ASSERT(MacVenture::inventoryWindowOrigin(Common::Point(4, 41), Common::Point(25, 26),
													17, Common::Rect(640, 480), false) == Common::Point(29, 41));
	}

	void test_threshold_equality_wraps_and_vertical_reset_precedes_horizontal() {
		TS_ASSERT(MacVenture::inventoryWindowOrigin(Common::Point(4, 48), Common::Point(3, 40),
													1, Common::Rect(100, 100), false) == Common::Point(7, 48));
		TS_ASSERT(MacVenture::inventoryWindowOrigin(Common::Point(4, 10), Common::Point(84, 5),
													1, Common::Rect(100, 100), false) == Common::Point(4, 15));
		TS_ASSERT(MacVenture::inventoryWindowOrigin(Common::Point(80, 10), Common::Point(10, 80),
													1, Common::Rect(100, 100), false) == Common::Point(80, 90));
	}

	void test_uninvited_preserves_horizontal_advance_and_resets_only_vertical() {
		const Common::Point baseline(4, 48), step(3, 26);
		const Common::Rect desktop(512, 342);
		TS_ASSERT(MacVenture::inventoryWindowOrigin(baseline, step, 11, desktop, true) == Common::Point(37, 334));
		TS_ASSERT(MacVenture::inventoryWindowOrigin(baseline, step, 12, desktop, true) == Common::Point(40, 48));
		TS_ASSERT(MacVenture::inventoryWindowOrigin(Common::Point(80, 10), Common::Point(10, 80),
													2, Common::Rect(100, 100), true) == Common::Point(100, 10));
	}

	void test_coordinate_addition_wraps_signed_words_without_overflow() {
		TS_ASSERT_EQUALS(MacVenture::addInventoryCoordinate(32760, 20), -32756);
		TS_ASSERT_EQUALS(MacVenture::addInventoryCoordinate(-32760, -20), 32756);
		TS_ASSERT(MacVenture::inventoryWindowOrigin(Common::Point(32760, 32760), Common::Point(20, 20),
													1, Common::Rect(32767, 32767), false) == Common::Point(-32756, -32756));
	}

	void test_reopened_window_uses_current_count_and_does_not_clamp_full_rectangle() {
		const Common::Point baseline(4, 48), step(3, 26);
		const Common::Rect desktop(512, 342);
		TS_ASSERT(MacVenture::inventoryWindowOrigin(baseline, step, 18, desktop, false) == Common::Point(28, 230));
		TS_ASSERT(MacVenture::inventoryWindowOrigin(baseline, step, 10, desktop, false).y + 125 > desktop.bottom);
	}
};
