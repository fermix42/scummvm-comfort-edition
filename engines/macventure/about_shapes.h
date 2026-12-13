/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_ABOUT_SHAPES_H
#define MACVENTURE_ABOUT_SHAPES_H

#include "common/algorithm.h"
#include "common/array.h"
#include "common/endian.h"
#include "common/rect.h"

namespace MacVenture {

struct AboutLine {
	Common::Point first;
	Common::Point second;
};

struct AboutPolygon {
	Common::Array<Common::Point> vertices;
	Common::Rect bounds;
};

/** Decode line groups as zero-based indices; repeated drawing is preserved. */
inline bool decodeAboutLineGroups(const Common::Array<byte> &data, uint lineCount,
								  Common::Array<Common::Array<uint16>> &output) {
	if (data.size() < 2 || !lineCount || lineCount > 1024)
		return false;
	const uint count = READ_BE_UINT16(data.data());
	if (!count || count > 128)
		return false;
	uint32 position = 2;
	Common::Array<Common::Array<uint16>> decoded;
	for (uint group = 0; group < count; ++group) {
		if (position > data.size() || data.size() - position < 2)
			return false;
		const uint edgeCount = READ_BE_UINT16(data.data() + position);
		position += 2;
		if (!edgeCount || edgeCount > 128 || data.size() - position < edgeCount * 2)
			return false;
		Common::Array<uint16> indices;
		for (uint edge = 0; edge < edgeCount; ++edge) {
			const uint16 index = READ_BE_UINT16(data.data() + position);
			position += 2;
			if (!index || index > lineCount)
				return false;
			indices.push_back(index - 1);
		}
		decoded.push_back(indices);
	}
	if (position != data.size())
		return false;
	output.swap(decoded);
	return true;
}

/** Decode a bounded line table, preserving the caller's output on failure. */
inline bool decodeAboutLines(const Common::Array<byte> &data, Common::Array<AboutLine> &output) {
	if (data.size() < 2)
		return false;
	const uint count = READ_BE_UINT16(data.data());
	if (!count || count > 1024 || data.size() != 2 + count * 8)
		return false;
	Common::Array<AboutLine> decoded;
	for (uint i = 0; i < count; ++i) {
		const byte *entry = data.data() + 2 + i * 8;
		AboutLine line;
		line.first = Common::Point(int16(READ_BE_UINT16(entry)), int16(READ_BE_UINT16(entry + 2)));
		line.second = Common::Point(int16(READ_BE_UINT16(entry + 4)), int16(READ_BE_UINT16(entry + 6)));
		if (line.first == line.second)
			return false;
		decoded.push_back(line);
	}
	output.swap(decoded);
	return true;
}

/** Build closed polygons from one-based line indices in resource order.
 * Lines may be reversed or unordered. The first matching unused line extends
 * the chain. Bounds use edge coordinates, without adding a pixel to the right
 * or bottom. Counts and dimensions are limited before allocating raster masks.
 */
inline bool decodeAboutPolygons(const Common::Array<byte> &data, const Common::Array<AboutLine> &lines,
								Common::Array<AboutPolygon> &output) {
	Common::Array<Common::Array<uint16>> groups;
	if (!decodeAboutLineGroups(data, lines.size(), groups))
		return false;
	Common::Array<AboutPolygon> decoded;
	for (const auto &indices : groups) {
		const uint edgeCount = indices.size();
		if (edgeCount < 3)
			return false;
		Common::Array<byte> used;
		for (uint edge = 0; edge < edgeCount; ++edge) {
			for (uint previous = 0; previous < edge; ++previous) {
				if (indices[previous] == indices[edge])
					return false;
			}
			used.push_back(0);
		}
		AboutPolygon polygon;
		const AboutLine &first = lines[indices[0]];
		polygon.vertices.push_back(first.first);
		polygon.vertices.push_back(first.second);
		used[0] = 1;
		for (uint edge = 1; edge < edgeCount; ++edge) {
			if (polygon.vertices.back() == polygon.vertices.front())
				return false;
			bool found = false;
			for (uint candidate = 1; candidate < edgeCount; ++candidate) {
				if (used[candidate])
					continue;
				const AboutLine &line = lines[indices[candidate]];
				if (line.first == polygon.vertices.back())
					polygon.vertices.push_back(line.second);
				else if (line.second == polygon.vertices.back())
					polygon.vertices.push_back(line.first);
				else
					continue;
				used[candidate] = 1;
				found = true;
				break;
			}
			if (!found)
				return false;
		}
		if (polygon.vertices.back() != polygon.vertices.front())
			return false;
		int left = first.first.x;
		int right = left;
		int top = first.first.y;
		int bottom = top;
		for (const Common::Point &point : polygon.vertices) {
			left = MIN(left, int(point.x));
			right = MAX(right, int(point.x));
			top = MIN(top, int(point.y));
			bottom = MAX(bottom, int(point.y));
		}
		if (right <= left || bottom <= top || right - left > 2048 || bottom - top > 2048)
			return false;
		polygon.bounds = Common::Rect(left, top, right, bottom);
		decoded.push_back(polygon);
	}
	output.swap(decoded);
	return true;
}

/** Rasterize a square one-pixel pen, clipped to a rectangle of at most 1024x1024.
 * Fixed-step spans include both endpoints and preserve direction-independent
 * coverage. Output points are unique and ordered by row, then column. Invalid
 * clipping bounds leave output unchanged; complete clipping succeeds empty.
 */
inline bool rasterizeAboutLine(const AboutLine &line, const Common::Rect &clip,
							   Common::Array<Common::Point> &output) {
	if (clip.isEmpty() || clip.width() > 1024 || clip.height() > 1024)
		return false;
	Common::Point first = line.first;
	Common::Point second = line.second;
	if (first.y > second.y)
		SWAP(first, second);
	const int minimumX = MAX<int>(clip.left, MIN(first.x, second.x));
	const int maximumX = MIN<int>(clip.right, MAX(first.x, second.x) + 1);
	const int firstRow = MAX<int>(clip.top, first.y);
	const int lastRow = MIN<int>(clip.bottom, int(second.y) + 1);
	Common::Array<Common::Point> pixels;
	if (minimumX >= maximumX || firstRow >= lastRow) {
		output.swap(pixels);
		return true;
	}
	if (first.y == second.y) {
		for (int x = minimumX; x < maximumX; ++x)
			pixels.push_back(Common::Point(x, first.y));
		output.swap(pixels);
		return true;
	}
	const int64 step = int64(second.x - first.x) * 65536 / (second.y - first.y);
	const int64 halfStep = step < 0 ? -((-step + 1) / 2) : step / 2;
	int64 left = int64(first.x) * 65536 + 32768 + halfStep;
	int64 right = left + 65536;
	if (step >= 0) {
		left -= step;
		if (step < 65536)
			left += step;
		else
			right -= 65536;
	} else {
		right -= step;
		if (step >= -65536)
			right += step;
		else
			left += 65536;
	}
	left += int64(firstRow - first.y) * step;
	right += int64(firstRow - first.y) * step;
	for (int y = firstRow; y < lastRow; ++y) {
		const int begin = left < 0 ? -int((-left + 65535) / 65536) : int(left / 65536);
		const int end = right < 0 ? -int((-right + 65535) / 65536) : int(right / 65536);
		for (int x = MAX(minimumX, begin); x < MIN(maximumX, end); ++x)
			pixels.push_back(Common::Point(x, y));
		left += step;
		right += step;
	}
	output.swap(pixels);
	return true;
}

/** Rasterize a polygon to a bounded row-major mask, with one for covered pixels.
 * Edge positions use signed 16.16 arithmetic. Division truncates toward zero;
 * half steps and pixel conversion round down, including negative values.
 * The output is replaced only after a complete successful conversion.
 */
inline bool rasterizeAboutPolygon(const AboutPolygon &polygon, Common::Array<byte> &output) {
	const int width = polygon.bounds.width();
	const int height = polygon.bounds.height();
	if (width <= 0 || height <= 0 || width > 2048 || height > 2048 ||
		polygon.vertices.size() < 4 || polygon.vertices.size() > 129 ||
		polygon.vertices.front() != polygon.vertices.back())
		return false;
	int left = polygon.vertices.front().x;
	int right = left;
	int top = polygon.vertices.front().y;
	int bottom = top;
	for (const Common::Point &point : polygon.vertices) {
		left = MIN(left, int(point.x));
		right = MAX(right, int(point.x));
		top = MIN(top, int(point.y));
		bottom = MAX(bottom, int(point.y));
	}
	if (left != polygon.bounds.left || right != polygon.bounds.right ||
		top != polygon.bounds.top || bottom != polygon.bounds.bottom)
		return false;
	struct Edge {
		int top;
		int bottom;
		int64 start;
		int64 step;
	};
	Common::Array<Edge> edges;
	for (uint i = 1; i < polygon.vertices.size(); ++i) {
		const Common::Point &first = polygon.vertices[i - 1];
		const Common::Point &second = polygon.vertices[i];
		if (first == second)
			return false;
		if (first.y == second.y)
			continue;
		const Common::Point &upper = first.y < second.y ? first : second;
		const Common::Point &lower = first.y < second.y ? second : first;
		const int64 step = int64(lower.x - upper.x) * 65536 / (lower.y - upper.y);
		const int64 halfStep = step < 0 ? -((-step + 1) / 2) : step / 2;
		int64 start = int64(upper.x - left) * 65536 + 32768 + halfStep;
		if (step >= 0 && step < 65536)
			start += step;
		else if (step < -65536)
			start += 65536;
		Edge edge = {upper.y - top, lower.y - top, start, step};
		edges.push_back(edge);
	}
	Common::Array<byte> mask;
	mask.resize(uint32(width) * height);
	memset(mask.data(), 0, mask.size());
	for (int y = 0; y < height; ++y) {
		Common::Array<int> crossings;
		for (const Edge &edge : edges) {
			if (y < edge.top || y >= edge.bottom)
				continue;
			const int64 position = edge.start + (y - edge.top) * edge.step;
			const int x = position < 0 ? -int((-position + 65535) / 65536) : int(position / 65536);
			crossings.push_back(x);
		}
		if (crossings.size() & 1)
			return false;
		Common::sort(crossings.begin(), crossings.end());
		for (uint i = 0; i < crossings.size(); i += 2) {
			const int begin = MAX(0, crossings[i]);
			const int end = MIN(width, crossings[i + 1]);
			for (int x = begin; x < end; ++x)
				mask[y * width + x] = 1;
		}
	}
	output.swap(mask);
	return true;
}

} // End of namespace MacVenture

#endif
