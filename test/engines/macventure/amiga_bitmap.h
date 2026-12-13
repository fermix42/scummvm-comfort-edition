/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>
#include "engines/macventure/amiga_bitmap.h"

class MacVentureAmigaBitmapTestSuite : public CxxTest::TestSuite {
public:
	void test_masked_phase_truth_tables_at_independent_depths() {
		for (uint imageDepth = 1; imageDepth <= 4; ++imageDepth) {
			for (uint maskDepth = 1; maskDepth <= 4; ++maskDepth) {
				for (uint destination = 0; destination < 16; ++destination) {
					for (uint image = 0; image < 16; ++image) {
						for (uint mask = 0; mask < 16; ++mask) {
							for (bool selected : {false, true}) {
								byte expected = 0;
								for (uint plane = 0; plane < 4; ++plane) {
									bool bit = (destination >> plane) & 1;
									const bool maskBit = (mask >> plane) & 1;
									if (plane < maskDepth && maskBit)
										bit = false;
									if (plane < imageDepth) {
										bool source = (image >> plane) & 1;
										if (selected) {
											source = !source;
											if (plane < maskDepth)
												source = source && maskBit;
										}
										bit ^= source;
									}
									expected |= byte(bit) << plane;
								}
								TS_ASSERT_EQUALS(MacVenture::amigaBitmapPixel(destination, image, mask, imageDepth, maskDepth, true, true, selected, true), expected);
							}
						}
					}
				}
			}
		}
	}

	void test_black_mask_only_and_source_depth_copy() {
		TS_ASSERT_EQUALS(MacVenture::amigaBitmapPixel(8, 0, 15, 4, 4, true, true, false, true), 0);
		TS_ASSERT_EQUALS(MacVenture::amigaBitmapPixel(8, 0, 15, 4, 4, true, true, true, true), 15);
		TS_ASSERT_EQUALS(MacVenture::amigaBitmapPixel(15, 0, 5, 1, 4, false, true, false, true), 10);
		TS_ASSERT_EQUALS(MacVenture::amigaBitmapPixel(8, 1, 0, 3, 1, true, false, false, true), 9);
		TS_ASSERT_EQUALS(MacVenture::amigaBitmapPixel(15, 0, 0, 3, 1, true, false, false, true), 8);
		TS_ASSERT_EQUALS(MacVenture::amigaBitmapPixel(8, 1, 0, 3, 1, true, false, true, true), 14);
		TS_ASSERT_EQUALS(MacVenture::amigaBitmapPixel(0, 0, 0, 4, 4, true, true, true, false), 15);
	}
};
