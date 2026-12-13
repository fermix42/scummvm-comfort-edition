/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/about_shapes.h"

class MacVentureAboutShapesTestSuite : public CxxTest::TestSuite {
private:
	Common::Array<byte> words(const uint16 *values, uint count) {
		Common::Array<byte> data;
		data.resize(count * 2);
		for (uint i = 0; i < count; ++i)
			WRITE_BE_UINT16(data.data() + i * 2, values[i]);
		return data;
	}

	Common::Array<MacVenture::AboutLine> rectangle() {
		const uint16 values[] = {4, 3, 2, 13, 2, 13, 12, 13, 2, 3, 12, 3, 2, 13, 12, 3, 12};
		Common::Array<MacVenture::AboutLine> lines;
		TS_ASSERT(MacVenture::decodeAboutLines(words(values, ARRAYSIZE(values)), lines));
		return lines;
	}

public:
	void test_line_spans_cover_shallow_positive_and_negative_slopes() {
		const MacVenture::AboutLine positive = {Common::Point(0, 0), Common::Point(6, 2)};
		const Common::Point expected[] = {{0, 0}, {1, 0}, {2, 1}, {3, 1}, {4, 1}, {5, 2}, {6, 2}};
		Common::Array<Common::Point> pixels;
		TS_ASSERT(MacVenture::rasterizeAboutLine(positive, Common::Rect(8, 4), pixels));
		TS_ASSERT_EQUALS(pixels.size(), ARRAYSIZE(expected));
		for (uint i = 0; i < pixels.size(); ++i)
			TS_ASSERT(pixels[i] == expected[i]);
		const MacVenture::AboutLine negative = {Common::Point(6, 0), Common::Point(0, 2)};
		const Common::Point negativeExpected[] = {{6, 0}, {3, 1}, {4, 1}, {5, 1}, {0, 2}, {1, 2}, {2, 2}};
		TS_ASSERT(MacVenture::rasterizeAboutLine(negative, Common::Rect(8, 4), pixels));
		TS_ASSERT_EQUALS(pixels.size(), ARRAYSIZE(negativeExpected));
		for (uint i = 0; i < pixels.size(); ++i)
			TS_ASSERT(pixels[i] == negativeExpected[i]);
	}

	void test_line_clipping_matches_full_signed_raster_and_reverse() {
		const Common::Point ends[] = {{9, 3}, {3, 9}, {-3, 9}, {-9, 3}, {-9, -3}, {-3, -9}, {3, -9}, {9, -3}};
		const Common::Rect full(-16, -16, 16, 16);
		const Common::Rect clip(-2, -2, 5, 5);
		for (const Common::Point &end : ends) {
			MacVenture::AboutLine line = {Common::Point(0, 0), end};
			Common::Array<Common::Point> pixels, clipped, expected, reversed;
			TS_ASSERT(MacVenture::rasterizeAboutLine(line, full, pixels));
			for (const Common::Point &point : pixels) {
				if (clip.contains(point))
					expected.push_back(point);
			}
			TS_ASSERT(MacVenture::rasterizeAboutLine(line, clip, clipped));
			TS_ASSERT(clipped == expected);
			SWAP(line.first, line.second);
			TS_ASSERT(MacVenture::rasterizeAboutLine(line, full, reversed));
			TS_ASSERT(reversed == pixels);
		}
	}

	void test_line_axes_endpoint_and_complete_clipping() {
		Common::Array<Common::Point> pixels;
		MacVenture::AboutLine line = {Common::Point(5, 2), Common::Point(-2, 2)};
		TS_ASSERT(MacVenture::rasterizeAboutLine(line, Common::Rect(4, 4), pixels));
		TS_ASSERT_EQUALS(pixels.size(), 4U);
		for (uint i = 0; i < pixels.size(); ++i)
			TS_ASSERT(pixels[i] == Common::Point(i, 2));
		line.first = Common::Point(2, -2);
		line.second = Common::Point(2, 5);
		TS_ASSERT(MacVenture::rasterizeAboutLine(line, Common::Rect(4, 4), pixels));
		TS_ASSERT_EQUALS(pixels.size(), 4U);
		for (uint i = 0; i < pixels.size(); ++i)
			TS_ASSERT(pixels[i] == Common::Point(2, i));
		line.first = line.second = Common::Point(3, 3);
		TS_ASSERT(MacVenture::rasterizeAboutLine(line, Common::Rect(4, 4), pixels));
		TS_ASSERT_EQUALS(pixels.size(), 1U);
		line.first = line.second = Common::Point(4, 4);
		TS_ASSERT(MacVenture::rasterizeAboutLine(line, Common::Rect(4, 4), pixels));
		TS_ASSERT(pixels.empty());
	}

