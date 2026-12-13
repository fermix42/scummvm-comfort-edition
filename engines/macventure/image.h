/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

/*
 * Based on
 * WebVenture (c) 2010, Sean Kasun
 * https://github.com/mrkite/webventure, http://seancode.com/webventure/
 *
 * Used with explicit permission from the author
 */

#ifndef MACVENTURE_IMAGE_H
#define MACVENTURE_IMAGE_H

#include "macventure/macventure.h"
#include "macventure/amiga_bitmap.h"
#include "macventure/container.h"
#include "common/bitstream.h"
#include "macventure/ppic.h"

namespace MacVenture {

typedef uint32 ObjID;
class Container;


enum BlitMode {
	kBlitDirect = 0,
	kBlitBIC = 1,
	kBlitOR = 2,
	kBlitXOR = 3
};

enum GraphicsEncoding {
	kPPIC0 = 0,
	kPPIC1 = 1,
	kPPIC2 = 2,
	kPPIC3 = 3
};

class ImageAsset {
public:
	ImageAsset(ObjID original, Container *container);
	/** Decode a resource and take ownership of its stream. */
	ImageAsset(Common::SeekableReadStream *stream);
	/** Decode a cropped MacPaint canvas and take ownership of its stream. */
	ImageAsset(Common::SeekableReadStream *stream, uint width, uint height);
	~ImageAsset();

	void blitInto(Graphics::ManagedSurface *target, int x, int y, BlitMode mode);

	bool isPointInside(Common::Point point);
	bool isRectInside(Common::Rect rect);

	void setAmigaBitmapStyle(AmigaBitmapStyle style) { _amigaBitmapStyle = style; }

	int getWidth();
	int getHeight();
	/** Return available bitmap bounds, preferring the mask when requested. */
	Common::Point getBoundsSize(bool preferMask) const;

private:
	void decodePPIC(Common::SeekableReadStream *baseStream, Common::Array<byte> &data, uint &bitHeight, uint &bitWidth, uint &rowBytes);
	void decodePPIC(ObjID id, Common::Array<byte> &data, uint &bitHeight, uint &bitWidth, uint &rowBytes);

	void decodePPIC0(Common::BitStream8MSB &stream, Common::Array<byte> &data, uint bitHeight, uint bitWidth, uint rowBytes);
	void decodePPIC1(Common::BitStream8MSB &stream, Common::Array<byte> &data, uint bitHeight, uint bitWidth, uint rowBytes);
	void decodePPIC2(Common::BitStream8MSB &stream, Common::Array<byte> &data, uint bitHeight, uint bitWidth, uint rowBytes);
	void decodePPIC3(Common::BitStream8MSB &stream, Common::Array<byte> &data, uint bitHeight, uint bitWidth, uint rowBytes);

	void decodeHuffGraphic(const PPICHuff &huff, Common::BitStream8MSB &stream, Common::Array<byte> &data, uint bitHeight, uint bitWidth, uint rowBytes);
	byte walkHuff(const PPICHuff &huff, Common::BitStream8MSB &stream);

	void blitDirect(Graphics::ManagedSurface *target, int ox, int oy, const Common::Array<byte> &data, uint bitHeight, uint bitWidth, uint rowBytes);
	void blitBIC(Graphics::ManagedSurface *target, int ox, int oy, const Common::Array<byte> &data, uint bitHeight, uint bitWidth, uint rowBytes);
	void blitOR(Graphics::ManagedSurface *target, int ox, int oy, const Common::Array<byte> &data, uint bitHeight, uint bitWidth, uint rowBytes);
	void blitXOR(Graphics::ManagedSurface *target, int ox, int oy, const Common::Array<byte> &data, uint bitHeight, uint bitWidth, uint rowBytes);

	void calculateSectionToDraw(Graphics::ManagedSurface *target, int &ox, int &oy, uint bitWidth, uint bitHeight, uint &sx, uint &sy, uint &w, uint &h);
	void calculateSectionInDirection(uint targetWhole, uint originWhole, int &originPosition, uint &startPosition, uint &blittedWhole);

private:
	bool _amiga = false;
	AmigaBitmapStyle _amigaBitmapStyle = kAmigaDejaVuBitmap;
	uint _planes = 1;
	uint _maskPlanes = 1;
	uint _decodedPlanes = 1;
	ObjID _id;
	ObjID _mask;
	Container *_container;

	PPICHuffmanDecoder _huffDecoder;

	Common::Array<byte> _imgData;
	uint16 _imgRowBytes;
	uint16 _imgBitWidth;
	uint16 _imgBitHeight;

	Common::Array<byte> _maskData;
	uint16 _maskRowBytes;
	uint16 _maskBitWidth;
	uint16 _maskBitHeight;
};

} // End of namespace MacVenture

#endif
