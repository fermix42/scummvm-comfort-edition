// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_GEOMETRY_H
#define MACVENTURE_AMIGA_GEOMETRY_H

#include "common/scummsys.h"
#include "common/rect.h"

namespace MacVenture {
struct AmigaObjectBounds {
	int16 left, top, right, bottom;
};

struct AmigaOutlineBounds {
	int32 left, top, right, bottom;
};

/** A draw/erase pair uses the same step in the 63-frame, 1/64 sequence. */
inline int32 amigaOutlineCoordinate(int32 origin, int32 target, uint step) {
	assert(step < 63);
	const int64 scaled = int64(origin) * 64 + (int64(target) - origin) * step;
	int64 result = scaled / 64;
	if (scaled < 0 && scaled % 64)
		--result;
	return int32(result);
}

inline AmigaOutlineBounds amigaOutlineFrame(Common::Point origin, const AmigaOutlineBounds &target, uint step) {
	return {amigaOutlineCoordinate(origin.x, target.left, step), amigaOutlineCoordinate(origin.y, target.top, step),
			amigaOutlineCoordinate(origin.x, target.right, step), amigaOutlineCoordinate(origin.y, target.bottom, step)};
}

inline int16 amigaSignedWord(uint16 word) {
	return int16(word >= 0x8000 ? int32(word) - 0x10000 : word);
}

/** Window-local query endpoints remain unexpanded and may cross the viewport. */
inline Common::Rect amigaSelectionQuery(Common::Point start, Common::Point end, Common::Point window, Common::Point scroll) {
	Common::Rect bounds(MIN(start.x, end.x), MIN(start.y, end.y), MAX(start.x, end.x), MAX(start.y, end.y));
	bounds.translate(int(scroll.x) - window.x, int(scroll.y) - window.y);
	return bounds;
}

inline bool amigaMoveLeadingCoordinates(int16 left, int16 top, Common::Point delta) {
	const int16 x = amigaSignedWord(uint16(uint16(left) + uint16(delta.x)));
	const int16 y = amigaSignedWord(uint16(uint16(top) + uint16(delta.y)));
	return x <= 157 && y <= 99;
}

/** The horizontal signed difference participates in the full packed addition. */
inline uint32 amigaPackedDimensions(int16 left, int16 top, int16 right, int16 bottom) {
	const uint32 horizontal = uint32(int32(right) - left);
	const uint32 vertical = uint32(int32(bottom) - top);
	return horizontal + (vertical << 16);
}
} // namespace MacVenture
#endif
