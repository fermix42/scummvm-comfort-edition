// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "engines/macventure/amigarandom.h"

class MacVentureAmigaRandomTestSuite : public CxxTest::TestSuite {
public:
	void testBoundDependentStateAndResultVectors() {
		struct Vector {
			uint32 seed;
			uint16 bound;
			uint32 state;
			uint16 result;
		};
		const Vector vectors[] = {
			{0x00000000, 0, 0x223c4de6, 19942},
			{0x00000000, 1, 0x1d872b41, 0},
			{0x00000000, 2, 0x1d872b41, 0},
			{0x00000000, 100, 0x315f0087, 0},
			{0x00000000, 65535, 0x223c4de6, 19941},
			{0x00000001, 0, 0x00010000, 0},
			{0x00000001, 1, 0x00000002, 0},
			{0x00000001, 2, 0x00000002, 0},
			{0x00000001, 100, 0x00000080, 0},
			{0x00000001, 65535, 0x00010000, 0},
			{0x80000000, 0, 0x223c4de6, 19942},
			{0x80000000, 1, 0x1d872b41, 0},
			{0x80000000, 2, 0x1d872b41, 0},
			{0x80000000, 100, 0x315f0087, 0},
			{0x80000000, 65535, 0x223c4de6, 19941},
			{0xffffffff, 0, 0x3c288944, 35140},
			{0xffffffff, 1, 0xe278d4bf, 0},
			{0xffffffff, 2, 0xe278d4bf, 1},
			{0xffffffff, 100, 0x2195ff7a, 99},
			{0xffffffff, 65535, 0x3c288944, 35139},
			{0x12345678, 0, 0x2967de03, 56835},
			{0x12345678, 1, 0x2468acf0, 0},
			{0x12345678, 2, 0x2468acf0, 1},
			{0x12345678, 100, 0xeb954d49, 30},
			{0x12345678, 65535, 0x2967de03, 56834},
		};
		for (const auto &v : vectors) {
			MacVenture::AmigaRandom random;
			random.setSeed(v.seed);
			TS_ASSERT_EQUALS(random.next(v.bound), v.result);
			TS_ASSERT_EQUALS(random.getSeed(), v.state);
		}
	}
	void testMixedBoundsAndRestoredFullState() {
		MacVenture::AmigaRandom random;
		const uint16 bounds[] = {0, 1, 2, 100, 65535, 100, 0, 2, 1};
		TS_ASSERT_EQUALS(random.next(0), 19942);
		TS_ASSERT_EQUALS(random.getSeed(), 0x223c4de6U);
		TS_ASSERT_EQUALS(random.next(1), 0);
		TS_ASSERT_EQUALS(random.getSeed(), 0x44789bccU);
		TS_ASSERT_EQUALS(random.next(2), 0);
		TS_ASSERT_EQUALS(random.getSeed(), 0x88f13798U);
		TS_ASSERT_EQUALS(random.next(100), 38);
		TS_ASSERT_EQUALS(random.getSeed(), 0x3fd86183U);
		TS_ASSERT_EQUALS(random.next(65535), 10100);
		TS_ASSERT_EQUALS(random.getSeed(), 0x578f2775U);
		TS_ASSERT_EQUALS(random.next(100), 53);
		TS_ASSERT_EQUALS(random.getSeed(), 0x9b4f88a8U);
		TS_ASSERT_EQUALS(random.next(0), 55137);
		TS_ASSERT_EQUALS(random.getSeed(), 0xde73d761U);
		TS_ASSERT_EQUALS(random.next(2), 1);
		TS_ASSERT_EQUALS(random.getSeed(), 0xa1608583U);
		TS_ASSERT_EQUALS(random.next(1), 0);
		TS_ASSERT_EQUALS(random.getSeed(), 0x5f462047U);
		MacVenture::AmigaRandom restored;
		restored.setSeed(random.getSeed());
		for (uint i = 0; i < 100; ++i) {
			for (uint16 bound : bounds)
				TS_ASSERT_EQUALS(random.next(bound), restored.next(bound));
		}
	}
};
