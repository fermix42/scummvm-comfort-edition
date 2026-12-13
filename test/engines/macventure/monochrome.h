/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/monochrome.h"

class MacVentureMonochromeTestSuite : public CxxTest::TestSuite {
public:
	void test_two_inversions_restore_all_palette_entries() {
		Graphics::ManagedSurface surface(256, 1, Graphics::PixelFormat::createFormatCLUT8());
		for (int x = 0; x < 256; ++x)
			surface.setPixel(x, 0, x);
		TS_ASSERT(MacVenture::invertMonochromePixels(surface, 0, 255));
		TS_ASSERT_EQUALS(surface.getPixel(0, 0), 255U);
		TS_ASSERT_EQUALS(surface.getPixel(255, 0), 0U);
		for (int x = 1; x < 255; ++x)
			TS_ASSERT_EQUALS(surface.getPixel(x, 0), uint32(x));
		TS_ASSERT(MacVenture::invertMonochromePixels(surface, 0, 255));
		for (int x = 0; x < 256; ++x)
			TS_ASSERT_EQUALS(surface.getPixel(x, 0), uint32(x));
	}

	void test_subsurface_inversion_leaves_neighbors_untouched() {
		Graphics::ManagedSurface parent(4, 3, Graphics::PixelFormat::createFormatCLUT8());
		parent.fillRect(Common::Rect(4, 3), 255);
		Graphics::ManagedSurface inner(parent, Common::Rect(1, 1, 3, 2));
		TS_ASSERT(MacVenture::invertMonochromePixels(inner, 0, 255));
		for (int y = 0; y < 3; ++y)
			for (int x = 0; x < 4; ++x)
				TS_ASSERT_EQUALS(parent.getPixel(x, y), uint32(y == 1 && x >= 1 && x < 3 ? 0 : 255));
	}

	void test_invalid_inputs_are_rejected_without_mutation() {
		Graphics::ManagedSurface empty;
		TS_ASSERT(!MacVenture::invertMonochromePixels(empty, 0, 255));
		Graphics::ManagedSurface color(2, 1, Graphics::PixelFormat::createFormatRGBA32());
		color.fillRect(Common::Rect(2, 1), 0x12345678);
		TS_ASSERT(!MacVenture::invertMonochromePixels(color, 0, 255));
		TS_ASSERT_EQUALS(color.getPixel(0, 0), 0x12345678U);
		Graphics::ManagedSurface mono(2, 1, Graphics::PixelFormat::createFormatCLUT8());
		mono.fillRect(Common::Rect(2, 1), 7);
		TS_ASSERT(!MacVenture::invertMonochromePixels(mono, 7, 7));
		TS_ASSERT_EQUALS(mono.getPixel(0, 0), 7U);
	}
};
