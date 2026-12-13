/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_MONOCHROME_H
#define MACVENTURE_MONOCHROME_H

#include "graphics/managed_surface.h"

namespace MacVenture {

/** Exchange monochrome palette indices without altering other entries.
 * The caller remains responsible for invalidating its window after success.
 */
inline bool invertMonochromePixels(Graphics::ManagedSurface &surface, byte black, byte white) {
	if (surface.format.bytesPerPixel != 1 || !surface.getPixels() || black == white ||
		surface.w <= 0 || surface.h <= 0 || surface.w > 2048 || surface.h > 2048)
		return false;
	for (int y = 0; y < surface.h; ++y) {
		byte *row = static_cast<byte *>(surface.getBasePtr(0, y));
		for (int x = 0; x < surface.w; ++x) {
			if (row[x] == black)
				row[x] = white;
			else if (row[x] == white)
				row[x] = black;
		}
	}
	return true;
}

} // namespace MacVenture

#endif
