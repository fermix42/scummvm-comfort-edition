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

#include "macventure/sound.h"
#include "macventure/amiga_music.h"
#include "macventure/amiga_feedback_stream.h"
#include "macventure/amiga_audio_filter.h"
#include "macventure/amiga_tones.h"
#include "macventure/amiga_siren.h"
#include "macventure/fourtones.h"
#include "macventure/sampled_sound.h"

#include "audio/mixer.h"
#include "audio/audiostream.h"
#include "audio/decoders/raw.h"
#include "common/system.h"
#include "common/file.h"
#include "common/timer.h"

#include <math.h>

namespace MacVenture {

/** Retain the sample-period fraction instead of rounding to integer Hz. */
class AmigaSampleStream : public Audio::AudioStream {
public:
	// The cached SoundAsset owns data and outlives its active mixer handle.
	AmigaSampleStream(const byte *data, uint32 length, uint16 period, int rate) : _data(data), _length(length), _rate(rate), _stepDenominator(uint64(period) * rate),
																				  _position(0), _fraction(0), _filter(rate) {}

	int readBuffer(int16 *buffer, const int numSamples) override {
		int written = 0;
		while (written < numSamples && _position < _length) {
			const int32 current = (int32(_data[_position]) - 128) * 256;
			const int32 next = (int32(_data[MIN(_position + 1, _length - 1)]) - 128) * 256;
			const int32 interpolated = current + int64(next - current) * int64(_fraction) / int64(_stepDenominator);
			buffer[written++] = _filter.process(interpolated);
			_fraction += 3579545;
			_position += uint32(_fraction / _stepDenominator);
			_fraction %= _stepDenominator;
		}
		return written;
	}

