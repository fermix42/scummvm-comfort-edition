// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_ORIGINAL_H
#define MACVENTURE_AMIGA_ORIGINAL_H

#include "common/str.h"

namespace Common {
class FSNode;
}
namespace MacVenture {
/** Mount game-embedded resources in memory; never writes to the game directory. */
bool mountAmigaOriginalData(const Common::FSNode &directory, const char *game, Common::String &failure);
void unmountAmigaOriginalData();
} // namespace MacVenture
#endif
