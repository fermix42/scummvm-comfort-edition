/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef AGI_SOUND_ATARI_DRIVER_H
#define AGI_SOUND_ATARI_DRIVER_H
#include "common/array.h"
namespace Agi {
// Derived from KQ2 ST 1.0's 68000 driver, not the later AGI sound format.
// The system's 50 Hz timer is divided by three before entering the driver.
class AtariSTSoundDriver {
public:
	AtariSTSoundDriver() : _position(0), _delay(0), _remaining(0), _state(0),
						   _toneReg(0), _toneLow(0), _newRow(true), _ticks(0), _writes(0), _hash(2166136261U) {
		memset(_regs, 0, sizeof(_regs));
	}
	virtual ~AtariSTSoundDriver() {}
	void requestStop() {
		if (_state == 1)
			_state = 2;
	}
	void start(const byte *data, uint32 size) {
		_data.clear();
		_data.resize(size);
		if (size)
			memcpy(&_data[0], data, size);
		_position = size ? 1 : 0;
		_delay = size ? (int8)data[0] : 0;
		_remaining = 0;
		_state = 1;
		_newRow = true;
		_ticks = _writes = 0;
		_hash = 2166136261U;
	}
	void silence() {
		for (int r = 8; r <= 10; ++r)
			write(r, 0);
		_state = 0;
		_newRow = true;
	}
	// Returns true exactly on the completion tick. Silence follows one tick later.
	bool tick(bool enabled) {
		if (!_state)
			return false;
		++_ticks;
		if (_state == 2) {
			silence();
			return false;
		}
		if (_position >= _data.size()) {
			_state = 2;
			return true;
		}
		if (--_remaining > 0)
			return false;
		_remaining = _delay;
		while (_position < _data.size() && _data[_position]) {
			byte value = _data[_position++];
			if (enabled)
				command(value);
		}
		++_position;
		_newRow = true;
		return false;
	}
	uint32 _position;
	int _delay, _remaining, _state;
	byte _toneReg, _toneLow;
	bool _newRow;
	uint32 _ticks, _writes, _hash;
	byte _regs[14];

protected:
	virtual void writeRegister(byte reg, byte value) = 0;
	void write(byte reg, byte value) {
		_regs[reg] = value;
		++_writes;
		_hash = (_hash ^ reg) * 16777619U;
		_hash = (_hash ^ value) * 16777619U;
		writeRegister(reg, value);
	}
	void command(byte value) {
		if (_newRow) {
			_newRow = false;
			write(7, (_regs[7] & 0xf8) | 0x38);
		}
		if (!(value & 0x80)) {
			// Before the first tone latch, the original selector has no write
			// bit: its two GI accesses are reads and leave the chip unchanged.
			if (!(_toneReg & 0x80))
				return;
			// Preserve the original ten-bit mask, including its high-bit wrap.
			uint16 period = ((value << 4) & 0x3ff) | _toneLow;
			period += period >> 3;
			write(_toneReg & 15, period & 255);
			write((_toneReg + 1) & 15, period >> 8);
		} else if (value & 0x10) {
			// The SN noise voice shares YM channel C, including its volume.
			byte channel = value >= 0xe0 ? 2 : ((value >> 5) & 3);
			write(8 + channel, (~value) & 15);
		} else if (value >= 0xe0) {
			write(7, (_regs[7] | 0x1f) & 0xdf);
			write(6, 31 - 8 * (value & 3));
		} else {
			_toneReg = 0x80 | ((value & 0x60) >> 4);
			_toneLow = value & 15;
		}
	}
	Common::Array<byte> _data;
};

} // namespace Agi
#endif
