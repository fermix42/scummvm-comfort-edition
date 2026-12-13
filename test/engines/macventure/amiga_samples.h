// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "macventure/amiga_samples.h"

class AmigaSamplesTestSuite : public CxxTest::TestSuite {
public:
	void test_deja_vu_two_special_sample_period_is_scoped_to_its_resource() {
		using namespace MacVenture;
		TS_ASSERT_EQUALS(amigaSamplePlaybackPeriod(800, kAmigaSampleDejaVu2, 2), 400);
		TS_ASSERT_EQUALS(amigaSamplePlaybackPeriod(801, kAmigaSampleDejaVu2, 2), 400);
		TS_ASSERT_EQUALS(amigaSamplePlaybackPeriod(16, kAmigaSampleDejaVu2, 2), 8);
		TS_ASSERT_EQUALS(amigaSamplePlaybackPeriod(800, kAmigaSampleDejaVu2, 3), 800);
		const AmigaSampleProfile profiles[] = {kAmigaSampleStandard, kAmigaSampleDejaVu, kAmigaSampleShadowgate};
		for (AmigaSampleProfile profile : profiles)
			TS_ASSERT_EQUALS(amigaSamplePlaybackPeriod(800, profile, 2), 800);
	}

	void test_standard_extent_and_title_padding_boundaries() {
		using namespace MacVenture;
		TS_ASSERT_EQUALS(amigaSamplePlaybackLength(1024, kAmigaSampleStandard), 1024U);
		TS_ASSERT_EQUALS(amigaSamplePlaybackLength(1024, kAmigaSampleShadowgate), 384U);
		TS_ASSERT_EQUALS(amigaSamplePlaybackLength(512, kAmigaSampleShadowgate), 0U);
		TS_ASSERT_EQUALS(amigaSamplePlaybackLength(256, kAmigaSampleShadowgate), 0U);
		TS_ASSERT_EQUALS(amigaSamplePlaybackLength(402, kAmigaSampleDejaVu2), 400U);
		TS_ASSERT_EQUALS(amigaSamplePlaybackLength(404, kAmigaSampleDejaVu2), 274U);
	}
	void test_shadowgate_padding_cutoff_and_large_extent() {
		using namespace MacVenture;
		TS_ASSERT_EQUALS(amigaSamplePlaybackLength(639, kAmigaSampleShadowgate), 0U);
		TS_ASSERT_EQUALS(amigaSamplePlaybackLength(640, kAmigaSampleShadowgate), 0U);
		TS_ASSERT_EQUALS(amigaSamplePlaybackLength(641, kAmigaSampleShadowgate), 1U);
		TS_ASSERT_EQUALS(amigaSamplePlaybackLength(0xffffffffU, kAmigaSampleShadowgate), 0xfffffd7fU);
		TS_ASSERT_EQUALS(amigaSamplePlaybackLength(640, kAmigaSampleStandard), 640U);
		TS_ASSERT_EQUALS(amigaSamplePlaybackLength(640, kAmigaSampleDejaVu), 640U);
	}
	void test_empty_or_short_data_never_wraps() {
		using namespace MacVenture;
		for (uint i = 0; i < 3; ++i) {
			TS_ASSERT_EQUALS(amigaSamplePlaybackLength(0, AmigaSampleProfile(i)), 0U);
			TS_ASSERT(amigaSamplePlaybackLength(1, AmigaSampleProfile(i)) <= 1U);
		}
	}
};
