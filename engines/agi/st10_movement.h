/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef AGI_ST10_MOVEMENT_H
#define AGI_ST10_MOVEMENT_H
#include "common/stream.h"

namespace Agi {
// Original controller $8581 and block $8583/$870a..$8710 are saved globals.
// The controller is independent of the script-visible direction variable.
struct ST10MovementState {
	byte direction = 0;
	byte keyDirection = 0;
	bool active = false;
	int16 x1 = 0, y1 = 0, x2 = 0, y2 = 0;
	enum { kLegacySerializedSize = 14,
		   kSerializedSize = 15 };
	bool valid() const { return direction <= 8 && keyDirection <= 8; }
	bool write(Common::WriteStream &out) const {
		if (!valid())
			return false;
		out.writeUint32BE(MKTAG('S', 'T', 'M', '2'));
		out.writeByte(direction);
		out.writeByte(active ? 1 : 0);
		out.writeSint16BE(x1);
		out.writeSint16BE(y1);
		out.writeSint16BE(x2);
		out.writeSint16BE(y2);
		out.writeByte(keyDirection);
		return !out.err();
	}
	bool read(Common::ReadStream &in, bool legacy14 = false) {
		ST10MovementState pending;
		if (in.readUint32BE() != (legacy14 ? MKTAG('S', 'T', 'M', '1') : MKTAG('S', 'T', 'M', '2')))
			return false;
		pending.direction = in.readByte();
		const byte enabled = in.readByte();
		pending.active = enabled != 0;
		pending.x1 = in.readSint16BE();
		pending.y1 = in.readSint16BE();
		pending.x2 = in.readSint16BE();
		pending.y2 = in.readSint16BE();
		pending.keyDirection = legacy14 ? pending.direction : in.readByte();
		if (enabled > 1 || !pending.valid() || in.err() || in.eos())
			return false;
		*this = pending;
		return true;
	}
};
} // namespace Agi
#endif
