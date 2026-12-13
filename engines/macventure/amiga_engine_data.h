// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_ENGINE_DATA_H
#define MACVENTURE_AMIGA_ENGINE_DATA_H

#include "common/archive.h"
#include "common/crc.h"
#include "common/memstream.h"
#include "common/ptr.h"
#include "common/str.h"
#include "macventure/amiga_pointer.h"

namespace MacVenture {

/** CE-authored Amiga assets, owned independently of archive streams. */
struct AmigaEngineData {
	Common::Array<byte> font;
	AmigaPointer pointer;

	bool load(Common::Archive &archive, Common::String &failure) {
		Common::Array<byte> version, fontData, pointerData;
		AmigaPointer normal;
		if (!readMember(archive, "amiga/version", 2, 0x6751fc53, version, failure) ||
			!readMember(archive, "amiga/classic-topaz8.font", 2732, 0x68f96cbb, fontData, failure) ||
			!readMember(archive, "amiga/normal-pointer.mvcp", 200, 0xed06d1a8, pointerData, failure))
			return false;
		Common::MemoryReadStream stream(pointerData.data(), pointerData.size());
		if (!readAmigaPointer(stream, normal)) {
			failure = "Invalid Amiga pointer in macventure.dat. Replace macventure.dat with the file supplied with this CE build.";
			return false;
		}
		font = fontData;
		pointer = normal;
		return true;
	}

private:
	// Versioned, exact payload checks also bound every shared font-reader offset.
	static bool readMember(Common::Archive &archive, const char *name, uint32 size, uint32 crc,
						   Common::Array<byte> &bytes, Common::String &failure) {
		Common::ScopedPtr<Common::SeekableReadStream> stream(archive.createReadStreamForMember(Common::Path(name)));
		if (stream && stream->size() == size) {
			bytes.resize(size);
			if (stream->read(bytes.data(), size) == size && !stream->err() &&
				Common::CRC32().crcFast(bytes.data(), size) == crc)
				return true;
		}
		failure = Common::String::format("Missing, outdated or invalid Amiga engine data '%s' in macventure.dat. Replace macventure.dat with the file supplied with this CE build.", name);
		return false;
	}
};

} // namespace MacVenture
#endif
