// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_POINTER_H
#define MACVENTURE_AMIGA_POINTER_H

#include "common/array.h"
#include "common/stream.h"

namespace MacVenture {
struct AmigaPointer {
	uint16 width = 0, height = 0, hotspotX = 0, hotspotY = 0;
	Common::Array<byte> palette, pixels;
};

// Independently drawn 16-by-11 classic system arrow, indexed by semantic pens.
inline AmigaPointer makeAmigaNormalPointer() {
	static const char *const rows[] = {
		"BBBBBB..........",
		"BpppppB.........",
		"BRRRRpB.........",
		"BRRRpB..........",
		"BRRRRpB.........",
		"BRRBRRpB........",
		".BB.BRRpB.......",
		".....BRRpB......",
		"......BRRpB.....",
		".......BRB......",
		"........B......."};
	AmigaPointer pointer;
	pointer.width = 16;
	pointer.height = 11;
	const byte palette[] = {0, 0, 0, 238, 17, 17, 0, 0, 0, 255, 204, 170};
	pointer.palette.assign(palette, palette + sizeof(palette));
	for (const char *row : rows) {
		for (uint x = 0; x < pointer.width; ++x)
			pointer.pixels.push_back(row[x] == 'R' ? 1 : row[x] == 'B' ? 2
													 : row[x] == 'p'   ? 3
																	   : 0);
	}
	return pointer;
}

inline bool readAmigaPointer(Common::SeekableReadStream &stream, AmigaPointer &output) {
	if (stream.size() < 24 || stream.size() > 1048 || !stream.seek(0) || stream.readUint32BE() != MKTAG('M', 'V', 'C', 'P'))
		return false;
	AmigaPointer candidate;
	candidate.width = stream.readUint16BE();
	candidate.height = stream.readUint16BE();
	candidate.hotspotX = stream.readUint16BE();
	candidate.hotspotY = stream.readUint16BE();
	if (!candidate.width || candidate.width > 32 || !candidate.height || candidate.height > 32 ||
		candidate.hotspotX >= candidate.width || candidate.hotspotY >= candidate.height ||
		stream.size() != 24 + candidate.width * candidate.height)
		return false;
	candidate.palette.resize(12);
	candidate.pixels.resize(candidate.width * candidate.height);
	if (stream.read(candidate.palette.data(), candidate.palette.size()) != candidate.palette.size() ||
		stream.read(candidate.pixels.data(), candidate.pixels.size()) != candidate.pixels.size())
		return false;
	for (byte pixel : candidate.pixels) {
		if (pixel > 3)
			return false;
	}
	if (stream.err())
		return false;
	output = candidate;
	return true;
}
} // namespace MacVenture
#endif
