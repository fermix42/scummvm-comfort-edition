/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "common/memstream.h"
#include "engines/macventure/printing.h"
#include "graphics/managed_surface.h"

class MacVenturePrintingTestSuite : public CxxTest::TestSuite {
public:
	void test_color_certificate_preserves_palette_pixels_and_rejects_bad_pen() {
		Graphics::ManagedSurface image(2, 1, Graphics::PixelFormat::createFormatCLUT8());
		image.clear(0);
		image.setPixel(1, 0, 1);
		const byte palette[] = {17, 34, 51, 68, 85, 102};
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(MacVenture::writeCertificatePDF(output, image, 0, 1, palette, 2));
		Common::String pdf(reinterpret_cast<const char *>(output.getData()), output.size());
		TS_ASSERT_DIFFERS(pdf.find("/DeviceRGB /BitsPerComponent 8"), Common::String::npos);
		const uint32 start = pdf.find("\nstream\n");
		TS_ASSERT_DIFFERS(start, Common::String::npos);
		TS_ASSERT_EQUALS(memcmp(output.getData() + start + 8, palette, sizeof(palette)), 0);
		image.setPixel(1, 0, 2);
		Common::MemoryWriteStreamDynamic invalid(DisposeAfterUse::YES);
		TS_ASSERT(!MacVenture::writeCertificatePDF(invalid, image, 0, 1, palette, 2));
		TS_ASSERT_EQUALS(invalid.size(), 0);
	}

	void test_odd_width_rows_preserve_pixels_and_source() {
		Graphics::ManagedSurface image(3, 2, Graphics::PixelFormat::createFormatCLUT8());
		image.clear(4);
		*static_cast<byte *>(image.getBasePtr(1, 0)) = 0;
		*static_cast<byte *>(image.getBasePtr(0, 1)) = 0;
		*static_cast<byte *>(image.getBasePtr(2, 1)) = 0;
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(MacVenture::writeCertificatePDF(output, image, 0, 4));
		Common::String pdf(reinterpret_cast<const char *>(output.getData()), output.size());
		TS_ASSERT_DIFFERS(pdf.find("/MediaBox [0 0 792 612]"), Common::String::npos);
		const uint32 start = pdf.find("\nstream\n");
		TS_ASSERT_DIFFERS(start, Common::String::npos);
		TS_ASSERT_EQUALS(output.getData()[start + 8], 0x40);
		TS_ASSERT_EQUALS(output.getData()[start + 9], 0xa0);
		TS_ASSERT_EQUALS(*static_cast<const byte *>(image.getBasePtr(1, 0)), 0);
		TS_ASSERT_EQUALS(*static_cast<const byte *>(image.getBasePtr(0, 0)), 4);
	}

	void test_unsupported_pixels_do_not_start_a_document() {
		Graphics::ManagedSurface image(3, 2, Graphics::PixelFormat::createFormatCLUT8());
		image.clear(4);
		*static_cast<byte *>(image.getBasePtr(1, 1)) = 7;
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(!MacVenture::writeCertificatePDF(output, image, 0, 4));
		TS_ASSERT_EQUALS(output.size(), 0);
	}

	void test_existing_stream_and_oversized_image_are_rejected() {
		Graphics::ManagedSurface image(2049, 1, Graphics::PixelFormat::createFormatCLUT8());
		image.clear(4);
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(!MacVenture::writeCertificatePDF(output, image, 0, 4));
		TS_ASSERT_EQUALS(output.size(), 0);
		image.create(1, 1, Graphics::PixelFormat::createFormatCLUT8());
		image.clear(4);
		output.writeByte(42);
		TS_ASSERT(!MacVenture::writeCertificatePDF(output, image, 0, 4));
		TS_ASSERT_EQUALS(output.size(), 1);
		TS_ASSERT_EQUALS(output.getData()[0], 42);
	}

	void test_short_output_stream_reports_failure() {
		Graphics::ManagedSurface image(1, 1, Graphics::PixelFormat::createFormatCLUT8());
		image.clear(4);
		byte buffer[64];
		Common::MemoryWriteStream output(buffer, sizeof(buffer));
		TS_ASSERT(!MacVenture::writeCertificatePDF(output, image, 0, 4));
		TS_ASSERT(output.err());
	}
};
