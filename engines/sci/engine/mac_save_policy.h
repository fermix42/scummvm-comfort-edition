/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef SCI_ENGINE_MAC_SAVE_POLICY_H
#define SCI_ENGINE_MAC_SAVE_POLICY_H

#include "common/platform.h"
#include "common/str.h"

namespace Sci {

inline bool hasMacSci0SavePolicy(const Common::String &game, Common::Platform platform) {
	return platform == Common::kPlatformMacintosh && (game == "hoyle1" || game == "hoyle2" || game == "sq3");
}

// No framework autosave is enabled. Slot zero is an ordinary manual slot in
// SQ3, consistent with the backend's existing numbering and legacy filenames.
// The Hoyle collections persist setup through their own file operations, not
// interpreter snapshots. Do not invent a gameplay save service for them.
inline bool macSci0ManualSaveAllowed(const Common::String &game, int slot) {
	return game == "sq3" && slot >= 0 && slot <= 99;
}

inline bool macSci0LoadSlotAllowed(int slot) {
	return slot >= 0 && slot <= 99;
}

} // namespace Sci
#endif
