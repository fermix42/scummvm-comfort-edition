/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_TICK_CLOCK_H
#define MACVENTURE_TICK_CLOCK_H

#include "common/scummsys.h"

namespace MacVenture {

/** Positive Amiga DOS delay units are 20 ms; nonpositive waits return immediately. */
inline uint32 amigaDosDelayMillis(int16 ticks) {
	return ticks > 0 ? uint32(ticks) * 20 : 0;
}

/** Next visual-bell timer boundary in the selected NTSC timing profile.
 * The six-frame period is 358995 chipset clocks at 3579545 Hz. Preserve
 * its fractional milliseconds instead of accumulating a rounded period.
 * Calls must be less than one uint32 millisecond period apart.
 */
class AmigaBeepClock {
public:
	uint32 waitMillis(uint32 now) {
		if (!_initialized) {
			_elapsedMillis = now;
			_initialized = true;
		} else {
			_elapsedMillis += uint32(now - _lastRaw);
		}
		_lastRaw = now;
		const uint32 numerator = 358995000;
		const uint32 denominator = 3579545;
		const uint32 phase = uint32(((_elapsedMillis % numerator) * denominator) % numerator);
		return (numerator - phase + denominator - 1) / denominator;
	}

private:
	bool _initialized = false;
	uint32 _lastRaw = 0;
	uint64 _elapsedMillis = 0;
};

/** Quantized 60 Hz waits, extending wrapping backend milliseconds.
 * Calls must be less than one complete uint32 millisecond period apart.
 * The returned duration is bounded by the positive signed-word tick count.
 */
class MacTickClock {
public:
	MacTickClock() : _initialized(false), _lastRaw(0), _extendedMillis(0) {}

	void observe(uint32 now) {
		if (!_initialized) {
			_extendedMillis = now;
			_initialized = true;
		} else {
			_extendedMillis += uint32(now - _lastRaw);
		}
		_lastRaw = now;
	}

	uint32 waitMillis(uint32 now, int16 ticks) {
		observe(now);
		if (ticks <= 0)
			return 0;
		const uint32 phase = uint32(((_extendedMillis % 1000) * 60) % 1000);
		return (uint32(ticks) * 1000 - phase + 59) / 60;
	}

private:
	bool _initialized;
	uint32 _lastRaw;
	uint64 _extendedMillis;
};

} // namespace MacVenture

#endif
