/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/about_dejavu2.h"

class MacVentureAboutDejaVu2TestSuite : public CxxTest::TestSuite {
public:
	void test_signed_resource_placements() {
		const uint16 values[] = {0x8001, 0x8000, 37, 19, 128, 0, 0xffff, 0xfffe};
		Common::Array<byte> data;
		data.resize(sizeof(values));
		for (uint i = 0; i < ARRAYSIZE(values); ++i)
			WRITE_BE_UINT16(data.data() + i * 2, values[i]);
		Common::Array<MacVenture::AboutPlacement> placements;
		TS_ASSERT(MacVenture::decodeAboutPlacements(data, placements));
		TS_ASSERT_EQUALS(placements.size(), 2U);
		TS_ASSERT_EQUALS(placements[0].picture, -32767);
		TS_ASSERT_EQUALS(placements[0].mask, -32768);
		TS_ASSERT_EQUALS(placements[0].x, 37);
		TS_ASSERT_EQUALS(placements[0].y, 19);
		TS_ASSERT_EQUALS(placements[1].x, -1);
		TS_ASSERT_EQUALS(placements[1].y, -2);
	}

	void test_bad_placement_lengths_preserve_previous_output() {
		Common::Array<MacVenture::AboutPlacement> placements;
		MacVenture::AboutPlacement initial = {1, 2, 3, 4};
		placements.push_back(initial);
		Common::Array<byte> data;
		TS_ASSERT(!MacVenture::decodeAboutPlacements(data, placements));
		data.resize(9);
		TS_ASSERT(!MacVenture::decodeAboutPlacements(data, placements));
		data.resize(65 * 8);
		TS_ASSERT(!MacVenture::decodeAboutPlacements(data, placements));
		TS_ASSERT_EQUALS(placements.size(), 1U);
		TS_ASSERT_EQUALS(placements[0].picture, 1);
		TS_ASSERT_EQUALS(placements[0].y, 4);
	}

	void test_local_random_unsigned_wrap_and_zero_seed() {
		MacVenture::AboutLocalRandom localRandom(1);
		TS_ASSERT_EQUALS(localRandom.next(), 16838);
		TS_ASSERT_EQUALS(localRandom.next(), 5758);
		TS_ASSERT_EQUALS(localRandom.next(), 10113);
		MacVenture::AboutLocalRandom zero(0);
		TS_ASSERT_EQUALS(zero.next(), 0);
		TS_ASSERT_EQUALS(zero.seed(), 12345U);
		MacVenture::AboutLocalRandom maximum(0xffffffffU);
		maximum.next();
		TS_ASSERT_EQUALS(maximum.seed(), 3191464396U);
	}

	void test_credit_shuffle_consumes_every_draw_and_rejects_invalid_count() {
		MacVenture::AboutLocalRandom localRandom(1), reference(1);
		Common::Array<uint> order;
		TS_ASSERT(MacVenture::shuffleAboutCredits(16, localRandom, order));
		TS_ASSERT_EQUALS(order.size(), 16U);
		for (uint i = 0; i < 16; ++i) {
			reference.next();
			uint found = 0;
			for (uint value : order)
				found += value == i;
			TS_ASSERT_EQUALS(found, 1U);
		}
		TS_ASSERT_EQUALS(localRandom.seed(), reference.seed());
		const uint32 seed = localRandom.seed();
		const Common::Array<uint> previous = order;
		TS_ASSERT(!MacVenture::shuffleAboutCredits(0, localRandom, order));
		TS_ASSERT(!MacVenture::shuffleAboutCredits(65, localRandom, order));
		TS_ASSERT(order == previous);
		TS_ASSERT_EQUALS(localRandom.seed(), seed);
		TS_ASSERT(MacVenture::shuffleAboutCredits(1, localRandom, order));
		reference.next();
		TS_ASSERT_EQUALS(localRandom.seed(), reference.seed());
		TS_ASSERT_EQUALS(order.size(), 1U);
		TS_ASSERT_EQUALS(order[0], 0U);
	}
};
