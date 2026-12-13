// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "common/memstream.h"
#include "macventure/amiga_controls.h"

class AmigaControlsTestSuite : public CxxTest::TestSuite {
	Common::Array<byte> sample() {
		Common::MemoryWriteStreamDynamic stream(DisposeAfterUse::YES);
		stream.writeUint32BE(MKTAG('M', 'V', 'C', 'C'));
		const uint widths[] = {39, 24, 27, 28, 40, 17, 19, 42};
		for (uint i = 0; i < ARRAYSIZE(widths); ++i) {
			const uint height = i < 4 ? 14 : 13;
			stream.writeUint16BE(widths[i]);
			stream.writeUint16BE(height);
			for (uint pixel = 0; pixel < widths[i] * height; ++pixel)
				stream.writeByte(pixel % 2 ? 1 : 5);
		}
		Common::Array<byte> bytes;
		bytes.resize(stream.size());
		memcpy(bytes.data(), stream.getData(), stream.size());
		return bytes;
	}

public:
	void test_complete_controls_rewind_for_decoder() {
		const Common::Array<byte> bytes = sample();
		Common::MemoryReadStream input(bytes.data(), bytes.size());
		TS_ASSERT(MacVenture::validAmigaCommandArt(input));
		TS_ASSERT_EQUALS(input.pos(), 0);
	}
	void test_truncated_controls_are_rejected() {
		const Common::Array<byte> bytes = sample();
		for (uint length = 0; length < bytes.size(); ++length) {
			Common::MemoryReadStream input(bytes.data(), length);
			TS_ASSERT(!MacVenture::validAmigaCommandArt(input));
		}
	}
	void test_oversized_geometry_invalid_pen_and_trailing_data() {
		Common::Array<byte> bytes = sample();
		bytes[4] = 255;
		Common::MemoryReadStream geometry(bytes.data(), bytes.size());
		TS_ASSERT(!MacVenture::validAmigaCommandArt(geometry));
		bytes = sample();
		bytes[8] = 16;
		Common::MemoryReadStream pixel(bytes.data(), bytes.size());
		TS_ASSERT(!MacVenture::validAmigaCommandArt(pixel));
		bytes = sample();
		bytes.push_back(0);
		Common::MemoryReadStream trailing(bytes.data(), bytes.size());
		TS_ASSERT(!MacVenture::validAmigaCommandArt(trailing));
	}
};
