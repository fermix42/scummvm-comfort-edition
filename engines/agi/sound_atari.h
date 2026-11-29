/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef AGI_SOUND_ATARI_H
#define AGI_SOUND_ATARI_H

#include "audio/ym2149.h"
#include "agi/sound_atari_driver.h"
#include "common/mutex.h"

namespace Agi {

class SoundGenAtariST : public SoundGen, private AtariSTSoundDriver {
public:
	SoundGenAtariST(AgiBase *vm, Audio::Mixer *mixer) : SoundGen(vm, mixer), _divider(3), _timerTicks(0) {
		_chip = YM2149::Config::create();
		if (!_chip->init())
			error("Cannot initialize Atari ST YM2149");
		_chip->start(new Common::Functor0Mem<void, SoundGenAtariST>(this, &SoundGenAtariST::onTimer), 50);
	}
	~SoundGenAtariST() override {
		_chip->stop();
		delete _chip;
	}
	void play(int resnum) override {
		Common::StackLock lock(_mutex);
		AgiSound *sound = _vm->_game.sounds[resnum];
		start(sound->getData(), sound->getLength());
	}
	void stop() override {
		Common::StackLock lock(_mutex);
		requestStop();
	}
	uint32 getTimerTicks() const {
		Common::StackLock lock(_mutex);
		return _timerTicks;
	}
	Common::JSONValue *testCLIState() const override {
		Common::StackLock lock(_mutex);
		Common::JSONObject result;
		result["name"] = new Common::JSONValue("atari-st-ym2149");
		result["ticks"] = new Common::JSONValue((long long)_ticks);
		result["timer_ticks"] = new Common::JSONValue((long long)_timerTicks);
		result["writes"] = new Common::JSONValue((long long)_writes);
		result["register_hash"] = new Common::JSONValue((long long)_hash);
		result["position"] = new Common::JSONValue((long long)_position);
		result["state"] = new Common::JSONValue((long long)_state);
		return new Common::JSONValue(result);
	}

private:
	void writeRegister(byte reg, byte value) override { _chip->writeReg(reg, value); }
	void onTimer() {
		Common::StackLock lock(_mutex);
		if (--_divider)
			return;
		_divider = 3;
		if (tick(_vm->getFlag(VM_FLAG_SOUND_ON)))
			_vm->_sound->soundIsFinished();
		// Publish only after the completion flag is visible to the game thread.
		++_timerTicks;
	}
	YM2149::YM2149 *_chip;
	mutable Common::Mutex _mutex;
	int _divider;
	uint32 _timerTicks;
};

} // namespace Agi
#endif
