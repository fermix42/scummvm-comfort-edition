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

#ifndef MACVENTURE_PRESENTATION_H
#define MACVENTURE_PRESENTATION_H

#include "common/rect.h"
#include "common/util.h"

namespace MacVenture {

/** One of the ten fixed-point outline positions; presentation never moves objects. */
inline Common::Rect outlineFrame(Common::Point origin, const Common::Rect &target, bool expanding, uint step) {
	uint32 phase = expanding ? 10584 : 65536;
	const uint32 ratio = expanding ? 78643 : 54613;
	for (uint i = 0; i < MIN<uint>(step, 9); ++i)
		phase = (uint64(phase) * ratio + 32768) / 65536;
	const int coordinates[4] = {target.left, target.top, target.right, target.bottom};
	const int origins[4] = {origin.x, origin.y, origin.x, origin.y};
	int16 values[4];
	for (uint i = 0; i < 4; ++i) {
		const int64 scaled = int64(origins[i]) * 65536 + int64(coordinates[i] - origins[i]) * phase + 32768;
		values[i] = scaled >= 0 ? scaled / 65536 : -((-scaled + 65535) / 65536);
	}
	return Common::Rect(values[0], values[1], values[2], values[3]);
}

} // End of namespace MacVenture

#endif
