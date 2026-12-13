// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_SAMPLES_H
#define MACVENTURE_AMIGA_SAMPLES_H

#include "common/scummsys.h"

namespace MacVenture {

enum AmigaSampleProfile {
	kAmigaSampleStandard,
	kAmigaSampleDejaVu2,
	kAmigaSampleShadowgate,
	kAmigaSampleDejaVu
};

/** Resolve sampled effects whose script identifiers differ from resource IDs. */
inline uint16 amigaSampleResource(uint16 sound, AmigaSampleProfile profile) {
	if (profile != kAmigaSampleDejaVu)
		return sound;
	switch (sound) {
	case 0:
		return 3;
	case 3:
		return 1;
	case 4:
		return 5;
	case 5:
		return 0;
	case 6:
		return 2;
	case 7:
		return 6;
	default:
		return sound;
	}
}

/** Resolve the period transformation applied by the sampled-cue dispatcher. */
inline uint16 amigaSamplePlaybackPeriod(uint16 period, AmigaSampleProfile profile, uint16 resource) {
	return profile == kAmigaSampleDejaVu2 && resource == 2 ? period >> 1 : period;
}

/** Mixer level for ordinary Amiga sampled effects. */
inline byte amigaSampleMixerVolume(AmigaSampleProfile profile) {
	return (profile == kAmigaSampleDejaVu2 || profile == kAmigaSampleShadowgate) ? 104 : 128;
}

/** Return the playable PCM extent, excluding the title's sample padding. */
inline uint32 amigaSamplePlaybackLength(uint32 decoded, AmigaSampleProfile profile) {
	if (profile == kAmigaSampleDejaVu2) {
		if (decoded < 2)
			return 0;
		decoded -= 2;
		if (decoded > 400)
			decoded -= 128;
	} else if (profile == kAmigaSampleShadowgate) {
		// Ordinary samples exclude both dispatcher and playback padding.
		// Short malformed extents must not underflow into an oversized request.
		decoded = decoded > 640 ? decoded - 640 : 0;
	}
	return decoded;
}

} // namespace MacVenture
#endif
