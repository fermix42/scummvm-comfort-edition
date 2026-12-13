// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_FEEDBACK_STREAM_H
#define MACVENTURE_AMIGA_FEEDBACK_STREAM_H

#include "audio/audiostream.h"
#include "macventure/amiga_feedback.h"
#include "macventure/amiga_audio_filter.h"

namespace MacVenture {

/** Finite stereo adapter; the caller supplies duration and mixer ownership. */
class AmigaFeedbackStream : public Audio::AudioStream {
public:
	AmigaFeedbackStream(bool legacy, int rate, uint32 frames, bool filtered = false) : _rate(rate > 0 ? rate : 1), _leftFilter(_rate), _rightFilter(_rate), _filtered(filtered) {
		_playback.begin(legacy, false, false, uint32(_rate), frames);
	}

	int readBuffer(int16 *buffer, const int numSamples) override {
		int written = 0;
		while (written < numSamples) {
			if (_rightPending) {
				buffer[written++] = _right;
				_rightPending = false;
			} else {
				int16 left;
				if (!_playback.next(left, _right))
					break;
				if (_filtered) {
					left = _leftFilter.process(left);
					_right = _rightFilter.process(_right);
				}
				buffer[written++] = left;
				_rightPending = true;
			}
		}
		return written;
	}
	bool isStereo() const override { return true; }
	int getRate() const override { return _rate; }
	bool endOfData() const override { return !_playback.pending() && !_rightPending; }

private:
	AmigaFeedbackPlayback _playback;
	int _rate;
	AmigaAudioFilter _leftFilter, _rightFilter;
	bool _filtered;
	int16 _right = 0;
	bool _rightPending = false;
};

} // namespace MacVenture

#endif
