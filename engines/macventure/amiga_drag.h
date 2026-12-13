// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_DRAG_H
#define MACVENTURE_AMIGA_DRAG_H

#include "common/scummsys.h"

namespace MacVenture {

/** Capture is latched by the caller once this screen-space predicate succeeds. */
inline bool amigaObjectDragCaptured(bool axisThreshold, int32 dx, int32 dy) {
	return axisThreshold ? dx <= -4 || dx >= 4 || dy <= -4 || dy >= 4 : dx != 0 || dy != 0;
}

/** A captured legacy drag has a separate same-window completed-drop filter. */
inline bool amigaObjectDragCompleted(bool axisThreshold, bool crossWindow, int32 dx, int32 dy) {
	if (crossWindow)
		return true;
	return axisThreshold ? dx != 0 || dy != 0 : dx <= -3 || dx >= 3 || dy <= -3 || dy >= 3;
}

} // namespace MacVenture

#endif
