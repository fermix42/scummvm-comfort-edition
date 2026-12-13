// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_FEEDBACK_H
#define MACVENTURE_AMIGA_FEEDBACK_H

#include "common/scummsys.h"

namespace MacVenture {

/** Digital two-voice click cue. Duration and ownership belong to the caller. */
class AmigaFeedbackOscillator {
public:
	AmigaFeedbackOscillator(bool legacy, uint32 rate) : _rate(rate ? rate : 1) {
		_periods[0] = legacy ? 1000 : 800;
		_periods[1] = legacy ? 1200 : 600;
	}

	/** Generate one stereo frame without integer-Hz rounding or shared RNG. */
	void next(int16 &left, int16 &right) {
		int16 *output[2] = {&left, &right};
		for (uint i = 0; i < 2; ++i) {
			const uint64 denominator = uint64(_periods[i]) * _rate;
			// Signed 7f/80 waveform at volume 32 of 64, converted to 16-bit PCM.
			*output[i] = _phase[i] < denominator ? 127 * 128 : -128 * 128;
			_phase[i] = (_phase[i] + 3579545) % (denominator * 2);
		}
	}

	uint16 period(uint voice) const { return voice < 2 ? _periods[voice] : 0; }

private:
	uint32 _rate;
	uint16 _periods[2];
	uint64 _phase[2] = {};
};

/** Owned feedback request. The caller supplies calibrated duration and synchronization. */
class AmigaFeedbackPlayback {
public:
	AmigaFeedbackPlayback() : _oscillator(false, 1) {}

	bool begin(bool legacy, bool waitPrior, bool priorActive, uint32 rate, uint32 frames) {
		if (pending() || !rate || !frames)
			return false;
		_oscillator = AmigaFeedbackOscillator(legacy, rate);
		_remaining = frames;
		_waitingPrior = waitPrior && priorActive;
		return true;
	}

	void servicePrior(bool priorActive) {
		if (!priorActive)
			_waitingPrior = false;
	}

	bool next(int16 &left, int16 &right) {
		if (!playing())
			return false;
		_oscillator.next(left, right);
		--_remaining;
		return true;
	}

	void cancel() {
		_remaining = 0;
		_waitingPrior = false;
	}
	bool pending() const { return _remaining != 0; }
	bool playing() const { return pending() && !_waitingPrior; }
	bool waitingPrior() const { return pending() && _waitingPrior; }
	uint32 remaining() const { return _remaining; }

private:
	AmigaFeedbackOscillator _oscillator;
	uint32 _remaining = 0;
	bool _waitingPrior = false;
};

} // namespace MacVenture

#endif
