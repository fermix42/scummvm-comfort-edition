/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef MACVENTURE_INVENTORY_LAYOUT_H
#define MACVENTURE_INVENTORY_LAYOUT_H

#include "common/rect.h"

namespace MacVenture {

inline int16 addInventoryCoordinate(int16 value, int16 step) {
	const uint16 bits = uint16(uint16(value) + uint16(step));
	return bits < 0x8000 ? int16(bits) : int16(int32(bits) - 0x10000);
}

inline Common::Point inventoryWindowOrigin(Common::Point baseline, Common::Point step,
										   uint count, const Common::Rect &desktop, bool uninvited) {
	Common::Point origin = baseline;
	for (uint i = 0; i < count; ++i) {
		origin.x = addInventoryCoordinate(origin.x, step.x);
		origin.y = addInventoryCoordinate(origin.y, step.y);
		if (uninvited) {
			if (origin.y >= desktop.bottom)
				origin.y = baseline.y;
		} else {
			if (origin.y >= desktop.bottom - 12)
				origin = Common::Point(addInventoryCoordinate(baseline.x, step.x), baseline.y);
			if (origin.x >= desktop.right - 12)
				origin = Common::Point(baseline.x, addInventoryCoordinate(baseline.y, step.y));
		}
	}
	return origin;
}

} // namespace MacVenture

#endif
