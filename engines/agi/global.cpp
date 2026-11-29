/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "common/config-manager.h"
#include "audio/mixer.h"

#include "agi/agi.h"
#include "agi/graphics.h"
#include "agi/sound.h"

namespace Agi {

#define VM_VAR_GOLDRUSH_CYCLE_COUNT       156
#define VM_VAR_GOLDRUSH_CYCLES_PER_SECOND 166

// Named V1 engine slots; numeric bytecode operands still address the raw array.
// Exact ST1.0 input/restart handling below keeps v15's original restart role.
// Unqualified legacy mappings for other V1 releases remain unchanged.
static int v1Variable(AgiVariable var, bool st10) {
	switch (var) {
	case VM_VAR_CURRENT_ROOM:
		return 1;
	case VM_VAR_PREVIOUS_ROOM:
		return 2;
	case VM_VAR_BORDER_TOUCH_EGO:
		return 3;
	case VM_VAR_SCORE:
		return 6;
	case VM_VAR_BORDER_TOUCH_OBJECT:
		return st10 ? 8 : 7;
	case VM_VAR_BORDER_CODE:
		return st10 ? 7 : 8;
	case VM_VAR_EGO_DIRECTION:
		return 12;
	case VM_VAR_MAX_SCORE:
		return 14;
	case VM_VAR_KEY:
		return 15; // Legacy fallback; exact ST1.0 uses a host latch.
	default:
		return -1;
	}
}

static int v1FlagVariable(AgiFlag flag, bool st10) {
	switch (flag) {
	case VM_FLAG_EGO_WATER:
		return 4;
	case VM_FLAG_EGO_INVISIBLE:
		return 5;
	case VM_FLAG_EGO_TOUCHED_P2:
		return 10;
	case VM_FLAG_SAID_ACCEPTED_INPUT:
		return 11;
	case VM_FLAG_NEW_ROOM_EXEC:
		return 13;
	case VM_FLAG_RESTART_GAME:
		return st10 ? 15 : -1;
	default:
		return -1;
	}
}

byte AgiEngine::getVar(AgiVariable varNr) {
	if (getVersion() >= 0x2000)
		return getVar((int16)varNr);
	if (isKQ2AtariST10() && varNr == VM_VAR_KEY)
		return _st10Key;
	const int slot = v1Variable(varNr, isKQ2AtariST10());
	if (slot >= 0)
		return _game.vars[slot];
	// Original normal input $6b06 accepts79 bytes, plus its terminator.
	return varNr == VM_VAR_MAX_INPUT_CHARACTERS ? (isKQ2AtariST10() ? 79 : 38) : 0;
}

void AgiEngine::setVar(AgiVariable varNr, byte newValue) {
	if (getVersion() >= 0x2000) {
		setVar((int16)varNr, newValue);
	} else if (isKQ2AtariST10() && varNr == VM_VAR_KEY) {
		// Original raw v15 is restart state ($4e0a/$397e), not input.
		_st10Key = newValue != 0;
	} else if (isKQ2AtariST10() && varNr == VM_VAR_EGO_DIRECTION) {
		_st10Direction = newValue; // Host/controller writes do not publish raw v12.
	} else {
		const int slot = v1Variable(varNr, isKQ2AtariST10());
		if (slot >= 0)
			_game.vars[slot] = varNr == VM_VAR_KEY ? (newValue != 0) : newValue;
	}
}

bool AgiBase::getFlag(AgiFlag flagNr) {
	const int slot = getVersion() < 0x2000 && getGameType() != GType_PreAGI ? v1FlagVariable(flagNr, isKQ2AtariST10()) : -1;
	return slot >= 0 ? _game.vars[slot] != 0 : getFlag((int16)flagNr);
}

void AgiBase::setFlag(AgiFlag flagNr, bool newState) {
	const int slot = getVersion() < 0x2000 && getGameType() != GType_PreAGI ? v1FlagVariable(flagNr, isKQ2AtariST10()) : -1;
	if (slot >= 0)
		_game.vars[slot] = newState ? 1 : 0;
	else
		setFlag((int16)flagNr, newState);
}

bool AgiBase::getFlag(int16 flagNr) {
	uint8 *flagPtr = _game.flags;

	flagPtr += flagNr >> 3;
	return (*flagPtr & (1 << (flagNr & 0x07))) != 0;
}

void AgiBase::setFlag(int16 flagNr, bool newState) {
	uint8 *flagPtr = _game.flags;

	flagPtr += flagNr >> 3;
	if (newState)
		*flagPtr |= 1 << (flagNr & 0x07);    // set bit
	else
		*flagPtr &= ~(1 << (flagNr & 0x07)); // clear bit
}

void AgiBase::flipFlag(int16 flagNr) {
	uint8 *flagPtr = _game.flags;

	flagPtr += flagNr >> 3;
	*flagPtr ^= 1 << (flagNr & 0x07);        // flip bit
}

void AgiBase::setFlagOrVar(int16 flagNr, bool newState) {
	if (getVersion() < 0x2000) {
		_game.vars[flagNr] = (newState ? 1 : 0);
	} else {
		setFlag(flagNr, newState);
	}
}

void AgiEngine::setVar(int16 varNr, byte newValue) {
	byte oldValue = _game.vars[varNr];
	_game.vars[varNr] = newValue;
	if (isKQ2AtariST10()) {
		// Original variables extend into the interpreter globals: $857f,
		// $8581 and $8583 are raw v250/v252/v254, not independent storage.
		if (varNr == 250)
			_game.playerControl = newValue;
		if (varNr == 252)
			_st10Direction = newValue;
		if (varNr == 254)
			_game.block.active = newValue;
	}
	if (getVersion() < 0x2000)
		return;

	switch (varNr) {
	case VM_VAR_SECONDS:
		setVarSecondsTrigger(newValue);
		break;
	case VM_VAR_VOLUME:
		applyVolumeToMixer();
		break;
	case VM_VAR_GOLDRUSH_CYCLES_PER_SECOND:
		if (getGameID() == GID_GOLDRUSH) {
			goldRushClockTimeWorkaround_OnWriteVar(oldValue);
		}
		break;
	default:
		break;
	}
}

void AgiEngine::setFlagOrVar(int16 flagNr, bool newState) {
	if (isKQ2AtariST10())
		setVar(flagNr, newState ? 1 : 0);
	else
		AgiBase::setFlagOrVar(flagNr, newState);
}

byte AgiEngine::getVar(int16 varNr) {
	if (isKQ2AtariST10()) {
		if (varNr == 250)
			return _game.playerControl;
		if (varNr == 252)
			return _st10Direction;
		if (varNr == 254)
			return _game.block.active;
	}
	if (getVersion() < 0x2000)
		return _game.vars[varNr];
	switch (varNr) {
	case VM_VAR_SECONDS:
		getVarSecondsHeuristicTrigger();
		// fall through
	case VM_VAR_MINUTES:
	case VM_VAR_HOURS:
	case VM_VAR_DAYS:
		// Timer Update is necessary in here, because of at least Manhunter 1 script 153
		// Sierra AGI updated the timer via a timer procedure
		inGameTimerUpdate();
		break;
	case VM_VAR_GOLDRUSH_CYCLES_PER_SECOND:
		if (getGameID() == GID_GOLDRUSH) {
			goldRushClockTimeWorkaround_OnReadVar();
		}
		break;
	default:
		break;
	}
	return _game.vars[varNr];
}

// sets volume to mixer using game variable for volume where 0 is maximum volume to 15 being mute
void AgiEngine::applyVolumeToMixer() {
	debug(2, "applyVolumeToMixer() volume: %d _veryFirstInitialCycle: %d getFeatures(): %d gameId: %d", _game.vars[VM_VAR_VOLUME], _veryFirstInitialCycle, getFeatures(), getGameID());

	byte gameVolume = CLIP<byte>(getVar(VM_VAR_VOLUME), 0, 15);

	if (_veryFirstInitialCycle) {
		// WORKAROUND:
		// The very first cycle is currently running and volume got changed
		// This is surely the initial value. For plenty of fan games, a default of 15 is set
		// Which actually means "mute" in AGI, but AGI on PC used PC speaker, which did not use
		// volume setting. We do. So we detect such a situation and set a flag, so that the
		// volume will get interpreted "correctly" for those fan games.
		// Note: not all fan games are broken in that regard!
		// See bug #7035
		if (getFeatures() & GF_FANMADE) {
			// We only check for fan games, Sierra always did it properly of course
			if (gameVolume == 15) {
				// Volume gets set to mute at the start? Probably broken fan game detected so set flag
				debug(1, "Broken volume in fan game detected, enabling workaround");
				_setVolumeBrokenFangame = true;
			}
		}
	}

	if (!_setVolumeBrokenFangame) {
		// In AGI 15 is mute, 0 is loudest
		// Some fan games set this incorrectly as 15 for loudest, 0 for mute
		gameVolume = 15 - gameVolume; // turn volume around
	}

	int musicVolume = ConfMan.getInt("music_volume");
	int soundEffectVolume = ConfMan.getInt("sfx_volume");

	musicVolume *= gameVolume;
	musicVolume /= 15;

	soundEffectVolume *= gameVolume;
	soundEffectVolume /= 15;

	musicVolume = CLIP<int>(musicVolume, 0, Audio::Mixer::kMaxMixerVolume);
	soundEffectVolume = CLIP<int>(soundEffectVolume, 0, Audio::Mixer::kMaxMixerVolume);

	bool soundIsMuted = false;
	if (ConfMan.hasKey("mute")) {
		soundIsMuted = ConfMan.getBool("mute");
	}

	_mixer->setVolumeForSoundType(Audio::Mixer::kMusicSoundType, soundIsMuted ? 0 : musicVolume);
	_mixer->setVolumeForSoundType(Audio::Mixer::kSFXSoundType, soundIsMuted ? 0 : soundEffectVolume);
}

void AgiEngine::resetGetVarSecondsHeuristic() {
	_getVarSecondsHeuristicLastInstructionCounter = 0;
	_getVarSecondsHeuristicCounter = 0;
}

// Called, when the scripts read VM_VAR_SECONDS
void AgiEngine::getVarSecondsHeuristicTrigger() {
	uint32 counterDifference = _instructionCounter - _getVarSecondsHeuristicLastInstructionCounter;

	if (counterDifference <= 3) {
		// Seconds were read within 3 instructions
		_getVarSecondsHeuristicCounter++;
		if (_getVarSecondsHeuristicCounter > 20) {
			// More than 20 times in a row? This really seems to be an inner loop waiting for seconds to change
			// This happens in at least:
			// Police Quest 1 - Poker game (room 75, responsible script 81)

			// Wait a few milliseconds, get events and update screen
			// We MUST NOT process AGI events in here
			wait(10);
			processScummVMEvents();
			_gfx->updateScreen();

			_getVarSecondsHeuristicCounter = 0;
		}
	} else {
		_getVarSecondsHeuristicCounter = 0;
	}
	_getVarSecondsHeuristicLastInstructionCounter = _instructionCounter;
}

// In-Game timer, used for timer VM Variables
void AgiEngine::inGameTimerReset(uint32 newPlayTime) {
	_lastUsedPlayTimeInCycles = newPlayTime / ((getVersion() < 0x2000 && getPlatform() == Common::kPlatformAtariST) ? 60 : 50);
	if (getVersion() < 0x2000 && getPlatform() == Common::kPlatformAtariST && _sound)
		_sound->getAtariSTTimerTicks(_lastUsedPlayTimeInCycles);
	_lastUsedPlayTimeInSeconds = newPlayTime / 1000;
	_playTimeInSecondsAdjust = 0; // no adjust for now
	setTotalPlayTime(newPlayTime);
	inGameTimerResetPassedCycles();
}
void AgiEngine::inGameTimerResetPassedCycles() {
	_passedPlayTimeCycles = 0;
}
uint32 AgiEngine::inGameTimerGet() {
	return getTotalPlayTime();
}
uint32 AgiEngine::inGameTimerGetPassedCycles() {
	return _passedPlayTimeCycles;
}

// Seconds got set by the game
// This happens in Mixed Up Mother Goose. The game syncs the songs to VM_VAR_SECONDS, but instead
// of only reading them, it sets it to 0 and then checks if it reached a certain second.
// The original interpreter didn't reset the internal cycles counter. Which means the timing was never accurate,
// because the cycles counter may just overflow right after setting the seconds, which means a second
// increase almost immediately happened. We even fix this issue by adjusting for it.
void AgiEngine::setVarSecondsTrigger(byte newSeconds) {
	// Adjust in game timer, so that VM timer variables are accurate
	inGameTimerUpdate();

	// Adjust VM seconds again
	_game.vars[VM_VAR_SECONDS] = newSeconds;

	// Calculate milliseconds adjust (see comment above)
	uint32 curPlayTimeMilliseconds = inGameTimerGet();
	_playTimeInSecondsAdjust = curPlayTimeMilliseconds % 1000;
}

// This is called, when one of the timer variables is read
// We calculate the latest variables, according to current official playtime
// This is also called in the main loop, because the game needs to be sync'd to 40 cycles per second
void AgiEngine::inGameTimerUpdate() {
	uint32 curPlayTimeMilliseconds = inGameTimerGet();
	// ST V1's logical timer is the 50 Hz system timer divided by three.
	// Both its script speed and PSG rows count these 60 ms ticks.
	const uint32 tickMillis = getVersion() < 0x2000 && getPlatform() == Common::kPlatformAtariST ? 60 : 25;
	uint32 curPlayTimeCycles = curPlayTimeMilliseconds / tickMillis;
	// The original $399e interrupt advances both counters before returning to
	// game logic. Independent wall/audio clocks add a cycle to each sound loop.
	// Retain wall timing when the mixer is unavailable.
	if (getVersion() < 0x2000 && getPlatform() == Common::kPlatformAtariST && _sound)
		_sound->getAtariSTTimerTicks(curPlayTimeCycles);

	if (curPlayTimeCycles == _lastUsedPlayTimeInCycles) {
		// No difference, skip updating
		return;
	}

	// Increase passed cycles accordingly
	int32 playTimeCycleDelta = curPlayTimeCycles - _lastUsedPlayTimeInCycles;
	if (playTimeCycleDelta > 0) {
		_passedPlayTimeCycles += playTimeCycleDelta;
	}
	_lastUsedPlayTimeInCycles = curPlayTimeCycles;
	// Preserve cycle scheduling, but do not write the V2 clock into V1's
	// parser, direction, room-init and maximum-score variables (11-14).
	if (getVersion() < 0x2000)
		return;

	// Now calculate current play time in seconds
	if (_playTimeInSecondsAdjust) {
		// Apply adjust from setVarSecondsTrigger()
		if (curPlayTimeMilliseconds >= _playTimeInSecondsAdjust) {
			curPlayTimeMilliseconds -= _playTimeInSecondsAdjust;
		} else {
			curPlayTimeMilliseconds = 0;
		}
	}
	uint32 curPlayTimeSeconds = curPlayTimeMilliseconds / 1000;

	if (curPlayTimeSeconds == _lastUsedPlayTimeInSeconds) {
		// No difference, skip updating
		return;
	}

	int32 playTimeSecondsDelta = curPlayTimeSeconds - _lastUsedPlayTimeInSeconds;

	if (playTimeSecondsDelta > 0) {
		// Read and write to VM vars directly to avoid endless loop
		uint32 secondsLeft = playTimeSecondsDelta;
		byte   curSeconds = _game.vars[VM_VAR_SECONDS];
		byte   curMinutes = _game.vars[VM_VAR_MINUTES];
		byte   curHours = _game.vars[VM_VAR_HOURS];
		byte   curDays = _game.vars[VM_VAR_DAYS];

		// Add delta to VM variables
		if (secondsLeft >= 86400) {
			curDays += secondsLeft / 86400;
			secondsLeft = secondsLeft % 86400;
		}
		if (secondsLeft >= 3600) {
			curHours += secondsLeft / 3600;
			secondsLeft = secondsLeft % 3600;
		}
		if (secondsLeft >= 60) {
			curMinutes += secondsLeft / 60;
			secondsLeft = secondsLeft % 60;
		}
		curSeconds += secondsLeft;

		while (curSeconds > 59) {
			curSeconds -= 60;
			curMinutes++;
		}
		while (curMinutes > 59) {
			curMinutes -= 60;
			curHours++;
		}
		while (curHours > 23) {
			curHours -= 24;
			curDays++;
		}

		// directly set them
		_game.vars[VM_VAR_SECONDS] = curSeconds;
		_game.vars[VM_VAR_MINUTES] = curMinutes;
		_game.vars[VM_VAR_HOURS] = curHours;
		_game.vars[VM_VAR_DAYS] = curDays;
	}

	_lastUsedPlayTimeInSeconds = curPlayTimeSeconds;
}

void AgiEngine::decrypt(uint8 *mem, int len) {
	const uint8 *key = (getFeatures() & GF_AGDS) ? (const uint8 *)CRYPT_KEY_AGDS
	                                             : (const uint8 *)CRYPT_KEY_SIERRA;
	for (int i = 0; i < len; i++)
		*(mem + i) ^= *(key + (i % 11));
}

// WORKAROUND: Gold Rush runs a speed test to calculate how fast the in-game
// clock should advance at Fast and Fastest settings, based on CPU speed.
// The goal was to produce a real-time clock, even though it's really driven
// by game cycles. This test is incompatible with our speed throttling because
// it runs in Fastest mode and the results are based on running unthrottled.
// This causes an artificially poor test result, resulting in the clock running
// much too fast at Fast and Fastest speeds. On Apple II and Apple IIgs, there
// was no speed setting. GR ran unthrottled and the clock script was hard-coded
// with values based on the expected CPU speed. We add speed settings to these
// versions, so we need to replace these values and sync them with game speed.
// We fix all of this by overriding the cycles-per-clock-second variable with
// values that match the actual game speed. Fixes bugs #4147, #13910
void AgiEngine::goldRushClockTimeWorkaround_OnReadVar() {
	const byte grCyclesPerSecond[4] = {
		40, // Fastest: 40 game cycles per clock second
		20, // Fast:    20 game cycles per clock second
		10, // Normal:  10 game cycles per clock second
		6   // Slow:     6 game cycles per clock second
	};
	
	// Determine the correct number of game cycles per clock second
	byte cyclesPerSecond;
	switch (getPlatform()) {
	case Common::kPlatformApple2:
	case Common::kPlatformApple2GS:
		cyclesPerSecond = grCyclesPerSecond[MIN<byte>(_game.speedLevel, 3)];
		break;
	case Common::kPlatformDOS:
		setFlag(172, 0); // allow Fastest speed in version 3.0
		// fall through
	default:
		cyclesPerSecond = grCyclesPerSecond[MIN<byte>(getVar(VM_VAR_TIME_DELAY), 3)];
		break;
	}

	// When the changing speed, reset the cycle counter. The script
	// that resets the counter was removed from A2/A2GS versions.
	if (cyclesPerSecond != _game.vars[VM_VAR_GOLDRUSH_CYCLES_PER_SECOND]) {
		_game.vars[VM_VAR_GOLDRUSH_CYCLES_PER_SECOND] = cyclesPerSecond;
		_game.vars[VM_VAR_GOLDRUSH_CYCLE_COUNT] = 0;
	}
}

void AgiEngine::goldRushClockTimeWorkaround_OnWriteVar(byte oldValue) {
	// Ignore attempts from game scripts to set the cycles per second.
	// Apple II sets it to 10 on every cycle, and that would confuse
	// the change detection in goldRushClockTimeWorkaround_OnReadVar.
	_game.vars[VM_VAR_GOLDRUSH_CYCLES_PER_SECOND] = oldValue;
}

} // End of namespace Agi
