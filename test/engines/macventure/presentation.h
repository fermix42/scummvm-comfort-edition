/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/presentation.h"

class MacVenturePresentationTestSuite : public CxxTest::TestSuite {
public:
	void test_expansion_converges_without_moving_the_target() {
		const Common::Rect target(100, 80, 180, 140);
		const Common::Point origin(250, 230);
		int previousWidth = 0;
		for (uint step = 0; step < 10; ++step) {
			const Common::Rect r = MacVenture::outlineFrame(origin, target, true, step);
			TS_ASSERT(r.width() >= previousWidth);
			TS_ASSERT(r.width() <= target.width());
			TS_ASSERT(r.height() <= target.height());
			TS_ASSERT(r.left >= target.left);
			previousWidth = r.width();
		}
		TS_ASSERT_EQUALS(target, Common::Rect(100, 80, 180, 140));
	}

	void test_contraction_starts_at_the_window_and_shrinks() {
		const Common::Rect target(10, 20, 210, 120);
		const Common::Point center(110, 70);
		TS_ASSERT_EQUALS(MacVenture::outlineFrame(center, target, false, 0), target);
		int previousWidth = target.width();
		for (uint step = 1; step < 10; ++step) {
			const Common::Rect r = MacVenture::outlineFrame(center, target, false, step);
			TS_ASSERT(r.width() <= previousWidth);
			TS_ASSERT(r.left >= target.left);
			TS_ASSERT(r.right <= target.right);
			previousWidth = r.width();
		}
		TS_ASSERT(previousWidth < target.width() / 4);
	}

	void test_screen_translation_preserves_geometry() {
		for (uint step = 0; step < 10; ++step) {
			Common::Rect r = MacVenture::outlineFrame(Common::Point(30, 50), Common::Rect(10, 20, 90, 100), true, step);
			r.translate(-300, -200);
			TS_ASSERT_EQUALS(r, MacVenture::outlineFrame(Common::Point(-270, -150), Common::Rect(-290, -180, -210, -100), true, step));
		}
	}

	void test_point_effect_and_frame_bound_are_safe() {
		const Common::Rect point(7, 9, 7, 9);
		TS_ASSERT_EQUALS(MacVenture::outlineFrame(Common::Point(7, 9), point, true, 0), point);
		TS_ASSERT_EQUALS(MacVenture::outlineFrame(Common::Point(4, 6), point, true, 1000000), MacVenture::outlineFrame(Common::Point(4, 6), point, true, 9));
	}
};
