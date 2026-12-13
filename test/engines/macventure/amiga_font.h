// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "common/memstream.h"
#include "common/endian.h"
#include "graphics/fonts/amigafont.h"
#include "graphics/surface.h"
#include "macventure/amiga_font.h"

class AmigaFontTestSuite : public CxxTest::TestSuite {
	Common::Array<byte> sample() {
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		for (uint i = 0; i < 110; ++i)
			output.writeByte(0);
		output.writeUint16BE(8);
		output.writeByte(0);
		output.writeByte(0);
		output.writeUint16BE(8);
		output.writeUint16BE(7);
		output.writeUint16BE(1);
		output.writeUint16BE(0);
		output.writeByte(32);
		output.writeByte(255);
		output.writeUint32BE(110);
		output.writeUint16BE(2);
		output.writeUint32BE(126);
		output.writeUint32BE(0);
		output.writeUint32BE(0);
		for (uint i = 0; i < 16; ++i)
			output.writeByte(0);
		for (uint i = 0; i < 225; ++i) {
			output.writeUint16BE(0);
			output.writeUint16BE(8);
		}
		Common::Array<byte> bytes;
		bytes.resize(output.size());
		memcpy(bytes.data(), output.getData(), output.size());
		return bytes;
	}

public:
	void testExternalRawMetricsAndDefaultGlyph() {
		const Common::Array<byte> disk = sample();
		Common::Array<byte> bytes;
		bytes.assign(disk.begin() + 110, disk.end());
		WRITE_BE_UINT32(bytes.data() + 14, 32);
		WRITE_BE_UINT32(bytes.data() + 20, 48);
		for (uint row = 0; row < 8; ++row)
			bytes[32 + row * 2] = 0xaa;
		Graphics::AmigaFont font(bytes.data(), bytes.size(), true);
		// The reader owns a copy; releasing the archive buffer cannot change glyphs.
		bytes.clear();
		TS_ASSERT_EQUALS(font.getFontHeight(), 8);
		TS_ASSERT_EQUALS(font.getMaxCharWidth(), 8);
		TS_ASSERT_EQUALS(font.getStringWidth("Amiga"), 40);
		Graphics::Surface surface;
		surface.create(16, 8, Graphics::PixelFormat::createFormatCLUT8());
		surface.fillRect(Common::Rect(16, 8), 0);
		font.drawChar(&surface, 27, 0, 0, 1);
		font.drawChar(&surface, 256, 8, 0, 1);
		uint pixels = 0;
		for (uint y = 0; y < 8; ++y) {
			for (uint x = 0; x < 8; ++x) {
				const byte left = *static_cast<const byte *>(surface.getBasePtr(x, y));
				TS_ASSERT_EQUALS(left, *static_cast<const byte *>(surface.getBasePtr(x + 8, y)));
				pixels += left;
			}
		}
		TS_ASSERT_EQUALS(pixels, 32U);
		surface.free();
	}

	void testDefaultGlyphPreservesSupportedCharacters() {
		Common::Array<byte> bytes = sample();
		for (uint row = 0; row < 8; ++row)
			bytes[142 + row * 2 + 1] = row == 0 || row == 6 ? 0x7e : row < 6 ? 0x66
																			 : 0;
		WRITE_BE_UINT16(bytes.data() + 158 + 224 * 4, 8);
		Common::MemoryReadStream input(bytes.data(), bytes.size());
		TS_ASSERT(MacVenture::validAmigaFont(input, 8));
		Graphics::AmigaFont font(&input, true);
		Graphics::Surface surface;
		surface.create(8, 8, Graphics::PixelFormat::createFormatCLUT8());
		surface.fillRect(Common::Rect(8, 8), 0);
		font.drawChar(&surface, 'A', 0, 0, 1);
		uint pixels = 0;
		for (uint y = 0; y < 8; ++y)
			for (uint x = 0; x < 8; ++x)
				pixels += *(const byte *)surface.getBasePtr(x, y);
		TS_ASSERT_EQUALS(pixels, 0U);
		TS_ASSERT_EQUALS(font.getCharAdvanceWidth(27), 8);
		font.drawChar(&surface, 27, 0, 0, 1);
		for (uint y = 0; y < 8; ++y)
			for (uint x = 0; x < 8; ++x)
				pixels += *(const byte *)surface.getBasePtr(x, y);
		TS_ASSERT_EQUALS(pixels, 32U);
		surface.free();
	}
	void testDefaultGlyphIndexDoesNotWrapForFullByteCharset() {
		Common::Array<byte> bytes = sample();
		bytes[122] = 0;
		bytes.resize(158 + 257 * 4);
		for (uint i = 0; i < 257; ++i) {
			WRITE_BE_UINT16(bytes.data() + 158 + i * 4, 0);
			WRITE_BE_UINT16(bytes.data() + 160 + i * 4, 8);
		}
		for (uint row = 0; row < 8; ++row)
			bytes[142 + row * 2 + 1] = 0x80;
		WRITE_BE_UINT16(bytes.data() + 158 + 256 * 4, 8);
		Common::MemoryReadStream input(bytes.data(), bytes.size());
		Graphics::AmigaFont font(&input, true);
		Graphics::Surface surface;
		surface.create(8, 8, Graphics::PixelFormat::createFormatCLUT8());
		surface.fillRect(Common::Rect(8, 8), 0);
		font.drawChar(&surface, 256, 0, 0, 1);
		for (uint row = 0; row < 8; ++row)
			TS_ASSERT_EQUALS(*(const byte *)surface.getBasePtr(0, row), 1);
		surface.free();
	}
	void test_fixed_font_contract_and_rewound_stream() {
		const Common::Array<byte> bytes = sample();
		Common::MemoryReadStream input(bytes.data(), bytes.size());
		TS_ASSERT(MacVenture::validAmigaFont(input, 8));
		TS_ASSERT_EQUALS(input.pos(), 0);
		TS_ASSERT(!MacVenture::validAmigaFont(input, 6));
	}
	void test_all_truncated_prefixes_reject_before_shared_font_reader() {
		const Common::Array<byte> bytes = sample();
		for (uint length = 0; length < bytes.size(); ++length) {
			Common::MemoryReadStream input(bytes.data(), length);
			TS_ASSERT(!MacVenture::validAmigaFont(input, 8));
		}
	}
	void test_untrusted_font_offsets_and_glyph_extent_reject() {
		Common::Array<byte> bytes = sample();
		bytes[124] = 0xff;
		Common::MemoryReadStream bitmap(bytes.data(), bytes.size());
		TS_ASSERT(!MacVenture::validAmigaFont(bitmap, 8));
		bytes = sample();
		bytes[130] = 0xff;
		Common::MemoryReadStream locations(bytes.data(), bytes.size());
		TS_ASSERT(!MacVenture::validAmigaFont(locations, 8));
		bytes = sample();
		bytes[161] = 17;
		Common::MemoryReadStream glyph(bytes.data(), bytes.size());
		TS_ASSERT(!MacVenture::validAmigaFont(glyph, 8));
	}
};
