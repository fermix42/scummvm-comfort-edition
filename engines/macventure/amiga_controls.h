// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_CONTROLS_H
#define MACVENTURE_AMIGA_CONTROLS_H

#include "common/stream.h"

namespace MacVenture {

/** Validate owner-provided control artwork before allocating or drawing it. */
inline bool validAmigaCommandArt(Common::SeekableReadStream &stream) {
	if (!stream.seek(0) || stream.readUint32BE() != MKTAG('M', 'V', 'C', 'C'))
		return false;
	static const uint widths[] = {39, 24, 27, 28, 40, 17, 19, 42};
	for (uint i = 0; i < ARRAYSIZE(widths); ++i) {
		const uint width = stream.readUint16BE();
		const uint height = stream.readUint16BE();
		if (width != widths[i] || height != (i < 4 ? 14U : 13U))
			return false;
		for (uint pixel = 0; pixel < width * height; ++pixel) {
			const byte pen = stream.readByte();
			if (pen != 1 && pen != 5)
				return false;
		}
	}
	return !stream.err() && stream.pos() == stream.size() && stream.seek(0);
}

} // namespace MacVenture
#endif
