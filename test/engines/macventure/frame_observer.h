/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "common/ptr.h"
#include "engines/macventure/frame_observer.h"

class MacVentureFrameObserverTestSuite : public CxxTest::TestSuite {
public:
	void test_hashes_only_the_requested_rectangle_and_black_index() {
		Graphics::Surface surface;
		surface.create(4, 3, Graphics::PixelFormat::createFormatCLUT8());
		surface.fillRect(Common::Rect(4, 3), 255);
		*static_cast<byte *>(surface.getBasePtr(2, 0)) = 7;
		*static_cast<byte *>(surface.getBasePtr(1, 1)) = 7;
		MacVenture::SceneFrameObserver observer;
		TS_ASSERT(observer.record(surface, Common::Rect(1, 0, 3, 2), 7, 10));
		TS_ASSERT_EQUALS(observer.frames().size(), 1U);
		TS_ASSERT_EQUALS(observer.frames()[0].md5, "eff841217448310dee6ade66a198d9d6");
		TS_ASSERT(observer.frames()[0].bounds == Common::Rect(1, 0, 3, 2));
		surface.free();
	}

	void test_coalesces_adjacent_refreshes_but_retains_repeated_transitions() {
		Graphics::Surface surface;
		surface.create(1, 1, Graphics::PixelFormat::createFormatCLUT8());
		surface.fillRect(Common::Rect(1, 1), 255);
		MacVenture::SceneFrameObserver observer;
		TS_ASSERT(observer.record(surface, Common::Rect(1, 1), 0, 0xfffffff0U));
		TS_ASSERT(observer.record(surface, Common::Rect(1, 1), 0, 5));
		TS_ASSERT_EQUALS(observer.frames()[0].firstMillis, 0xfffffff0U);
		TS_ASSERT_EQUALS(observer.frames()[0].lastMillis, 5U);
		TS_ASSERT_EQUALS(observer.frames()[0].refreshes, 2U);
		surface.fillRect(Common::Rect(1, 1), 0);
		TS_ASSERT(observer.record(surface, Common::Rect(1, 1), 0, 10));
		surface.fillRect(Common::Rect(1, 1), 255);
		TS_ASSERT(observer.record(surface, Common::Rect(1, 1), 0, 15));
		TS_ASSERT_EQUALS(observer.frames().size(), 3U);
		TS_ASSERT_EQUALS(observer.frames()[0].md5, observer.frames()[2].md5);
		surface.free();
	}

	void test_rejects_invalid_input_without_creating_frames() {
		MacVenture::SceneFrameObserver observer;
		Graphics::Surface surface;
		TS_ASSERT(!observer.record(surface, Common::Rect(1, 1), 0, 0));
		surface.create(2, 2, Graphics::PixelFormat::createFormatCLUT8());
		TS_ASSERT(!observer.record(surface, Common::Rect(-1, 0, 1, 1), 0, 0));
		TS_ASSERT(!observer.record(surface, Common::Rect(3, 2), 0, 0));
		TS_ASSERT(!observer.record(surface, Common::Rect(), 0, 0));
		TS_ASSERT_EQUALS(observer.rejected(), 4U);
		TS_ASSERT(observer.frames().empty());
		surface.free();
	}

	void test_budget_truncation_is_latched_and_serialized() {
		Graphics::Surface surface;
		surface.create(1, 1, Graphics::PixelFormat::createFormatCLUT8());
		surface.fillRect(Common::Rect(1, 1), 255);
		MacVenture::SceneFrameObserver observer(1);
		TS_ASSERT(observer.record(surface, Common::Rect(1, 1), 0, 10));
		surface.fillRect(Common::Rect(1, 1), 0);
		TS_ASSERT(!observer.record(surface, Common::Rect(1, 1), 0, 20));
		surface.fillRect(Common::Rect(1, 1), 255);
		TS_ASSERT(!observer.record(surface, Common::Rect(1, 1), 0, 30));
		TS_ASSERT(observer.truncated());
		TS_ASSERT_EQUALS(observer.frames()[0].lastMillis, 10U);
		Common::ScopedPtr<Common::JSONValue> result(observer.snapshot());
		TS_ASSERT(result->child("ok")->asBool());
		TS_ASSERT(result->child("truncated")->asBool());
		TS_ASSERT_EQUALS(result->child("frames")->asArray().size(), 1U);
		surface.free();
	}
};
