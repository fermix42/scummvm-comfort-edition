// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "common/memstream.h"
#include "macventure/amiga_pointer.h"

class AmigaPointerTestSuite : public CxxTest::TestSuite {
	Common::Array<byte> sample() {
		Common::MemoryWriteStreamDynamic stream(DisposeAfterUse::YES);
		stream.writeUint32BE(MKTAG('M', 'V', 'C', 'P'));
		for (uint i = 0; i < 4; ++i)
			stream.writeUint16BE(i < 2 ? 2 : 1);
		for (uint i = 0; i < 12; ++i)
			stream.writeByte(i * 16);
		for (uint i = 0; i < 4; ++i)
			stream.writeByte(i);
		Common::Array<byte> bytes;
		bytes.resize(stream.size());
		memcpy(bytes.data(), stream.getData(), stream.size());
		return bytes;
	}

public:
	void test_pointer_pixels_palette_and_hotspot() {
		const Common::Array<byte> bytes = sample();
		Common::MemoryReadStream input(bytes.data(), bytes.size());
		MacVenture::AmigaPointer pointer;
		TS_ASSERT(MacVenture::readAmigaPointer(input, pointer));
		TS_ASSERT_EQUALS(pointer.width, 2);
		TS_ASSERT_EQUALS(pointer.height, 2);
		TS_ASSERT_EQUALS(pointer.hotspotX, 1);
		TS_ASSERT_EQUALS(pointer.hotspotY, 1);
		TS_ASSERT_EQUALS(pointer.palette.size(), 12U);
		TS_ASSERT_EQUALS(pointer.pixels[3], 3);
	}
	void test_truncation_bad_hotspot_and_bad_pen_do_not_publish() {
		Common::Array<byte> bytes = sample();
		MacVenture::AmigaPointer pointer;
		pointer.width = 9;
		for (uint length = 0; length < bytes.size(); ++length) {
			Common::MemoryReadStream input(bytes.data(), length);
			TS_ASSERT(!MacVenture::readAmigaPointer(input, pointer));
			TS_ASSERT_EQUALS(pointer.width, 9);
		}
		bytes[9] = 2;
		Common::MemoryReadStream hotspot(bytes.data(), bytes.size());
		TS_ASSERT(!MacVenture::readAmigaPointer(hotspot, pointer));
		bytes = sample();
		bytes[27] = 4;
		Common::MemoryReadStream pixel(bytes.data(), bytes.size());
		TS_ASSERT(!MacVenture::readAmigaPointer(pixel, pointer));
		TS_ASSERT_EQUALS(pointer.width, 9);
	}
};
