/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_AMIGA_BITMAP_H
#define MACVENTURE_AMIGA_BITMAP_H

#include "common/scummsys.h"

namespace MacVenture {

enum AmigaBitmapStyle {
	kAmigaDejaVuBitmap,
	kAmigaUninvitedBitmap,
	kAmigaOccupancyBitmap
};

inline byte amigaBitmapColor(byte nibble) {
	return ((nibble & 1) << 3) | ((nibble & 2) << 1) | ((nibble & 4) >> 1) | ((nibble & 8) >> 3);
}

/** Compose independent color-plane phases into a four-plane destination. */
inline byte amigaBitmapPixel(byte destination, byte image, byte mask, uint imageDepth, uint maskDepth,
							 bool hasImage, bool hasMask, bool selected, bool maskSelection) {
	const byte imagePlanes = (1U << imageDepth) - 1;
	const byte maskPlanes = (1U << maskDepth) - 1;
	image &= imagePlanes;
	if (!hasMask)
		return hasImage ? (destination & ~imagePlanes) | (selected ? image ^ imagePlanes : image) : destination;
	byte result = destination & ~(mask & maskPlanes);
	if (hasImage) {
		if (selected) {
			image ^= imagePlanes;
			if (maskSelection) {
				const byte sharedPlanes = imagePlanes & maskPlanes;
				image = (image & ~sharedPlanes) | (image & mask & sharedPlanes);
			}
		}
		result ^= image;
	}
	return result & 15;
}

} // namespace MacVenture

#endif