	bool isStereo() const override { return false; }
	bool endOfData() const override { return _position >= _length; }
	int getRate() const override { return _rate; }

private:
	const byte *_data;
	const uint32 _length;
	const int _rate;
	const uint64 _stepDenominator;
	uint32 _position;
	uint64 _fraction;
	AmigaAudioFilter _filter;
};

// SoundManager
SoundManager::SoundManager(MacVentureEngine *engine, Audio::Mixer *mixer) {
	_engine = engine;
	_container = nullptr;
	Common::Path filename = engine->getFilePath(kSoundPathID);
	_container = new Container(filename, engine->isAmiga());
	_mixer = mixer;
	_hasHandle = false;
	_stream = nullptr;
	_streamStarted = false;
	_paused = false;
	_customAsset = 0;
	_callbackCount = _randomCalls = _queuedSamples = _tailSamples = 0;
	_startSamplePhase = 0;
	const uint rate = MAX<uint>(1, _mixer->getOutputRate());
	// Cover one mixer request, one device callback and the timer's 10 ms resolution.
	_prebufferSamples = uint32((uint64(_mixer->getOutputBufSize()) * 22257 + rate - 1) / rate) + 371 + 223;
	const uint32 now = g_system->getMillis(true);
	_clock.advance(now);
	_fifo.skipFrames(uint32(uint64(now) * 24480 / 407000));
	_timerInstalled = g_system->getTimerManager()->installTimerProc(timerCallback, 1000, this, "MacVentureCustomSound");
	debugC(1, kMVDebugSound, "Created sound manager with file %s", filename.toString().c_str());
}

SoundManager::~SoundManager() {
	if (_timerInstalled)
		g_system->getTimerManager()->removeTimerProc(timerCallback);
	stop();
	if (_container)
		delete _container;

	Common::HashMap<ObjID, SoundAsset*>::iterator it;
	Common::HashMap<ObjID, SoundAsset*>::iterator end = _assets.end();
	for (it = _assets.begin(); it != end; it++) {
		delete it->_value;
	}
	for (auto &asset : _amigaEffects)
		delete asset._value;
}

uint32 SoundManager::playSound(ObjID sound) {
	const bool dejaVuAmiga = _engine->isAmiga() && _engine->isDejaVu();
	if (dejaVuAmiga && (sound == 1 || sound == 2))
		debugC(1, kMVDebugSound, "Play sound %u (tone metadata)", uint(sound));
	else
		debugC(1, kMVDebugSound, "Play sound %u (resource %u)", uint(sound), uint(dejaVuAmiga ? amigaSampleResource(sound, kAmigaSampleDejaVu) : sound));
	SoundAsset *asset = loadSound(sound);
	if (!asset)
		return 0;
	Common::StackLock lock(_mutex);
	serviceLocked(g_system->getMillis(true));
	stopLocked();
	const CustomSoundProfile *profile = asset->getCustomProfile();
	if (profile) {
		if (!_timerInstalled)
			return 0;
		_customAsset = sound;
		_callbackCount = _randomCalls = _queuedSamples = _tailSamples = 0;
		_fifo.clear();
		_startSamplePhase = _fifo.samplePhase();
		auto randomWord = [this]() {
			++_randomCalls;
			return _engine->randomWordForSound();
		};
		if (!_driver.start(*profile, randomWord))
			return 0;
		_ownedStream.reset(Audio::makeQueuingAudioStream(22257, false));
		_stream = _ownedStream.get();
		_streamStarted = false;
		return 0;
	}
	if (!asset->prepare(_engine))
		return 0;
	if (asset->play(_mixer, &_handle))
		_hasHandle = true;
	return asset->getPlayLength();
}

void SoundManager::stop() {
	Common::StackLock lock(_mutex);
	serviceLocked(g_system->getMillis(true));
	stopLocked();
}

bool SoundManager::startConsoleFeedback(uint32 frames) {
	Common::StackLock lock(_mutex);
	if (!_engine->isAmiga() || !_engine->needsClickToContinue() || _engine->isWaitingForSound() || !frames || (_hasFeedbackHandle && _mixer->isSoundHandleActive(_feedbackHandle)))
		return false;
	const int rate = _mixer->getOutputRate();
	if (rate <= 0)
		return false;
	const bool priorActive = _driver.isActive() || _stream || (_hasHandle && _mixer->isSoundHandleActive(_handle));
	if (priorActive) {
		if (_engine->isDejaVu2() || _engine->isShadowgate())
			return false;
		stopLocked();
	}
	Audio::AudioStream *stream = new AmigaFeedbackStream(_engine->isDejaVu(), rate, frames, true);
	_mixer->playStream(Audio::Mixer::kPlainSoundType, &_feedbackHandle, stream, -1,
					   Audio::Mixer::kMaxChannelVolume, 0, DisposeAfterUse::YES);
	_hasFeedbackHandle = _mixer->isSoundHandleActive(_feedbackHandle);
	if (_hasFeedbackHandle && _paused)
		_mixer->pauseHandle(_feedbackHandle, true);
	return _hasFeedbackHandle;
}

bool SoundManager::isConsoleFeedbackPlaying() const {
	Common::StackLock lock(_mutex);
	return _hasFeedbackHandle && _mixer->isSoundHandleActive(_feedbackHandle);
}

void SoundManager::stopConsoleFeedbackLocked() {
	if (_hasFeedbackHandle)
		_mixer->stopHandle(_feedbackHandle);
	_hasFeedbackHandle = false;
}

void SoundManager::stopLocked() {
	stopConsoleFeedbackLocked();
	_driver.stop();
	if (_hasHandle)
		_mixer->stopHandle(_handle);
	_stream = nullptr;
	_ownedStream.reset();
	_streamStarted = false;
	_hasHandle = false;
}

bool SoundManager::isPlaying() const {
	Common::StackLock lock(_mutex);
	return _driver.isActive() || _stream || (_hasHandle && _mixer->isSoundHandleActive(_handle)) ||
		   (_hasFeedbackHandle && _mixer->isSoundHandleActive(_feedbackHandle));
}

void SoundManager::timerCallback(void *reference) {
	static_cast<SoundManager *>(reference)->service();
}

void SoundManager::service() {
	Common::StackLock lock(_mutex);
	serviceLocked(g_system->getMillis(true));
}

void SoundManager::setPaused(bool paused) {
	Common::StackLock lock(_mutex);
	serviceLocked(g_system->getMillis(true));
	_paused = paused;
	if (_hasFeedbackHandle)
		_mixer->pauseHandle(_feedbackHandle, paused);
}

void SoundManager::queuePCM(const Common::Array<byte> &pcm) {
	if (pcm.empty())
		return;
	byte *owned = static_cast<byte *>(malloc(pcm.size()));
	if (!owned)
		error("MacVenture: Unable to allocate custom sound buffer");
	memcpy(owned, pcm.data(), pcm.size());
	_stream->queueBuffer(owned, pcm.size(), DisposeAfterUse::YES, Audio::FLAG_16BITS | Audio::FLAG_LITTLE_ENDIAN);
	_queuedSamples += pcm.size() / 2;
}

void SoundManager::startStream() {
	_mixer->playStream(Audio::Mixer::kPlainSoundType, &_handle, _stream, -1,
					   Audio::Mixer::kMaxChannelVolume, 0, DisposeAfterUse::NO);
	_streamStarted = true;
	_hasHandle = _mixer->isSoundHandleActive(_handle);
}

void SoundManager::serviceLocked(uint32 now) {
	uint32 due = _clock.advance(now);
	if (_paused || !_driver.isActive()) {
		_fifo.skipFrames(due);
		return;
	}
	auto randomWord = [this]() {
		++_randomCalls;
		return _engine->randomWordForSound();
	};
	while (due && _driver.isActive()) {
		--due;
		Common::Array<byte> writes, pcm;
		_driver.nextFrame(randomWord, writes);
		++_callbackCount;
		if (!_fifo.queue(writes)) {
			warning("MacVenture: Custom sound FIFO overflow");
			stopLocked();
			return;
		}
		_fifo.renderFrame(pcm);
		queuePCM(pcm);
		if (!_driver.isActive()) {
			_tailSamples = _fifo.remaining();
			_fifo.drain(pcm);
			queuePCM(pcm);
		}
		if (!_streamStarted && (_queuedSamples >= _prebufferSamples || !_driver.isActive()))
			startStream();
		if (!_driver.isActive()) {
			_stream->finish();
			_stream = nullptr;
		}
	}
	_fifo.skipFrames(due);
}

Common::JSONValue *SoundManager::diagnosticState() const {
	Common::StackLock lock(_mutex);
	Common::JSONObject state;
	state["custom_active"] = new Common::JSONValue(_driver.isActive());
	state["asset"] = new Common::JSONValue((long long)_customAsset);
	state["callbacks"] = new Common::JSONValue((long long)_callbackCount);
	state["rng_calls"] = new Common::JSONValue((long long)_randomCalls);
	state["rng_seed"] = new Common::JSONValue((long long)_engine->getRandomSeed());
	state["queued_samples"] = new Common::JSONValue((long long)_queuedSamples);
	state["prebuffer_samples"] = new Common::JSONValue((long long)_prebufferSamples);
	state["tail_samples"] = new Common::JSONValue((long long)_tailSamples);
	state["start_sample_phase"] = new Common::JSONValue((long long)_startSamplePhase);
	state["fifo_remaining"] = new Common::JSONValue((long long)_fifo.remaining());
	state["stream_started"] = new Common::JSONValue(_streamStarted);
	state["paused"] = new Common::JSONValue(_paused);
	return new Common::JSONValue(state);
}

Common::JSONValue *SoundManager::decodedAssetsState() {
	Common::StackLock lock(_mutex);
	if (!_engine->isAmiga() || !_container || _container->getItemCount() > 4096)
		return nullptr;
	Common::JSONArray assets;
	for (uint i = 0; i < _container->getItemCount(); ++i) {
		ensureLoaded(i);
		Common::JSONValue *state = _assets[i]->decodedState(_container->getItemByteSize(i));
		assets.push_back(state);
	}
	Common::JSONObject result;
	result["ok"] = new Common::JSONValue(true);
	result["assets"] = new Common::JSONValue(assets);
	return new Common::JSONValue(result);
}

void SoundManager::cacheSound(ObjID sound) {
	loadSound(sound);
}

SoundAsset *SoundManager::loadSound(ObjID sound) {
	const bool embeddedScore = _engine->isAmiga() && ((_engine->isDejaVu() && sound == 2) || (_engine->isUninvited() && sound == 11));
	if (embeddedScore) {
		if (!_amigaEffects.contains(sound)) {
			Common::File score;
			if (!score.open("embedded-score")) {
				warning("Amiga MacVenture: Missing embedded score for sound %u", uint(sound));
				return nullptr;
			}
			const bool dejaVu = _engine->isDejaVu();
			// Uninvited assigns source banks 0, 1, 2, 2 to its four voices.
			const uint banks = dejaVu ? 0 : (1U << 6) | (2U << 8) | (2U << 10);
			_amigaEffects[sound] = new SoundAsset(_container, sound, score, dejaVu ? 5 : 3, dejaVu ? 1 : 2, dejaVu ? 256 : 768, banks, dejaVu);
		}
		return _amigaEffects[sound];
	}
	if (_engine->isAmiga() && _engine->isDejaVu()) {
		if (sound == 1) {
			if (!_amigaEffects.contains(sound)) {
				Common::File waveform;
				if (!waveform.open("siren-wave") || waveform.size() != 2) {
					warning("Amiga MacVenture: Missing siren waveform");
					return nullptr;
				}
				Common::Array<byte> wave;
				wave.resize(2);
				if (waveform.read(wave.data(), wave.size()) != wave.size())
					return nullptr;
				_amigaEffects[sound] = new SoundAsset(_container, sound, wave);
			}
			return _amigaEffects[sound];
		}
		sound = amigaSampleResource(sound, kAmigaSampleDejaVu);
	}
	return ensureLoaded(sound) ? _assets[sound] : nullptr;
}

bool SoundManager::ensureLoaded(ObjID sound) {
	if (sound >= _container->getItemCount()) {
		warning("MacVenture: Invalid sound asset %u", sound);
		return false;
	}
	if (!_assets.contains(sound))
		_assets[sound] = new SoundAsset(_container, sound, _engine->isDejaVu() ? kAmigaSampleDejaVu : _engine->isDejaVu2()  ? kAmigaSampleDejaVu2
																								  : _engine->isShadowgate() ? kAmigaSampleShadowgate
																															: kAmigaSampleStandard);
	return true;
}

SoundAsset::SoundAsset(Container *container, ObjID id, AmigaSampleProfile profile) : _container(container), _id(id), _length(0), _frequency(1), _stereo(false), _sixteenBit(false), _procedural(false), _custom(false) {
	if (_container->getItemByteSize(_id) == 0)
		warning("Trying to load an empty sound asset (%d).", _id);

	Common::SeekableReadStream *stream = _container->getItem(_id);

	if (_container->isAmiga()) {
		_amigaSampleVolume = amigaSampleMixerVolume(profile);
		if (stream->size() < 8 || stream->size() > 16 * 1024 * 1024) {
			delete stream;
			return;
		}
		const uint32 encoding = stream->readUint32BE();
		const uint32 count = stream->readUint32BE();
		if (encoding == 3 || encoding == 4) {
			if (!decodeAmigaMusic(*stream, count, encoding, profile))
				warning("Amiga MacVenture: Invalid music resource %u", _id);
			delete stream;
			return;
		}
		const uint16 encodedPeriod = encoding & 0x7fff;
		if (!count || count != uint64(stream->size()) - 8 || encodedPeriod < 16) {
			warning("Amiga MacVenture: Unsupported or invalid sample %u", _id);
			delete stream;
			return;
		}
		const uint16 period = amigaSamplePlaybackPeriod(encodedPeriod, profile, _id);
		_frequency = 3579545 / period;
		_amigaSamplePeriod = period;
		if (!(encoding & 0x80000000)) {
			_data.resize(count);
			stream->read(_data.data(), count);
		} else {
			Common::File tables;
			byte values[32];
			if (!tables.open("audio-tables") || tables.read(values, sizeof(values)) != sizeof(values)) {
				warning("Amiga MacVenture: Missing audio decoder tables");
				delete stream;
				return;
			}
			_data.resize(count * 2);
			for (uint i = 0; i < _data.size(); ++i)
				_data[i] = 0;
			const bool quantized = (encoding & 0x20000000) != 0;
			uint index = 0;
			byte sample = 0;
			if (!quantized) {
				sample = stream->readByte();
				_data[index++] = sample;
			}
			while (stream->pos() < stream->size()) {
				const byte packed = stream->readByte();
				const uint nibbles[] = {quantized ? uint(packed >> 4) : uint(packed & 15), quantized ? uint(packed & 15) : uint(packed >> 4)};
				for (uint nibble : nibbles) {
					if (index >= _data.size())
						break;
					sample = quantized ? values[16 + nibble] : byte(sample + int8(values[nibble]));
					_data[index++] = sample;
				}
			}
		}
		_data.resize(amigaSamplePlaybackLength(_data.size(), profile));
		for (byte &sample : _data)
			sample ^= 0x80;
		_length = _data.size();
		delete stream;
		return;
	}

	stream->seek(5, SEEK_SET);
	SoundType type = (SoundType)stream->readByte();
	debugC(2, kMVDebugSound, "Decoding sound of type %x", type);
	switch(type) {
	case kSound66:
	case kSound6e:
	case kSound70:
		_procedural = readNoiseProfile(*stream, _container->getItemByteSize(_id), _noise);
		if (!_procedural)
			warning("MacVenture: Invalid procedural sound asset %u", _id);
		break;
	case kSound0c:
	case kSound00:
	case kSound1c:
		if (decodeFourTone(*stream, _container->getItemByteSize(_id), _data))
			_frequency = 22254;
		else
			warning("MacVenture: Invalid four-voice sound asset %u", _id);
		break;
	case kSound10:
		decode10(stream);
		break;
	case kSound12:
		decode12(stream);
		break;
	case kSound18:
	case kSound1a:
		decodeCustom(stream);
		break;
	case kSound44:
		decode44(stream);
		break;
	case kSound78:
		decode78(stream);
		break;
	case kSound7e:
		decode7e(stream);
		break;
	default:
		warning("Unrecognized sound type: %x", type);
		break;
	}

	_length = _data.size();
	if (!_frequency) {
		warning("MacVenture: Invalid sound frequency for asset %u", _id);
		_data.clear();
		_length = 0;
		_frequency = 1;
	}
	delete stream;
}

SoundAsset::SoundAsset(Container *container, ObjID id, const Common::Array<byte> &sirenWave) : _container(container), _id(id), _length(0), _frequency(22050), _stereo(true), _sixteenBit(true), _procedural(false), _custom(false) {
	if (renderAmigaSiren(sirenWave, _data))
		_length = _data.size();
	else
		warning("Amiga MacVenture: Invalid siren waveform for sound %u", uint(id));
}

SoundAsset::SoundAsset(Container *container, ObjID id, Common::SeekableReadStream &score, uint rowTicks, uint fadeTicks, uint waveSize, uint banks, bool dejaVuProfile) : _container(container), _id(id), _length(0), _frequency(22050), _stereo(true), _sixteenBit(true), _procedural(false), _custom(false) {
	if (renderAmigaEmbeddedScore(score, rowTicks, fadeTicks, _data, waveSize, banks, dejaVuProfile))
		_length = _data.size();
	else
		warning("Amiga MacVenture: Invalid embedded score for sound %u", uint(id));
}

bool SoundAsset::decodeAmigaMusic(Common::SeekableReadStream &stream, uint32 count, uint32 delay, AmigaSampleProfile profile) {
	if (count < 4 || count > 65536 || count % 4 || uint64(count) + 8 != uint64(stream.size()))
		return false;
	Common::File metadata;
	if (!metadata.open("music-parameters") || metadata.size() != 26)
		return false;
	uint16 periods[12];
	for (uint i = 0; i < 12; ++i) {
		periods[i] = metadata.readUint16BE();
		if (periods[i] < 100 || periods[i] > 1000)
			return false;
	}
	const uint alternateBanks = metadata.readUint16BE();
	uint waveID = 0, banks = 12;
	uint32 ticks = delay;
	if (profile == kAmigaSampleDejaVu2 && (_id == 4 || _id == 8)) {
		waveID = _id == 4 ? 20 : 21;
		if (_id == 8) {
			banks = alternateBanks;
			++ticks;
		}
	} else if (profile == kAmigaSampleShadowgate && (_id == 15 || _id == 18)) {
		waveID = _id == 15 ? 24 : 23;
		if (_id == 18)
			banks = alternateBanks;
	} else {
		return false;
	}
	if (!waveID || waveID == _id || waveID >= _container->getItemCount() || !ticks || ticks > 60)
		return false;
	Common::ScopedPtr<Common::SeekableReadStream> waveform(_container->getItem(waveID));
	if (!waveform || waveform->size() < 264 || waveform->size() > 1032)
		return false;
	const uint32 waveEncoding = waveform->readUint32BE();
	const uint32 waveCount = waveform->readUint32BE();
	if (waveEncoding & 0x80000000 || waveCount % 256 || waveCount < 256 || waveCount > 1024 || waveCount + 8 != waveform->size())
		return false;
	Common::Array<byte> wave, notes;
	wave.resize(waveCount);
	notes.resize(count);
	if (waveform->read(wave.data(), wave.size()) != wave.size() || stream.read(notes.data(), notes.size()) != notes.size())
		return false;
	if (!renderAmigaMusic(notes, wave, periods, banks, ticks, _data))
		return false;
	_stereo = true;
	_sixteenBit = true;
	_frequency = 22050;
	_length = _data.size();
	return true;
}

Common::JSONValue *SoundAsset::decodedState(uint32 resourceBytes) const {
	Common::JSONObject state;
	state["resource_bytes"] = new Common::JSONValue((long long)resourceBytes);
	state["id"] = new Common::JSONValue((long long)_id);
	state["decoded_bytes"] = new Common::JSONValue((long long)_data.size());
	state["sample_rate"] = new Common::JSONValue((long long)_frequency);
	state["stereo"] = new Common::JSONValue(_stereo);
	state["milliseconds"] = new Common::JSONValue((long long)getPlayLength());
	return new Common::JSONValue(state);
}

SoundAsset::~SoundAsset() {
	debugC(3, kMVDebugSound, "~SoundAsset(%d)", _id);
}

bool SoundAsset::prepare(MacVentureEngine *engine) {
	if (!_procedural)
		return true;
	if (!engine || !generateNoise(_noise, [engine]() { return engine->randomWordForSound(); }, _data))
		return false;
	_length = _data.size();
	_frequency = uint32((uint64(_noise.rate) * 22254) >> 16);
	return _frequency != 0;
}

bool SoundAsset::play(Audio::Mixer *mixer, Audio::SoundHandle *soundHandle) {
	if (_data.size() == 0) {
		return false;
	}
	const byte flags = byte((_sixteenBit ? Audio::FLAG_16BITS | Audio::FLAG_LITTLE_ENDIAN : Audio::FLAG_UNSIGNED) | (_stereo ? Audio::FLAG_STEREO : 0));
	Audio::AudioStream *sound;
	if (_amigaSamplePeriod)
		sound = new AmigaSampleStream(_data.data(), _length, _amigaSamplePeriod, MAX<uint>(1, mixer->getOutputRate()));
	else
		sound = Audio::makeRawStream(&_data.front(), _length, _frequency, flags, DisposeAfterUse::NO);
	const bool amigaSample = _container->isAmiga() && !_stereo;
	mixer->playStream(Audio::Mixer::kPlainSoundType, soundHandle, sound, -1, amigaSample ? _amigaSampleVolume : Audio::Mixer::kMaxChannelVolume, 0);
	return true;
}

uint32 SoundAsset::getPlayLength() const {
	if (_amigaSamplePeriod)
		return uint64(_length) * _amigaSamplePeriod * 1000 / 3579545;
	// Transform to milliseconds
	return uint64(_length) * 1000 / (uint64(_frequency) * (_stereo ? 2 : 1) * (_sixteenBit ? 2 : 1));
}

void SoundAsset::decode10(Common::SeekableReadStream *stream) {
	if (stream->size() < 0x1b2 || stream->size() > 16 * 1024 * 1024)
		return;
	Common::Array<byte> resource;
	resource.resize(stream->size());
	stream->seek(0);
	SampledSoundData decoded;
	if (stream->read(resource.data(), resource.size()) != resource.size() || !decodeSound10Samples(resource, decoded)) {
		warning("MacVenture: Invalid packed sound asset %u", _id);
		return;
	}
	_data = decoded.samples;
	_frequency = uint32((uint64(decoded.rateFixed) * 22100) >> 16);
}

void SoundAsset::decode12(Common::SeekableReadStream *stream) {
	warning("Decode sound 0x12 untested");
	if (stream->size() < 0xe4)
		return;
	stream->seek(0xc, SEEK_SET);
	uint32 repeat = stream->readUint16BE();
	stream->seek(0x34, SEEK_SET);
	const int32 base = 0x34 + stream->readSint16BE();
	if (base < 0 || uint64(base) + 10 > uint64(stream->size()))
		return;
	stream->seek(base, SEEK_SET);
	const uint32 declaredLength = stream->readUint32BE();
	if (declaredLength < 6)
		return;
	_length = declaredLength - 6;
	if (uint64(base) + 10 + _length > uint64(stream->size()) || uint64(_length) * repeat > 16 * 1024 * 1024)
		return;
	stream->readUint16BE();
	_frequency = (stream->readUint32BE() * 22100 / 0x10000);
	stream->seek(0xe2, SEEK_SET);
	const int32 scales = 0xe2 + stream->readSint16BE();
	if (scales < 0 || uint64(scales) + repeat * 2 > uint64(stream->size()))
		return;
	for (uint i = 0; i < repeat; i++) {
		stream->seek(scales + i * 2, SEEK_SET);
		uint32 scale = stream->readUint16BE();
		stream->seek(base + 0xa, SEEK_SET);
		for (uint j = 0; j < _length; j++) {
			byte ch = stream->readByte();
			if (ch & 0x80) {
				ch -= 0x80;
				uint32 env = ch * scale;
				ch = (env >> 8) & 0xff;
				if (ch & 0x80) {
					ch = 0x7f;
				}
				ch += 0x80;
			} else {
				ch = (ch ^ 0xff) + 1;
				ch -= 0x80;
				uint32 env = ch * scale;
				ch = (env >> 8) & 0xff;
				if (ch & 0x80) {
					ch = 0x7f;
				}
				ch += 0x80;
				ch = (ch ^ 0xff) + 1;
			}
			_data.push_back(ch);
		}
	}
}

void SoundAsset::decodeCustom(Common::SeekableReadStream *stream) {
	if (stream->size() < 6 || stream->size() > 16 * 1024 * 1024)
		return;
	Common::Array<byte> resource;
	resource.resize(uint32(stream->size()));
	stream->seek(0);
	if (stream->read(resource.data(), resource.size()) != resource.size())
		return;
	_custom = decodeCustomSoundProfile(resource, _customProfile);
	if (!_custom)
		warning("MacVenture: Invalid custom sound asset %u", _id);
}

void SoundAsset::decode44(Common::SeekableReadStream *stream) {
	stream->seek(0x5e, SEEK_SET);
	_length = stream->readUint32BE();
	_frequency = (stream->readUint32BE() * 22100 / 0x10000);
	for (uint i = 0; i < _length; i++) {
		_data.push_back(stream->readByte());
	}
}

void SoundAsset::decode78(Common::SeekableReadStream *stream) {
	Common::Array<byte> wavtable;
	stream->seek(0xba, SEEK_SET);
	for (uint i = 0; i < 16; i++) {
		wavtable.push_back(stream->readByte());
	}
	//Unused
	stream->readUint32BE();
	_length = stream->readUint32BE();
	_frequency = (stream->readUint32BE() * 22100 / 0x10000);
	byte ch = 0;
	for (uint i = 0; i < _length; i++) {
		if (i & 1) {
			ch <<= 4;
		} else {
			ch = stream->readByte();
		}
		_data.push_back(wavtable[(ch >> 4) & 0xf]);
	}
}

void SoundAsset::decode7e(Common::SeekableReadStream *stream) {
	Common::Array<byte> wavtable;
	stream->seek(0xc2, SEEK_SET);
	for (uint i = 0; i < 16; i++) {
		wavtable.push_back(stream->readByte());
	}
	//Unused
	stream->readUint32BE();
	_length = stream->readUint32BE();
	_frequency = (stream->readUint32BE() * 22100 / 0x10000);
	uint32 last = 0x80;
	byte ch = 0;
	for (uint i = 0; i < _length; i++) {
		if (i & 1) {
			ch <<= 4;
		} else {
			ch = stream->readByte();
		}
		last += wavtable[(ch >> 4) & 0xf];
		_data.push_back(last & 0xff);
	}
}

} //End of namespace MacVenture