	void test_line_invalid_clip_is_atomic_and_extreme_coordinates_are_bounded() {
		Common::Array<Common::Point> pixels;
		pixels.push_back(Common::Point(7, 8));
		const MacVenture::AboutLine line = {Common::Point(-32768, -32768), Common::Point(32767, 32767)};
		TS_ASSERT(!MacVenture::rasterizeAboutLine(line, Common::Rect(), pixels));
		TS_ASSERT(!MacVenture::rasterizeAboutLine(line, Common::Rect(1025, 10), pixels));
		TS_ASSERT_EQUALS(pixels.size(), 1U);
		TS_ASSERT(pixels[0] == Common::Point(7, 8));
		TS_ASSERT(MacVenture::rasterizeAboutLine(line, Common::Rect(8, 8), pixels));
		TS_ASSERT_EQUALS(pixels.size(), 8U);
		for (uint i = 0; i < pixels.size(); ++i)
			TS_ASSERT(pixels[i] == Common::Point(i, i));
	}

	void test_rectangular_mask_and_reversed_vertices() {
		const uint16 indices[] = {1, 4, 1, 2, 3, 4};
		Common::Array<MacVenture::AboutPolygon> polygons;
		TS_ASSERT(MacVenture::decodeAboutPolygons(words(indices, ARRAYSIZE(indices)), rectangle(), polygons));
		Common::Array<byte> mask;
		TS_ASSERT(MacVenture::rasterizeAboutPolygon(polygons[0], mask));
		TS_ASSERT_EQUALS(mask.size(), 100U);
		for (byte pixel : mask)
			TS_ASSERT_EQUALS(pixel, 1);
		Common::reverse(polygons[0].vertices.begin(), polygons[0].vertices.end());
		Common::Array<byte> reversed;
		TS_ASSERT(MacVenture::rasterizeAboutPolygon(polygons[0], reversed));
		TS_ASSERT(mask == reversed);
	}

	void test_fixed_step_octants_and_signed_translation() {
		MacVenture::AboutPolygon polygon;
		polygon.vertices.push_back(Common::Point(0, 0));
		polygon.vertices.push_back(Common::Point(6, 0));
		polygon.vertices.push_back(Common::Point(0, 4));
		polygon.vertices.push_back(Common::Point(0, 0));
		polygon.bounds = Common::Rect(6, 4);
		Common::Array<byte> mask;
		TS_ASSERT(MacVenture::rasterizeAboutPolygon(polygon, mask));
		const uint widths[] = {6, 5, 3, 2};
		for (uint y = 0; y < 4; ++y)
			for (uint x = 0; x < 6; ++x)
				TS_ASSERT_EQUALS(mask[y * 6 + x], x < widths[y] ? 1 : 0);
		for (auto &point : polygon.vertices) {
			point.x -= 20;
			point.y -= 10;
		}
		polygon.bounds.translate(-20, -10);
		Common::Array<byte> translated;
		TS_ASSERT(MacVenture::rasterizeAboutPolygon(polygon, translated));
		TS_ASSERT(mask == translated);
	}

	void test_positive_fractional_step_keeps_truncation() {
		MacVenture::AboutPolygon polygon;
		polygon.vertices.push_back(Common::Point(0, 0));
		polygon.vertices.push_back(Common::Point(3, 5));
		polygon.vertices.push_back(Common::Point(0, 5));
		polygon.vertices.push_back(Common::Point(0, 0));
		polygon.bounds = Common::Rect(3, 5);
		Common::Array<byte> mask;
		TS_ASSERT(MacVenture::rasterizeAboutPolygon(polygon, mask));
		const uint widths[] = {1, 1, 2, 3, 3};
		for (uint y = 0; y < 5; ++y)
			for (uint x = 0; x < 3; ++x)
				TS_ASSERT_EQUALS(mask[y * 3 + x], x < widths[y] ? 1 : 0);
	}

	void test_invalid_raster_input_preserves_output() {
		MacVenture::AboutPolygon polygon;
		polygon.bounds = Common::Rect(10, 10);
		Common::Array<byte> mask;
		mask.push_back(42);
		TS_ASSERT(!MacVenture::rasterizeAboutPolygon(polygon, mask));
		polygon.vertices.push_back(Common::Point(0, 0));
		polygon.vertices.push_back(Common::Point(2049, 0));
		polygon.vertices.push_back(Common::Point(0, 1));
		polygon.vertices.push_back(Common::Point(0, 0));
		polygon.bounds = Common::Rect(2049, 1);
		TS_ASSERT(!MacVenture::rasterizeAboutPolygon(polygon, mask));
		TS_ASSERT_EQUALS(mask.size(), 1U);
		TS_ASSERT_EQUALS(mask[0], 42);
	}

