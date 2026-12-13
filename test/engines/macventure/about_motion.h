/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/about_motion.h"

class MacVentureAboutMotionTestSuite : public CxxTest::TestSuite {
public:
	void test_initialization_and_update_order() {
		MacVenture::AboutFragmentMotion motion;
		TS_ASSERT(MacVenture::initializeAboutFragment(Common::Rect(60, 23, 120, 114), 0, 62, motion));
		TS_ASSERT(motion.position == Common::Point(60, 23));
		TS_ASSERT(motion.velocity == Common::Point(0, 9));
		TS_ASSERT(motion.acceleration == Common::Point(0, 2));
		TS_ASSERT(MacVenture::advanceAboutFragment(motion, Common::Rect(511, 301)));
		TS_ASSERT(motion.position == Common::Point(60, 32));
		TS_ASSERT(motion.velocity == Common::Point(0, 11));
	}

	void test_edge_contact_and_crossing_are_distinct() {
		MacVenture::AboutFragmentMotion motion;
		motion.position = Common::Point(5, 10);
		motion.velocity = Common::Point(0, 0);
		motion.acceleration = Common::Point(0, 0);
		motion.bounds = Common::Rect(2, 3);
		TS_ASSERT(MacVenture::advanceAboutFragment(motion, Common::Rect(5, 10)));
		motion.velocity.y = 1;
		TS_ASSERT(!MacVenture::advanceAboutFragment(motion, Common::Rect(5, 10)));
		motion.position = Common::Point(-2, 0);
		motion.velocity = Common::Point(0, 0);
		TS_ASSERT(MacVenture::advanceAboutFragment(motion, Common::Rect(5, 10)));
		motion.velocity.x = -1;
		TS_ASSERT(!MacVenture::advanceAboutFragment(motion, Common::Rect(5, 10)));
	}

	void test_signed_word_wraparound() {
		MacVenture::AboutFragmentMotion motion;
		motion.position = Common::Point(32767, -32768);
		motion.velocity = Common::Point(1, -1);
		motion.acceleration = Common::Point(-32768, 32767);
		motion.bounds = Common::Rect(1, 1);
		TS_ASSERT(!MacVenture::advanceAboutFragment(motion, Common::Rect(100, 100)));
		TS_ASSERT(motion.position == Common::Point(-32768, 32767));
		TS_ASSERT(motion.velocity == Common::Point(-32767, 32766));
	}

	void test_invalid_parameters_leave_state_unchanged() {
		MacVenture::AboutFragmentMotion motion;
		motion.position = Common::Point(42, 43);
		TS_ASSERT(!MacVenture::initializeAboutFragment(Common::Rect(2, 3), 0, 2, motion));
		TS_ASSERT(!MacVenture::initializeAboutFragment(Common::Rect(2, 3), 3, 3, motion));
		TS_ASSERT(motion.position == Common::Point(42, 43));
		motion.bounds = Common::Rect();
		TS_ASSERT(!MacVenture::advanceAboutFragment(motion, Common::Rect(100, 100)));
		TS_ASSERT(motion.position == Common::Point(42, 43));
	}
};
