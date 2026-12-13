/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_SOUND_PLAYBACK_H
#define MACVENTURE_SOUND_PLAYBACK_H

#include "common/array.h"
#include "common/endian.h"

namespace MacVenture {

class SoundCallbackClock {
public:
	SoundCallbackClock() : _initialized(false), _last(0), _phase(0) {}

	uint32 advance(uint32 now) {
		if (!_initialized) {
			_initialized = true;
			_last = now;
			_phase = (uint64(now) * 24480) % 407000;
			return 0;
		}
		const uint64 elapsed = uint64(uint32(now - _last)) * 24480 + _phase;
		_last = now;
		_phase = uint32(elapsed % 407000);
		return uint32(elapsed / 407000);
	}

private:
	bool _initialized;
	uint32 _last;
	uint32 _phase;
};

/** Mono FIFO output, with device sampling distinct from callback timing.
 * Empty reads retain the next RAM cell and do not advance the read cursor.
 * Clearing playback preserves the fractional device sampling phase.
 */
class CustomSoundFifo {
public:
	CustomSoundFifo() : _samplePhase(0) { clear(); }

	void clear() {
		for (uint i = 0; i < 1024; ++i)
			_ram[i] = 0x80;
		_read = _write = _size = 0;
	}

	bool queue(const Common::Array<byte> &samples) {
		if (samples.size() > 1024 - _size)
			return false;
		for (byte sample : samples) {
			_ram[_write] = sample;
			_write = (_write + 1) & 1023;
			++_size;
		}
		return true;
	}

	void renderFrame(Common::Array<byte> &pcm) {
		_samplePhase += 22257 * 407;
		const uint samples = _samplePhase / 24480;
		_samplePhase %= 24480;
		render(samples, pcm);
	}

	void drain(Common::Array<byte> &pcm) { render(_size, pcm); }
	uint remaining() const { return _size; }
	uint samplePhase() const { return _samplePhase; }
	void skipFrames(uint32 count) {
		_samplePhase = uint32((uint64(_samplePhase) + uint64(count) * 22257 * 407) % 24480);
	}

private:
	void render(uint samples, Common::Array<byte> &pcm) {
		pcm.resize(samples * 2);
		for (uint i = 0; i < samples; ++i) {
			const int16 value = int16((int(_ram[_read]) - 128) * 64);
			WRITE_LE_UINT16(pcm.data() + i * 2, uint16(value));
			if (_size) {
				_read = (_read + 1) & 1023;
				--_size;
			}
		}
	}

	byte _ram[1024];
	uint _read;
	uint _write;
	uint _size;
	uint32 _samplePhase;
};

} // namespace MacVenture

#endif
