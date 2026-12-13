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

/*
 * Based on
 * WebVenture (c) 2010, Sean Kasun
 * https://github.com/mrkite/webventure, http://seancode.com/webventure/
 *
 * Used with explicit permission from the author
 */

#ifndef MACVENTURE_SOUND_H
#define MACVENTURE_SOUND_H

#include "macventure/amiga_samples.h"
#include "macventure/macventure.h"
#include "macventure/container.h"
#include "macventure/procedural_sound.h"
#include "macventure/sound_driver.h"
#include "macventure/sound_playback.h"

#include "common/file.h"
#include "common/hashmap.h"
#include "common/mutex.h"
#include "common/ptr.h"
#include "common/formats/json.h"

#include "audio/mixer.h"
#include "audio/audiostream.h"

namespace MacVenture {

enum SoundType {
	kSound00 = 0x00,
	kSound0c = 0x0c,
	kSound10 = 0x10,
	kSound12 = 0x12,
	kSound18 = 0x18,
	kSound1a = 0x1a,
	kSound1c = 0x1c,
	kSound44 = 0x44,
	kSound66 = 0x66,
	kSound6e = 0x6e,
	kSound70 = 0x70,
	kSound78 = 0x78,
	kSound7e = 0x7e
};

class SoundAsset {

public:
	SoundAsset(Container *container, ObjID id, AmigaSampleProfile profile = kAmigaSampleStandard);
	SoundAsset(Container *container, ObjID id, const Common::Array<byte> &sirenWave);
	SoundAsset(Container *container, ObjID id, Common::SeekableReadStream &score, uint rowTicks, uint fadeTicks, uint waveSize = 256, uint banks = 0, bool dejaVuProfile = false);
	~SoundAsset();

	bool play(Audio::Mixer *mixer, Audio::SoundHandle *soundHandle);
	bool prepare(MacVentureEngine *engine);
	uint32 getPlayLength() const;
	Common::JSONValue *decodedState(uint32 resourceBytes) const;
	const CustomSoundProfile *getCustomProfile() const { return _custom ? &_customProfile : nullptr; }

private:
	bool decodeAmigaMusic(Common::SeekableReadStream &stream, uint32 count, uint32 delay, AmigaSampleProfile profile);
	void decode10(Common::SeekableReadStream *stream);
	void decode12(Common::SeekableReadStream *stream);
	void decodeCustom(Common::SeekableReadStream *stream);
	void decode44(Common::SeekableReadStream *stream);
	void decode78(Common::SeekableReadStream *stream);
	void decode7e(Common::SeekableReadStream *stream);

private:

	Container *_container;
	ObjID _id;
	byte _amigaSampleVolume = 128;
	uint16 _amigaSamplePeriod = 0;

	Common::Array<byte> _data;
	uint32 _length;
	uint32 _frequency;
	bool _stereo;
	bool _sixteenBit;
	NoiseProfile _noise;
	bool _procedural;
	bool _custom;
	CustomSoundProfile _customProfile;
};

class SoundManager {
public:
	SoundManager(MacVentureEngine *engine, Audio::Mixer *mixer);
	~SoundManager();

	uint32 playSound(ObjID sound);
	/** Requires a live continuation; caller supplies duration and retries prior waits. */
	bool startConsoleFeedback(uint32 frames);
	bool isConsoleFeedbackPlaying() const;
	void stop();
	bool isPlaying() const;
	void cacheSound(ObjID sound);
	void service();
	void setPaused(bool paused);
	Common::JSONValue *diagnosticState() const;
	Common::JSONValue *decodedAssetsState();

private:
	SoundAsset *loadSound(ObjID sound);
	bool ensureLoaded(ObjID sound);
	static void timerCallback(void *reference);
	void serviceLocked(uint32 now);
	void stopLocked();
	void stopConsoleFeedbackLocked();
	void queuePCM(const Common::Array<byte> &pcm);
	void startStream();

private:

	Container *_container;
	Common::HashMap<ObjID, SoundAsset*> _assets;
	// Generated logical cues must not alias sampled resource indices.
	Common::HashMap<ObjID, SoundAsset *> _amigaEffects;
	Audio::SoundHandle _handle;
	Audio::SoundHandle _feedbackHandle;
	bool _hasFeedbackHandle = false;
	bool _hasHandle;
	Audio::Mixer *_mixer;
	MacVentureEngine *_engine;
	Common::Mutex _mutex;
	SoundCallbackClock _clock;
	CustomSoundDriver _driver;
	CustomSoundFifo _fifo;
	Common::ScopedPtr<Audio::QueuingAudioStream> _ownedStream;
	Audio::QueuingAudioStream *_stream;
	bool _streamStarted;
	bool _timerInstalled;
	bool _paused;
	ObjID _customAsset;
	uint32 _callbackCount;
	uint32 _randomCalls;
	uint32 _queuedSamples;
	uint32 _prebufferSamples;
	uint32 _tailSamples;
	uint32 _startSamplePhase;
};
} // End of namespace MacVenture

#endif
