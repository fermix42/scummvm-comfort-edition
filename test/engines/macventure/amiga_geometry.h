// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "engines/macventure/amiga_geometry.h"

class MacVentureAmigaGeometryTestSuite : public CxxTest::TestSuite {
public:
	void testPackedSignedEndpointDifferences() {
		TS_ASSERT_EQUALS(MacVenture::amigaPackedDimensions(20, 30, 36, 38), 0x00080010U);
		TS_ASSERT_EQUALS(MacVenture::amigaPackedDimensions(32760, 20, -32760, 28), 0x00070010U);
		TS_ASSERT_EQUALS(MacVenture::amigaPackedDimensions(-32760, 20, 32760, 28), 0x0008fff0U);
		TS_ASSERT_EQUALS(MacVenture::amigaPackedDimensions(0, 32760, 8, -32760), 0x00100008U);
		TS_ASSERT_EQUALS(MacVenture::amigaPackedDimensions(0, 0, 0, 0), 0U);
		TS_ASSERT_EQUALS(MacVenture::amigaSignedWord(0x8000), -32768);
		TS_ASSERT_EQUALS(MacVenture::amigaSignedWord(0xffff), -1);
	}
	void test_selection_query_window_scroll_and_unexpanded_edges() {
		const Common::Rect bounds = MacVenture::amigaSelectionQuery(Common::Point(130, 95), Common::Point(110, 65), Common::Point(100, 50), Common::Point(7, 9));
		TS_ASSERT_EQUALS(bounds.left, 17);
		TS_ASSERT_EQUALS(bounds.top, 24);
		TS_ASSERT_EQUALS(bounds.right, 37);
		TS_ASSERT_EQUALS(bounds.bottom, 54);
		TS_ASSERT(!bounds.intersects(Common::Rect(37, 24, 40, 54)));
		const Common::Rect outside = MacVenture::amigaSelectionQuery(Common::Point(110, 65), Common::Point(300, 250), Common::Point(100, 50), Common::Point());
		TS_ASSERT_EQUALS(outside.right, 200);
		TS_ASSERT_EQUALS(outside.bottom, 200);
		TS_ASSERT(MacVenture::amigaSelectionQuery(Common::Point(10, 10), Common::Point(10, 10), Common::Point(), Common::Point()).isEmpty());
	}

	void test_move_leading_signed_limits_without_trailing_intersection() {
		TS_ASSERT(MacVenture::amigaMoveLeadingCoordinates(-500, -500, Common::Point()));
		TS_ASSERT(MacVenture::amigaMoveLeadingCoordinates(157, 99, Common::Point()));
		TS_ASSERT(!MacVenture::amigaMoveLeadingCoordinates(158, 99, Common::Point()));
		TS_ASSERT(!MacVenture::amigaMoveLeadingCoordinates(157, 100, Common::Point()));
		TS_ASSERT(MacVenture::amigaMoveLeadingCoordinates(160, 102, Common::Point(-3, -3)));
		TS_ASSERT(MacVenture::amigaMoveLeadingCoordinates(32760, 0, Common::Point(16, 0)));
	}
};
