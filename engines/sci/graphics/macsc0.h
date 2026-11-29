/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SCI_GRAPHICS_MACSC0_H
#define SCI_GRAPHICS_MACSC0_H

#include "common/rect.h"

namespace Sci {

// Early Macintosh cels contain physical pixels. Script queries and actor
// rectangles still use the 320x200 coordinate system.
inline int macSci0CelSize(int pixels) {
	return (pixels * 2 + 2) / 3;
}

inline void macSci0CelRect(int x, int y, int width, int height, int dx, int dy,
						   Common::Rect &rect) {
	int left = (x * 3) >> 1;
	left += dx - (width >> 1);
	int right = left + width + (left < 0 ? 2 : 0);
	int bottom = (y * 3 + 1) / 2 + dy;
	rect.left = (left * 2 + 2) / 3;
	rect.right = (right * 2 + 2) / 3;
	rect.top = ((bottom - height) * 2) / 3;
	rect.bottom = (bottom * 2 + 2) / 3;
}

} // End of namespace Sci
#endif