	void test_open_line_groups_and_repeated_strokes() {
		const uint16 values[] = {2, 3, 1, 2, 1, 1, 4};
		Common::Array<Common::Array<uint16>> groups;
		TS_ASSERT(MacVenture::decodeAboutLineGroups(words(values, ARRAYSIZE(values)), 4, groups));
		TS_ASSERT_EQUALS(groups.size(), 2U);
		TS_ASSERT_EQUALS(groups[0].size(), 3U);
		TS_ASSERT_EQUALS(groups[0][0], 0U);
		TS_ASSERT_EQUALS(groups[0][2], 0U);
		TS_ASSERT_EQUALS(groups[1][0], 3U);
		auto data = words(values, ARRAYSIZE(values));
		data.pop_back();
		TS_ASSERT(!MacVenture::decodeAboutLineGroups(data, 4, groups));
		TS_ASSERT_EQUALS(groups.size(), 2U);
	}

	void test_unordered_and_reversed_lines_form_closed_chain() {
		auto lines = rectangle();
		const uint16 indices[] = {1, 4, 1, 2, 3, 4};
		Common::Array<MacVenture::AboutPolygon> polygons;
		TS_ASSERT(MacVenture::decodeAboutPolygons(words(indices, ARRAYSIZE(indices)), lines, polygons));
		TS_ASSERT_EQUALS(polygons.size(), 1U);
		TS_ASSERT_EQUALS(polygons[0].vertices.size(), 5U);
		TS_ASSERT(polygons[0].vertices.front() == Common::Point(3, 2));
		TS_ASSERT(polygons[0].vertices.back() == Common::Point(3, 2));
		TS_ASSERT(polygons[0].bounds == Common::Rect(3, 2, 13, 12));
	}

	void test_bad_line_payload_does_not_replace_output() {
		auto lines = rectangle();
		const uint16 truncated[] = {2, 0, 0, 1, 1};
		TS_ASSERT(!MacVenture::decodeAboutLines(words(truncated, ARRAYSIZE(truncated)), lines));
		TS_ASSERT_EQUALS(lines.size(), 4U);
		const uint16 emptyLine[] = {1, 1, 2, 1, 2};
		TS_ASSERT(!MacVenture::decodeAboutLines(words(emptyLine, ARRAYSIZE(emptyLine)), lines));
		TS_ASSERT_EQUALS(lines.size(), 4U);
	}

	void test_duplicate_and_out_of_range_indices_are_rejected() {
		auto lines = rectangle();
		const uint16 duplicate[] = {1, 4, 1, 2, 3, 1};
		const uint16 outside[] = {1, 4, 1, 2, 3, 5};
		Common::Array<MacVenture::AboutPolygon> polygons;
		TS_ASSERT(!MacVenture::decodeAboutPolygons(words(duplicate, ARRAYSIZE(duplicate)), lines, polygons));
		TS_ASSERT(!MacVenture::decodeAboutPolygons(words(outside, ARRAYSIZE(outside)), lines, polygons));
		TS_ASSERT(polygons.empty());
	}

	void test_open_chain_and_trailing_data_preserve_output() {
		auto lines = rectangle();
		const uint16 valid[] = {1, 4, 1, 2, 3, 4};
		Common::Array<MacVenture::AboutPolygon> polygons;
		TS_ASSERT(MacVenture::decodeAboutPolygons(words(valid, ARRAYSIZE(valid)), lines, polygons));
		lines[3].second = Common::Point(4, 12);
		TS_ASSERT(!MacVenture::decodeAboutPolygons(words(valid, ARRAYSIZE(valid)), lines, polygons));
		TS_ASSERT_EQUALS(polygons.size(), 1U);
		auto data = words(valid, ARRAYSIZE(valid));
		data.push_back(0);
		TS_ASSERT(!MacVenture::decodeAboutPolygons(data, rectangle(), polygons));
		TS_ASSERT_EQUALS(polygons.size(), 1U);
	}

	void test_signed_coordinates_and_expansion_limit() {
		auto lines = rectangle();
		for (auto &line : lines) {
			line.first.x -= 20;
			line.second.x -= 20;
		}
		const uint16 valid[] = {1, 4, 1, 2, 3, 4};
		Common::Array<MacVenture::AboutPolygon> polygons;
		TS_ASSERT(MacVenture::decodeAboutPolygons(words(valid, ARRAYSIZE(valid)), lines, polygons));
		TS_ASSERT(polygons[0].bounds == Common::Rect(-17, 2, -7, 12));
		for (auto &line : lines) {
			if (line.first.x == -7)
				line.first.x = 3000;
			if (line.second.x == -7)
				line.second.x = 3000;
		}
		TS_ASSERT(!MacVenture::decodeAboutPolygons(words(valid, ARRAYSIZE(valid)), lines, polygons));
		TS_ASSERT(polygons[0].bounds == Common::Rect(-17, 2, -7, 12));
	}
};
