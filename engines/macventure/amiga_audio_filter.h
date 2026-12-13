// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_AUDIO_FILTER_H
#define MACVENTURE_AMIGA_AUDIO_FILTER_H

#include "common/scummsys.h"
#include "common/util.h"
#include <math.h>

namespace MacVenture {

/** Fixed A500 output stages; no LED-filter state is assumed. */
class AmigaAudioFilter {
public:
	explicit AmigaAudioFilter(int rate) {
		rate = rate > 0 ? rate : 1;
		_coefficient[0] = coefficient(rate, 6200);
		_coefficient[1] = coefficient(rate, 20000);
	}
	int16 process(int32 sample) {
		_state[0] += _coefficient[0] * (sample - _state[0]);
		_state[1] += _coefficient[1] * (_state[0] - _state[1]);
		return int16(CLIP<float>(_state[1], -32768, 32767));
	}

private:
	static float coefficient(int rate, int cutoff) {
		if (cutoff >= rate / 2)
			return 1;
		const double omega = 2 * tan(M_PI * cutoff / rate);
		return 1 / (1 + 1 / omega);
	}
	float _coefficient[2];
	float _state[2] = {};
};

} // namespace MacVenture

#endif
