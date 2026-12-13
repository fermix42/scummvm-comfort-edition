/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef MACVENTURE_PRINTING_H
#define MACVENTURE_PRINTING_H

#include "common/stream.h"
#include "common/str.h"
#include "graphics/surface.h"

namespace MacVenture {

/**
 * Write a monochrome certificate to an empty borrowed stream.
 * Fit the rendered bitmap proportionally within half-inch margins on a
 * landscape Letter page. This CE layout keeps the caller's artwork and text;
 * no caret or font substitution is added here.
 */
inline bool writeCertificatePDF(Common::SeekableWriteStream &output, const Graphics::Surface &image, byte black, byte white, const byte *palette = nullptr, uint colors = 0) {
	if (output.pos() != 0 || !image.getPixels() || image.format.bytesPerPixel != 1 || image.w < 1 || image.w > 2048 || image.h < 1 || image.h > 2048 || (palette ? !colors || colors > 256 : black == white))
		return false;

	for (int y = 0; y < image.h; ++y) {
		const byte *row = static_cast<const byte *>(image.getBasePtr(0, y));
		for (int x = 0; x < image.w; ++x) {
			if (palette ? row[x] >= colors : row[x] != black && row[x] != white)
				return false;
		}
	}

	// Thousandths of a point keep PDF numbers independent of the host locale.
	int32 width = 720000;
	int32 height = int64(width) * image.h / image.w;
	if (height > 540000) {
		height = 540000;
		width = int64(height) * image.w / image.h;
	}
	const int32 left = (792000 - width) / 2;
	const int32 bottom = (612000 - height) / 2;
	const uint32 rowBytes = palette ? image.w * 3 : (image.w + 7) / 8;
	const Common::String content = Common::String::format("q\n%d.%03d 0 0 %d.%03d %d.%03d %d.%03d cm\n/Certificate Do\nQ\n",
														  width / 1000, width % 1000, height / 1000, height % 1000, left / 1000, left % 1000, bottom / 1000, bottom % 1000);
	uint32 offsets[6] = {0};
	output.writeString("%PDF-1.4\n%\xe2\xe3\xcf\xd3\n");
	offsets[1] = output.pos();
	output.writeString("1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
	offsets[2] = output.pos();
	output.writeString("2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");
	offsets[3] = output.pos();
	output.writeString("3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 792 612] /Resources << /XObject << /Certificate 4 0 R >> >> /Contents 5 0 R >>\nendobj\n");
	offsets[4] = output.pos();
	if (palette)
		output.writeString(Common::String::format("4 0 obj\n<< /Type /XObject /Subtype /Image /Width %d /Height %d /ColorSpace /DeviceRGB /BitsPerComponent 8 /Interpolate false /Length %u >>\nstream\n", image.w, image.h, rowBytes * image.h));
	else
		output.writeString(Common::String::format("4 0 obj\n<< /Type /XObject /Subtype /Image /Width %d /Height %d /ColorSpace /DeviceGray /BitsPerComponent 1 /Decode [1 0] /Interpolate false /Length %u >>\nstream\n", image.w, image.h, rowBytes * image.h));
	for (int y = 0; y < image.h; ++y) {
		const byte *row = static_cast<const byte *>(image.getBasePtr(0, y));
		if (palette) {
			for (int x = 0; x < image.w; ++x)
				output.write(palette + row[x] * 3, 3);
			continue;
		}
		byte packed[256] = {0};
		for (int x = 0; x < image.w; ++x) {
			if (row[x] == black)
				packed[x / 8] |= 0x80 >> (x & 7);
		}
		output.write(packed, rowBytes);
	}
	output.writeString("\nendstream\nendobj\n");
	offsets[5] = output.pos();
	output.writeString(Common::String::format("5 0 obj\n<< /Length %u >>\nstream\n", content.size()));
	output.writeString(content);
	output.writeString("endstream\nendobj\n");
	const uint32 xref = output.pos();
	output.writeString("xref\n0 6\n0000000000 65535 f \n");
	for (uint i = 1; i < 6; ++i)
		output.writeString(Common::String::format("%010u 00000 n \n", offsets[i]));
	output.writeString(Common::String::format("trailer\n<< /Size 6 /Root 1 0 R >>\nstartxref\n%u\n%%%%EOF\n", xref));
	return !output.err();
}

} // End of namespace MacVenture

#endif
