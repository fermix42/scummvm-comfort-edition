// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_FONT_H
#define MACVENTURE_AMIGA_FONT_H

#include "common/stream.h"

namespace MacVenture {
/** Validate the fixed eight-row disk fonts before the shared font reader uses offsets. */
inline bool validAmigaFont(Common::SeekableReadStream &stream, uint width) {
	if (stream.size() < 142 || stream.size() > 1024 * 1024 || !stream.seek(110))
		return false;
	const uint height = stream.readUint16BE();
	stream.readByte();
	const byte flags = stream.readByte();
	const uint cellWidth = stream.readUint16BE();
	const uint baseline = stream.readUint16BE();
	stream.readUint16BE();
	stream.readUint16BE();
	const uint first = stream.readByte(), last = stream.readByte();
	const uint32 bitmap = stream.readUint32BE();
	const uint modulo = stream.readUint16BE();
	const uint32 locations = stream.readUint32BE();
	const uint32 spacing = stream.readUint32BE(), kerning = stream.readUint32BE();
	const uint64 bytes = stream.size() - 32;
	if (height != 8 || cellWidth != width || baseline >= height || first != 32 || last != 255 ||
		(flags & 0x20) || spacing || kerning || !modulo || bitmap < 110 || locations < 110 ||
		uint64(bitmap) + uint64(modulo) * height > bytes || uint64(locations) + 225 * 4 > bytes)
		return false;
	if (!stream.seek(32 + locations))
		return false;
	for (uint i = 0; i < 225; ++i) {
		const uint offset = stream.readUint16BE(), length = stream.readUint16BE();
		if (length > 16 || offset + length > modulo * 8)
			return false;
	}
	return !stream.err() && stream.seek(0);
}
} // namespace MacVenture
#endif
