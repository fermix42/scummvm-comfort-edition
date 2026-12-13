/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/about_fragments.h"

class MacVentureAboutFragmentsTestSuite : public CxxTest::TestSuite {
private:
	Common::Array<byte> pixels(bool inverted = false) {
		Common::Array<byte> result;
		for (uint y = 0; y < 8; ++y)
			for (uint x = 0; x < 8; ++x)
				result.push_back((y & 1) ^ (inverted ? 1 : 0));
		return result;
	}

	Common::Array<MacVenture::AboutPolygon> polygons() {
		Common::Array<MacVenture::AboutPolygon> result;
		for (int i = 0; i < 3; ++i) {
			MacVenture::AboutPolygon polygon;
			polygon.bounds = Common::Rect(i * 2, 0, i * 2 + 2, 3);
			polygon.vertices.push_back(Common::Point(i * 2, 0));
			polygon.vertices.push_back(Common::Point(i * 2 + 2, 0));
			polygon.vertices.push_back(Common::Point(i * 2 + 2, 3));
			polygon.vertices.push_back(Common::Point(i * 2, 3));
			polygon.vertices.push_back(Common::Point(i * 2, 0));
			result.push_back(polygon);
		}
		return result;
	}

public:
	void test_initial_activation_order_and_single_start() {
		MacVenture::AboutFragmentScene scene;
		TS_ASSERT(scene.initialize(pixels(), pixels(), pixels(true), 8, 8, polygons(), Common::Rect(8, 5)));
		TS_ASSERT(scene.start(3));
		TS_ASSERT(!scene.start(1));
		TS_ASSERT(scene.pendingIndices().empty());
		TS_ASSERT_EQUALS(scene.activeIndices().size(), 3U);
		for (uint i = 0; i < 3; ++i) {
			TS_ASSERT_EQUALS(scene.activeIndices()[i], i);
			TS_ASSERT_EQUALS(scene.activationOrder()[i], 2 - i);
		}
		TS_ASSERT_EQUALS(scene.frameCount(), 0U);
	}

	void test_masked_composition_and_viewport_clipping() {
		MacVenture::AboutFragmentScene scene;
		TS_ASSERT(scene.initialize(pixels(), pixels(), pixels(true), 8, 8, polygons(), Common::Rect(8, 5)));
		TS_ASSERT(scene.start(1));
		TS_ASSERT(scene.advanceFrame());
		const auto &frame = scene.framePixels();
		TS_ASSERT_EQUALS(frame.size(), 40U);
		for (uint y = 0; y < 5; ++y) {
			for (uint x = 0; x < 8; ++x) {
				const byte expected = x == 4 || x == 5 ? ((y & 1) ^ 1) : (y & 1);
				TS_ASSERT_EQUALS(frame[y * 8 + x], expected);
			}
		}
	}

	void test_replacements_advance_in_the_same_frame() {
		MacVenture::AboutFragmentScene scene;
		TS_ASSERT(scene.initialize(pixels(), pixels(), pixels(true), 8, 8, polygons(), Common::Rect(8, 5)));
		TS_ASSERT(scene.start(1));
		TS_ASSERT(scene.advanceFrame());
		TS_ASSERT(scene.advanceFrame());
		TS_ASSERT(scene.isFinished());
		TS_ASSERT(!scene.advanceFrame());
		TS_ASSERT_EQUALS(scene.frameCount(), 2U);
		TS_ASSERT_EQUALS(scene.motion(2).position.y, 8);
		TS_ASSERT_EQUALS(scene.motion(1).position.y, 6);
		TS_ASSERT_EQUALS(scene.motion(0).position.y, 9);
		TS_ASSERT_EQUALS(scene.framePixels()[0], 0);
		TS_ASSERT_EQUALS(scene.backgroundPixels()[0], 1);
		for (uint i = 0; i < 3; ++i)
			TS_ASSERT_EQUALS(scene.retiredIndices()[i], i);
	}

	void test_invalid_initialization_preserves_live_scene() {
		MacVenture::AboutFragmentScene scene;
		TS_ASSERT(scene.initialize(pixels(), pixels(), pixels(true), 8, 8, polygons(), Common::Rect(8, 5)));
		TS_ASSERT(scene.start(1));
		TS_ASSERT(scene.advanceFrame());
		const Common::Array<byte> frame = scene.framePixels();
		auto bad = pixels();
		bad[0] = 2;
		TS_ASSERT(!scene.initialize(bad, pixels(), pixels(true), 8, 8, polygons(), Common::Rect(8, 5)));
		TS_ASSERT(!scene.initialize(pixels(), pixels(), pixels(true), 8, 8, polygons(), Common::Rect(9, 5)));
		TS_ASSERT(scene.framePixels() == frame);
		TS_ASSERT_EQUALS(scene.frameCount(), 1U);
		TS_ASSERT_EQUALS(scene.activeIndices().size(), 1U);
		TS_ASSERT(scene.advanceFrame());
		TS_ASSERT(scene.isFinished());
	}
};
