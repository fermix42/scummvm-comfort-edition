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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "macventure/about.h"
#include "macventure/about_music.h"
#include "macventure/about_dejavu2.h"
#include "macventure/about_fragments.h"

#include "audio/decoders/raw.h"
#include "audio/audiostream.h"
#include "common/endian.h"
#include "common/events.h"
#include "common/macresman.h"
#include "common/ptr.h"
#include "common/formats/json.h"
#include "common/system.h"
#include "image/pict.h"
#include "macventure/image.h"
#include "macventure/macventure.h"

namespace MacVenture {

AboutPlayer::AboutPlayer(MacVentureEngine *engine, Common::MacResManager &resources,
						 Graphics::ManagedSurface &screen, const Graphics::Font &font) : _engine(engine), _resources(resources), _screen(screen), _font(font), _background(nullptr),
																						 _deadline(0), _instructions(0), _dismissed(false), _hasSoundHandle(false),
																						 _nextSoundMarker(0), _pendingSoundMarkers(0), _soundStart(0) {
}

AboutPlayer::~AboutPlayer() {
	stopSound();
	for (auto &entry : _bitmaps)
		delete entry._value;
}

bool AboutPlayer::readWord(uint32 &position, uint16 &value) {
	if (position > _program.size() || _program.size() - position < 2)
		return false;
	value = READ_BE_UINT16(&_program[position]);
	position += 2;
	return true;
}

bool AboutPlayer::readRelative(uint32 &position, uint32 &target) {
	const uint32 base = position;
	uint16 displacement;
	if (!readWord(position, displacement))
		return false;
	const int64 address = int64(base) + int16(displacement);
	if (address < 0 || uint64(address) >= _program.size())
		return false;
	target = uint32(address);
	return true;
}

bool AboutPlayer::loadBitmaps(uint32 table) {
	for (uint i = 0; i < 64; ++i) {
		const uint32 entry = table;
		uint16 displacement, resource;
		if (!readWord(table, displacement) || !readWord(table, resource))
			return false;
		if (resource == 0xFFFF)
			return true;
		const int64 address = int64(entry) + int16(displacement);
		if (address < 0 || uint64(address) >= _program.size())
			return false;
		const uint32 key = uint32(address);
		if (_bitmaps.contains(key))
			continue;
		Common::SeekableReadStream *stream = _resources.getResource(MKTAG('P', 'P', 'I', 'C'), resource);
		if (!stream)
			return false;
		ImageAsset image(stream);
		if (image.getWidth() <= 0 || image.getHeight() <= 0 || image.getWidth() > 1024 || image.getHeight() > 1024)
			return false;
		Bitmap *bitmap = new Bitmap();
		bitmap->pixels.create(image.getWidth(), image.getHeight(), _screen.format);
		bitmap->pixels.clear(kColorWhite);
		image.blitInto(&bitmap->pixels, 0, 0, kBlitDirect);
		_bitmaps[key] = bitmap;
	}
	return false;
}

bool AboutPlayer::poll(bool allowDismiss) {
	Common::Event event;
	while (_engine->getEventManager()->pollEvent(event)) {
		if (event.type == Common::EVENT_QUIT || event.type == Common::EVENT_RETURN_TO_LAUNCHER) {
			_engine->requestQuit();
			return false;
		}
		if (allowDismiss && (event.type == Common::EVENT_LBUTTONDOWN || event.type == Common::EVENT_KEYDOWN)) {
			if (_uninvited && (_phase == 1 || _phase == 4)) {
				if (_deferredEvents.size() == 64)
					_deferredEvents.remove_at(0);
				_deferredEvents.push_back(event);
				continue;
			}
			if (_uninvited && _phase == 5)
				continue;
			_dismissed = true;
			return false;
		}
		if (_uninvited && _phase == 4 && event.type == Common::EVENT_LBUTTONUP) {
			if (_deferredEvents.size() == 64)
				_deferredEvents.remove_at(0);
			_deferredEvents.push_back(event);
		}
	}
	return !_engine->shouldQuit();
}

bool AboutPlayer::waitUntil(uint32 time) {
	while (int32(g_system->getMillis() - time) < 0) {
		if (!poll())
			return false;
		g_system->updateScreen();
		g_system->delayMillis(5);
	}
	return poll();
}

bool AboutPlayer::present() {
	if (!_buffer.w || !_buffer.h)
		return false;
	for (int y = 0; y < _buffer.h; ++y) {
		for (int x = 0; x < _buffer.w; ++x) {
			if (_damage[y * _buffer.w + x]) {
				_screen.setPixel(_origin.x + x, _origin.y + y, _buffer.getPixel(x, y));
				_damage[y * _buffer.w + x] = 0;
			}
		}
	}
	const Common::Rect frame(_origin.x - 1, _origin.y - 1, _origin.x + _buffer.w + 1, _origin.y + _buffer.h + 1);
	_screen.frameRect(frame, kColorBlack);
	g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, _screen.w, _screen.h);
	g_system->updateScreen();
	return poll();
}

bool AboutPlayer::drawBitmap(uint32 key, uint16 mode) {
	if (!_bitmaps.contains(key) || !_buffer.w || mode > 1)
		return false;
	const Bitmap &bitmap = *_bitmaps[key];
	Common::Rect target(bitmap.position.x, bitmap.position.y,
						bitmap.position.x + bitmap.pixels.w, bitmap.position.y + bitmap.pixels.h);
	target.clip(_buffer.getBounds());
	for (int y = target.top; y < target.bottom; ++y) {
		for (int x = target.left; x < target.right; ++x) {
			if (!_clip[y * _buffer.w + x])
				continue;
			_damage[y * _buffer.w + x] = 1;
			const byte pixel = bitmap.pixels.getPixel(x - bitmap.position.x, y - bitmap.position.y);
			if (!mode || pixel == kColorBlack)
				_buffer.setPixel(x, y, pixel);
		}
	}
	return true;
}

bool AboutPlayer::restoreBitmap(uint32 key) {
	if (!_background || !_bitmaps.contains(key))
		return false;
	const Bitmap &bitmap = *_bitmaps[key];
	Common::Rect rectangle(bitmap.position.x, bitmap.position.y,
						   bitmap.position.x + bitmap.pixels.w, bitmap.position.y + bitmap.pixels.h);
	rectangle.clip(_buffer.getBounds());
	for (int y = rectangle.top; y < rectangle.bottom; ++y) {
		for (int x = rectangle.left; x < rectangle.right; ++x) {
			if (_clip[y * _buffer.w + x]) {
				_buffer.setPixel(x, y, _background->pixels.getPixel(x, y));
				_damage[y * _buffer.w + x] = 1;
			}
		}
	}
	return true;
}

void AboutPlayer::changeClip(uint16 operation, const Common::Rect &rectangle) {
	for (int y = 0; y < _buffer.h; ++y) {
		for (int x = 0; x < _buffer.w; ++x) {
			byte &value = _clip[y * _buffer.w + x];
			const bool inside = rectangle.contains(x, y);
			switch (operation) {
			case 12:
				value = 1;
				break;
			case 13:
				value = inside;
				break;
			case 14:
				value = value && inside;
				break;
			case 15:
				value = value || inside;
				break;
			case 16:
				value = value && !inside;
				break;
			}
		}
	}
}

void AboutPlayer::stopSound() {
	if (_hasEffectHandle)
		_engine->_mixer->stopHandle(_effectHandle);
	_hasEffectHandle = false;
	_effectSamples.clear();
	if (_hasSoundHandle)
		_engine->_mixer->stopHandle(_soundHandle);
	_hasSoundHandle = false;
	_samples.clear();
	_soundMarkers.clear();
	_nextSoundMarker = _pendingSoundMarkers = 0;
}

bool AboutPlayer::startSound(uint32 notes, const Common::Array<uint32> &waves, uint32 rateTable) {
	stopSound();
	if (waves.size() != 1 && waves.size() != 4)
		return false;
	for (uint32 wave : waves) {
		if (wave > _program.size() || _program.size() - wave < 256)
			return false;
	}
	Common::Array<byte> music = _program;
	uint32 phases[4] = {0, 0, 0, 0};
	uint32 ticks = 0;
	bool terminated = false;
	for (uint instructions = 0; instructions < 65536; ++instructions) {
		if (notes >= music.size())
			return false;
		uint32 duration = music[notes++];
		if (duration == 0xFC) {
			_soundMarkers.push_back(ticks);
			continue;
		}
		if (duration == 0xFF) {
			if (music.size() - notes < 4)
				return false;
			notes += 4;
			continue;
		}
		if (duration == 0xFD || duration == 0xFE) {
			if (music.size() - notes < 4)
				return false;
			const int16 displacement = READ_BE_UINT16(&music[notes]);
			const int64 destination = int64(notes) + displacement + (duration == 0xFD ? 5 : 3);
			if (destination < 4 || uint64(destination) > music.size() - 2)
				return false;
			if (duration == 0xFD) {
				const uint16 count = READ_BE_UINT16(&music[notes + 2]);
				notes = uint32(destination);
				WRITE_BE_UINT16(&music[notes - 4], uint16(-displacement + 3));
				WRITE_BE_UINT16(&music[notes - 2], count);
			} else {
				const uint32 counter = uint32(destination);
				notes += 4;
				uint16 count = READ_BE_UINT16(&music[counter]);
				if (!count)
					continue;
				WRITE_BE_UINT16(&music[counter], --count);
				const int64 target = count ? int64(counter) + 2 : int64(counter) - 2 + int16(READ_BE_UINT16(&music[counter - 2]));
				if (target < 0 || uint64(target) >= music.size())
					return false;
				notes = uint32(target);
			}
			continue;
		}
		if (duration >= 0x80 || music.size() - notes < waves.size())
			return false;
		uint32 rates[4] = {0, 0, 0, 0};
		const bool last = duration == 0;
		for (uint voice = 0; voice < waves.size(); ++voice) {
			const uint64 rateOffset = uint64(rateTable) + uint32(music[notes++]) * 4;
			if (rateOffset > _program.size() || _program.size() - rateOffset < 4)
				return false;
			const uint32 rate = uint32(rateOffset);
			rates[voice] = READ_BE_UINT32(&_program[rate]);
		}
		if (last) {
			terminated = true;
			break;
		}
		const uint32 count = duration * 370;
		if (_samples.size() > 16 * 1024 * 1024 - count)
			return false;
		for (uint sample = 0; sample < count; ++sample) {
			int mixed = 0;
			for (uint voice = 0; voice < waves.size(); ++voice) {
				phases[voice] += rates[voice];
				mixed += int(_program[waves[voice] + ((phases[voice] >> 16) & 255)]) - 128;
			}
			_samples.push_back(byte(128 + mixed / int(waves.size())));
		}
		ticks += duration;
	}
	if (!terminated || _samples.empty())
		return false;
	Audio::AudioStream *stream = Audio::makeRawStream(&_samples[0], _samples.size(), 22254, Audio::FLAG_UNSIGNED, DisposeAfterUse::NO);
	_engine->_mixer->playStream(Audio::Mixer::kPlainSoundType, &_soundHandle, stream);
	_hasSoundHandle = true;
	_soundStart = g_system->getMillis();
	return true;
}

void AboutPlayer::updateSoundMarkers() {
	const uint64 samples = uint64(g_system->getMillis() - _soundStart) * 22254 / 1000;
	while (_nextSoundMarker < _soundMarkers.size() && uint64(_soundMarkers[_nextSoundMarker]) * 370 <= samples) {
		++_pendingSoundMarkers;
		++_nextSoundMarker;
	}
}

bool AboutPlayer::waitForSoundMarker() {
	for (;;) {
		updateSoundMarkers();
		if (_pendingSoundMarkers) {
			--_pendingSoundMarkers;
			return true;
		}
		if (!_hasSoundHandle || !_engine->_mixer->isSoundHandleActive(_soundHandle))
			return false;
		if (!waitUntil(g_system->getMillis() + 5))
			return false;
	}
}

bool AboutPlayer::runSequence(uint32 start, uint16 repeats, uint depth) {
	if (depth > 16 || !repeats)
		return false;
	for (uint repeat = 0; repeat < repeats; ++repeat) {
		uint32 position = start;
		for (;;) {
			if (position >= _program.size() || ++_instructions > 100000 || !waitUntil(_deadline))
				return false;
			const byte operation = _program[position++];
			if (operation == 0xFF)
				break;
			uint16 value = 0;
			uint32 key = 0;
			if (operation == 0) {
				if (!readWord(position, value) || !readRelative(position, key) || !runSequence(key, value, depth + 1))
					return false;
			} else if (operation == 1) {
				if (!readRelative(position, key) || !_bitmaps.contains(key))
					return false;
				_background = _bitmaps[key];
				_buffer.copyFrom(_background->pixels);
				if (_buffer.w > _screen.w - 2 || _buffer.h + 84 > _screen.h)
					return false;
				_clip.resize(_buffer.w * _buffer.h);
				_damage.resize(_buffer.w * _buffer.h);
				for (byte &pixel : _damage)
					pixel = 1;
				changeClip(12, Common::Rect());
				_origin = Common::Point((_screen.w - _buffer.w) / 2, (_screen.h + 20 - _buffer.h) / 2);
				if (!present())
					return false;
			} else if (operation == 2) {
				_background = nullptr;
			} else if (operation == 3 || operation == 4 || operation == 9) {
				if (!readRelative(position, key))
					return false;
				if (operation == 4) {
					if (!restoreBitmap(key))
						return false;
				} else {
					if (!readWord(position, value) || !drawBitmap(key, value))
						return false;
					if (operation == 9) {
						if (!readWord(position, value))
							return false;
						_deadline = g_system->getMillis() + uint32(value) * 1000 / 60;
						if (!present() || !restoreBitmap(key))
							return false;
					}
				}
			} else if (operation == 5 || operation == 6 || operation == 8) {
				if (operation != 5) {
					if (!readWord(position, value))
						return false;
					_deadline = g_system->getMillis() + uint32(value) * 1000 / 60;
				}
				if (operation != 6 && !present())
					return false;
			} else if (operation == 7) {
				if (!waitForSoundMarker())
					return false;
			} else if (operation == 10 || operation == 11) {
				uint16 x, y;
				if (!readRelative(position, key) || !readWord(position, x) || !readWord(position, y) || !_bitmaps.contains(key))
					return false;
				Bitmap &bitmap = *_bitmaps[key];
				const Common::Point point = Common::Point(int16(x), int16(y));
				bitmap.position = operation == 10 ? point : bitmap.position + point;
			} else if (operation >= 12 && operation <= 16) {
				uint16 top = 0, left = 0, bottom = 0, right = 0;
				if (operation != 12 && (!readWord(position, top) || !readWord(position, left) || !readWord(position, bottom) || !readWord(position, right)))
					return false;
				changeClip(operation, Common::Rect(int16(left), int16(top), int16(right), int16(bottom)));
			} else if (operation == 17 || operation == 19) {
				Common::Array<uint32> waves;
				for (uint voice = 0; voice < (operation == 17 ? 1U : 4U); ++voice) {
					if (!readRelative(position, key))
						return false;
					waves.push_back(key);
				}
				if (!readRelative(position, key) || !startSound(key, waves))
					return false;
			} else if (operation == 18 || operation == 20) {
				stopSound();
			} else {
				return false;
			}
		}
	}
	return true;
}

bool AboutPlayer::run() {
	Common::SeekableReadStream *stream = _resources.getResource(MKTAG('P', 'R', 'O', 'C'), 0);
	if (!stream)
		return false;
	const uint32 size = stream->size();
	if (size < 0x2036 || size > 65536) {
		delete stream;
		return false;
	}
	_program.resize(size);
	stream->read(&_program[0], size);
	delete stream;
	// This format embeds a bounded presentation program in its native wrapper.
	// Read its relative entry points; never execute native machine instructions.
	const uint32 tableOperands[] = {8, 0x30};
	const uint32 sequenceOperands[] = {0x1C, 0x3E, 0x52};
	if (READ_BE_UINT16(&_program[6]) != 0x41FA || READ_BE_UINT16(&_program[0x2E]) != 0x41FA)
		return false;
	_deadline = g_system->getMillis();
	for (uint operand : tableOperands) {
		uint32 position = operand, target;
		if (!readRelative(position, target) || !loadBitmaps(target))
			return false;
	}
	_backdrop.copyFrom(_screen);
	for (uint i = 0; i < 2; ++i) {
		const uint operand = sequenceOperands[i];
		uint32 position = operand, target;
		if (!readRelative(position, target) || !runSequence(target, 1, 0))
			return _dismissed || _engine->shouldQuit();
	}
	const Common::Rect button((_screen.w - 128) / 2, _origin.y + _buffer.h + 12,
							  (_screen.w + 128) / 2, _origin.y + _buffer.h + 32);
	Common::Rect border = button;
	border.grow(6);
	_screen.fillRect(border, kColorWhite);
	_screen.frameRect(border, kColorBlack);
	_screen.fillRect(button, kColorWhite);
	_screen.frameRect(button, kColorBlack);
	_font.drawString(&_screen, "OK", button.left, button.top + 2, button.width(), kColorBlack, Graphics::kTextAlignCenter);
	g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, _screen.w, _screen.h);
	g_system->updateScreen();
	bool confirmed = false;
	while (!_engine->shouldQuit() && !confirmed) {
		Common::Event event;
		while (_engine->getEventManager()->pollEvent(event)) {
			if (event.type == Common::EVENT_QUIT || event.type == Common::EVENT_RETURN_TO_LAUNCHER) {
				_engine->requestQuit();
				return true;
			}
			if ((event.type == Common::EVENT_LBUTTONUP && button.contains(event.mouse)) ||
				(event.type == Common::EVENT_KEYDOWN && (event.kbd.keycode == Common::KEYCODE_RETURN || event.kbd.keycode == Common::KEYCODE_ESCAPE))) {
				confirmed = true;
				break;
			}
		}
		g_system->updateScreen();
		g_system->delayMillis(10);
	}
	if (_engine->shouldQuit())
		return true;
	_screen.blitFrom(_backdrop, border, Common::Point(border.left, border.top));
	uint32 position = sequenceOperands[2], target;
	return readRelative(position, target) && (runSequence(target, 1, 0) || _dismissed || _engine->shouldQuit());
}

Common::JSONValue *AboutPlayer::diagnosticState() const {
	Common::JSONObject state;
	state["phase"] = new Common::JSONValue((long long)_phase);
	state["confirmation_ready"] = new Common::JSONValue(_phase == 3);
	state["sound_samples"] = new Common::JSONValue((long long)_samples.size());
	if (_dejaVu2) {
		state["local_random_seed"] = new Common::JSONValue((long long)_presentationSeed);
		state["fragment_frames"] = new Common::JSONValue((long long)_presentationFrames);
		state["credits_presented"] = new Common::JSONValue((long long)_creditsPresented);
	}
	Common::JSONArray bounds;
	for (int value : {_buttonBounds.left, _buttonBounds.top, _buttonBounds.right, _buttonBounds.bottom})
		bounds.push_back(new Common::JSONValue((long long)value));
	state["button_bounds"] = new Common::JSONValue(bounds);
	return new Common::JSONValue(state);
}

bool AboutPlayer::loadUninvitedPictures() {
	for (uint frame = 0; frame < 8; ++frame) {
		for (uint head = frame ? 1 : 0; head <= (frame ? 11U : 0U); ++head) {
			Common::ScopedPtr<Common::SeekableReadStream> position(_resources.getResource(MKTAG('P', 'O', 'S', ' '), head));
			Common::ScopedPtr<Common::SeekableReadStream> stream(_resources.getResource(MKTAG('P', 'I', 'C', 'T'), frame * 100 + head));
			if (!position || position->size() < 4 || !stream || stream->size() < 10 || stream->size() > 4 * 1024 * 1024)
				return false;
			const int top = position->readSint16BE();
			const int left = position->readSint16BE();
			stream->skip(2);
			const int pictureTop = stream->readSint16BE();
			const int pictureLeft = stream->readSint16BE();
			const int height = stream->readSint16BE() - pictureTop;
			const int width = stream->readSint16BE() - pictureLeft;
			if (left < 0 || top < 0 || width <= 0 || width > 1024 || height <= 0 || height > 1024)
				return false;
			stream->seek(0);
			Image::PICTDecoder decoder;
			if (!decoder.loadStream(*stream))
				return false;
			const Graphics::Surface *surface = decoder.getSurface();
			if (!surface || surface->format.bytesPerPixel != 1 || surface->w != width || surface->h != height)
				return false;
			if (frame && (!_background || left + width > _background->pixels.w || top + height > _background->pixels.h))
				return false;
			Bitmap *bitmap = new Bitmap();
			bitmap->position = Common::Point(left, top);
			bitmap->pixels.create(width, height, _screen.format);
			for (int y = 0; y < height; ++y) {
				for (int x = 0; x < width; ++x)
					bitmap->pixels.setPixel(x, y, surface->getPixel(x, y) ? kColorBlack : kColorWhite);
			}
			_bitmaps[frame * 100 + head] = bitmap;
			if (!frame)
				_background = bitmap;
		}
	}
	return true;
}

bool AboutPlayer::runUninvited() {
	_uninvited = true;
	_phase = 1;
	Common::ScopedPtr<Common::SeekableReadStream> stream(_resources.getResource(MKTAG('P', 'R', 'O', 'C'), 0));
	if (!stream || stream->size() < 0xf1e || stream->size() > 65536)
		return false;
	_program.resize(stream->size());
	if (stream->read(_program.data(), _program.size()) != _program.size())
		return false;
	AboutMusic music;
	if (!decodeUninvitedAboutMusic(_program, music) || !loadUninvitedPictures())
		return false;
	if (_background->pixels.w + 2 > _screen.w || _background->pixels.h + 22 > _screen.h)
		return false;
	_backdrop.copyFrom(_screen);
	struct RestoreScreen {
		Graphics::ManagedSurface &screen;
		const Graphics::ManagedSurface &backdrop;
		~RestoreScreen() { screen.blitFrom(backdrop); }
	} restore{_screen, _backdrop};
	_buffer.copyFrom(_background->pixels);
	_origin = Common::Point((_screen.w - _buffer.w) / 2, (_screen.h + 20 - _buffer.h) / 2);
	_clip.resize(_buffer.w * _buffer.h);
	_damage.resize(_buffer.w * _buffer.h);
	for (uint i = 0; i < _clip.size(); ++i)
		_clip[i] = _damage[i] = 1;
	_samples.swap(music.samples);
	_soundMarkers.swap(music.markers);
	Audio::AudioStream *audio = Audio::makeRawStream(_samples.data(), _samples.size(), 22254, Audio::FLAG_UNSIGNED, DisposeAfterUse::NO);
	_engine->_mixer->playStream(Audio::Mixer::kPlainSoundType, &_soundHandle, audio);
	_hasSoundHandle = true;
	_soundStart = g_system->getMillis();
	auto waitTicks = [&](uint32 ticks) {
		return waitUntil(_soundStart + uint32(uint64(ticks) * 370 * 1000 / 22254));
	};
	auto drawHeads = [&](uint frame, uint16 mask) {
		if (frame <= 7) {
			for (uint head = 1; head <= 11; ++head) {
				if ((mask & (1 << (head - 1))) && !drawBitmap(frame * 100 + head, 0))
					return false;
			}
		}
		return present();
	};
	auto interrupted = [&]() { return _dismissed || _engine->shouldQuit(); };
	if (!present() || !waitTicks(60))
		return interrupted();
	uint32 ticks = 60;
	for (uint chord = 0; chord < 8; ++chord) {
		ticks += 10;
		if (!waitTicks(ticks))
			return interrupted();
		if (chord % 4 < 3) {
			ticks += 2;
		} else {
			for (uint frame = 2; frame <= 7; ++frame) {
				if (!drawHeads(chord == 3 ? frame : 9 - frame, 0x7ff))
					return interrupted();
			}
			if (chord == 7 && !drawHeads(1, 0x7ff))
				return interrupted();
			ticks += 60;
		}
		if (!waitTicks(ticks))
			return interrupted();
	}
	_phase = 2;
	if (!_deferredEvents.empty()) {
		_dismissed = true;
		return true;
	}
	while (!_engine->shouldQuit()) {
		if (!poll())
			return interrupted();
		updateSoundMarkers();
		const uint counter = 1 + _nextSoundMarker;
		if (counter >= 44)
			break;
		if (counter % 4) {
			g_system->delayMillis(1);
			continue;
		}
		const uint count = 1 + ((3 * _engine->randBetween(0, 65535)) >> 16);
		const uint delay = 3 - count;
		uint16 mask = 0;
		for (uint i = 0; i < count; ++i)
			mask |= 1 << ((11 * _engine->randBetween(0, 65535)) >> 16);
		auto pause = [&](uint duration) {
			return waitUntil(g_system->getMillis() + duration * 370 * 1000 / 22254);
		};
		for (uint frame = 2; frame <= 7; ++frame) {
			if (!drawHeads(frame, mask) || !pause(delay))
				return interrupted();
		}
		if (!pause(delay * 4))
			return interrupted();
		for (uint frame = 8; frame >= 1; --frame) {
			if (!drawHeads(frame, mask) || !pause(delay))
				return interrupted();
		}
	}
	_phase = 4;
	if (!waitTicks(music.terminalTicks + 128))
		return interrupted();
	for (uint frame = 2; frame <= 7; ++frame) {
		if (!drawHeads(frame, 0x7ff))
			return interrupted();
	}
	if (!waitTicks(music.terminalTicks + 188))
		return interrupted();
	stopSound();
	const byte *dialog = _program.data() + 0x53e;
	Common::Rect panel(int16(READ_BE_UINT16(dialog + 2)), int16(READ_BE_UINT16(dialog)),
					   int16(READ_BE_UINT16(dialog + 6)), int16(READ_BE_UINT16(dialog + 4)));
	const byte *item = _program.data() + 0x6c6;
	_buttonBounds = Common::Rect(int16(READ_BE_UINT16(item + 2)), int16(READ_BE_UINT16(item)),
								 int16(READ_BE_UINT16(item + 6)), int16(READ_BE_UINT16(item + 4)));
	if (panel.isEmpty() || panel.width() > _screen.w - 16 || panel.height() > _screen.h - 16 ||
		!Common::Rect(panel.width(), panel.height()).contains(_buttonBounds) || _program[0x6ce] != 4 || _program[0x6cf] > 63)
		return false;
	Common::Rect border = panel;
	border.grow(8);
	const int dx = MAX(0, -int(border.left)) + MIN(0, _screen.w - int(border.right));
	const int dy = MAX(0, -int(border.top)) + MIN(0, _screen.h - int(border.bottom));
	panel.translate(dx, dy);
	border.translate(dx, dy);
	_buttonBounds.translate(panel.left, panel.top);
	const Common::String title(reinterpret_cast<const char *>(_program.data() + 0x6d0), _program[0x6cf]);
	bool pressed = false;
	bool confirmed = false;
	auto drawButton = [&](bool highlight) {
		_screen.fillRect(border, kColorWhite);
		_screen.frameRect(border, kColorBlack);
		Common::Rect inset = border;
		inset.grow(-2);
		_screen.frameRect(inset, kColorBlack);
		_screen.drawRoundRect(_buttonBounds, 4, highlight ? kColorBlack : kColorWhite, true);
		_screen.drawRoundRect(_buttonBounds, 4, kColorBlack, false);
		_font.drawString(&_screen, title, _buttonBounds.left, _buttonBounds.top + 1, _buttonBounds.width(),
						 highlight ? kColorWhite : kColorBlack, Graphics::kTextAlignCenter);
		g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, _screen.w, _screen.h);
		g_system->updateScreen();
	};
	_phase = 3;
	drawButton(false);
	while (!_engine->shouldQuit() && !confirmed) {
		Common::Event event;
		const bool deferred = !_deferredEvents.empty();
		if (deferred) {
			event = _deferredEvents.front();
			_deferredEvents.remove_at(0);
		}
		if (deferred || _engine->getEventManager()->pollEvent(event)) {
			if (event.type == Common::EVENT_QUIT || event.type == Common::EVENT_RETURN_TO_LAUNCHER) {
				_engine->requestQuit();
				return true;
			}
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_RETURN)
				confirmed = true;
			if (event.type == Common::EVENT_LBUTTONDOWN)
				pressed = _buttonBounds.contains(event.mouse);
			if (event.type == Common::EVENT_LBUTTONUP) {
				confirmed = pressed && _buttonBounds.contains(event.mouse);
				pressed = false;
			}
			drawButton(pressed && _buttonBounds.contains(_engine->getEventManager()->getMousePos()));
		}
		g_system->delayMillis(5);
	}
	_phase = 5;
	_screen.blitFrom(_backdrop, border, Common::Point(border.left, border.top));
	for (uint frame = 8; frame >= 1; --frame) {
		if (!drawHeads(frame, 0x7ff))
			return interrupted();
	}
	return waitUntil(g_system->getMillis() + 60 * 370 * 1000 / 22254) || _engine->shouldQuit();
}

bool AboutPlayer::runDejaVu2() {
	_dejaVu2 = true;
	_phase = 1;
	auto readResource = [&](uint32 type, int16 id, Common::Array<byte> &bytes, uint32 limit) {
		Common::ScopedPtr<Common::SeekableReadStream> stream(_resources.getResource(type, id));
		if (!stream || stream->size() <= 0 || stream->size() > limit)
			return false;
		bytes.resize(uint32(stream->size()));
		return stream->read(bytes.data(), bytes.size()) == bytes.size();
	};
	Common::Array<byte> raw;
	Common::Array<AboutPlacement> placements;
	Common::Array<AboutLine> lines;
	Common::Array<AboutPolygon> polygons;
	Common::Array<Common::Array<uint16>> crackGroups;
	if (!readResource(MKTAG('P', 'R', 'O', 'C'), 0, _program, 65536) || _program.size() < 0x2aa2 ||
		!readResource(MKTAG('G', 'S', 'P', '#'), 128, raw, 512) || !decodeAboutPlacements(raw, placements) || placements.size() != 21 ||
		!readResource(MKTAG('L', 'I', 'N', '#'), 128, raw, 8194) || !decodeAboutLines(raw, lines))
		return false;
	for (uint i = 0; i < 4; ++i) {
		if (!readResource(MKTAG('P', 'L', 'Y', '#'), 128 + i, raw, 65536))
			return false;
		if (!i) {
			if (!decodeAboutPolygons(raw, lines, polygons))
				return false;
		} else {
			Common::Array<Common::Array<uint16>> groups;
			if (!decodeAboutLineGroups(raw, lines.size(), groups) || groups.size() != 1)
				return false;
			crackGroups.push_back(groups[0]);
		}
	}
	uint32 bitmapPixels = 0;
	for (const AboutPlacement &placement : placements) {
		for (uint part = 0; part < 2; ++part) {
			const int16 id = part ? placement.mask : placement.picture;
			if ((part && !id) || _bitmaps.contains(uint16(id)))
				continue;
			Common::ScopedPtr<Common::SeekableReadStream> stream(_resources.getResource(MKTAG('P', 'P', 'I', 'C'), id));
			if (!stream || stream->size() <= 0 || stream->size() > 4 * 1024 * 1024)
				return false;
			ImageAsset image(stream.release());
			const int width = image.getWidth(), height = image.getHeight();
			if (width <= 0 || height <= 0 || width > 1024 || height > 1024 ||
				uint32(width) * height > 16 * 1024 * 1024 - bitmapPixels)
				return false;
			bitmapPixels += width * height;
			Bitmap *bitmap = new Bitmap();
			bitmap->pixels.create(width, height, _screen.format);
			bitmap->pixels.clear(kColorWhite);
			image.blitInto(&bitmap->pixels, 0, 0, kBlitDirect);
			_bitmaps[uint16(id)] = bitmap;
		}
	}
	_background = _bitmaps[uint16(placements[0].picture)];
	const Graphics::ManagedSurface &target = _bitmaps[uint16(placements[1].picture)]->pixels;
	const int width = _background->pixels.w, height = _background->pixels.h;
	if (width < 2 || height < 2 || target.w != width || target.h != height || width > _screen.w || height + 20 > _screen.h)
		return false;
	const Common::Rect viewport(width - 1, height - 1);
	for (uint i = 2; i < placements.size(); ++i) {
		const AboutPlacement &placement = placements[i];
		const Bitmap &bitmap = *_bitmaps[uint16(placement.picture)];
		if (placement.x < 0 || placement.y < 0 || placement.x + bitmap.pixels.w > width || placement.y + bitmap.pixels.h > height ||
			(i >= 5 && !placement.mask))
			return false;
	}
	struct Effect {
		Common::Array<byte> samples;
		uint32 rate;
	};
	Common::Array<Effect> effects;
	for (uint i = 0; i < 4; ++i) {
		if (!readResource(MKTAG('S', 'N', 'D', 'D'), 128 + i, raw, 1024 * 1024) || raw.size() < 7 || READ_BE_UINT16(raw.data()) != 0)
			return false;
		const uint32 rate = uint32((uint64(READ_BE_UINT32(raw.data() + 2)) * 22254) >> 16);
		if (rate < 1000 || rate > 192000)
			return false;
		Effect effect;
		effect.rate = rate;
		for (uint j = 6; j < raw.size(); ++j)
			effect.samples.push_back(raw[j]);
		effects.push_back(effect);
	}
	Common::Array<byte> alert, items;
	if (!readResource(MKTAG('A', 'L', 'R', 'T'), 129, alert, 4096) || alert.size() < 10 ||
		!readResource(MKTAG('D', 'I', 'T', 'L'), int16(READ_BE_UINT16(alert.data() + 8)), items, 4096) ||
		items.size() < 16 || READ_BE_UINT16(items.data()) != 0)
		return false;
	const byte *item = items.data() + 2;
	const uint titleLength = item[13];
	if (item[12] != 4 || !titleLength || titleLength > 63 || items.size() < 16 + titleLength)
		return false;
	const Common::String title(reinterpret_cast<const char *>(item + 14), titleLength);
	const int panelWidth = int16(READ_BE_UINT16(alert.data() + 6)) - int16(READ_BE_UINT16(alert.data() + 2));
	const int panelHeight = int16(READ_BE_UINT16(alert.data() + 4)) - int16(READ_BE_UINT16(alert.data()));
	if (panelWidth <= 0 || panelHeight <= 0 || panelWidth + 16 > _screen.w || panelHeight + 16 > _screen.h)
		return false;
	Common::Rect panel(panelWidth, panelHeight);
	_buttonBounds = Common::Rect(int16(READ_BE_UINT16(item + 6)), int16(READ_BE_UINT16(item + 4)),
								 int16(READ_BE_UINT16(item + 10)), int16(READ_BE_UINT16(item + 8)));
	if (_buttonBounds.isEmpty() || !panel.contains(_buttonBounds))
		return false;
	Common::Array<uint32> waves;
	for (uint i = 0; i < 4; ++i) {
		const uint64 offset = uint64(0x2a92) + READ_BE_UINT32(_program.data() + 0x2a92 + i * 4);
		if (offset > _program.size() || _program.size() - offset < 256)
			return false;
		waves.push_back(uint32(offset));
	}
	uint32 songs[2];
	for (uint i = 0; i < 2; ++i) {
		const uint64 offset = uint64(0x2a86) + READ_BE_UINT32(_program.data() + 0x2a86 + i * 4);
		if (offset >= _program.size())
			return false;
		songs[i] = uint32(offset);
	}
	_backdrop.copyFrom(_screen);
	struct RestoreScreen {
		Graphics::ManagedSurface &screen;
		const Graphics::ManagedSurface &backdrop;
		~RestoreScreen() { screen.blitFrom(backdrop); }
	} restore{_screen, _backdrop};
	_buffer.copyFrom(_background->pixels);
	_origin = Common::Point((_screen.w - width) / 2, (_screen.h + 20 - height) / 2);
	_clip.resize(width * height);
	_damage.resize(width * height);
	for (uint i = 0; i < _clip.size(); ++i)
		_clip[i] = _damage[i] = 1;
	MacTickClock clock;
	const uint32 started = g_system->getMillis();
	AboutLocalRandom localRandom(uint32(uint64(started) * 60 / 1000));
	_presentationSeed = localRandom.seed();
	auto interrupted = [&]() { return _dismissed || _engine->shouldQuit(); };
	auto deadline = [&](int16 ticks) {
		const uint32 now = g_system->getMillis();
		return now + clock.waitMillis(now, ticks);
	};
	auto markDamage = [&]() { memset(_damage.data(), 1, _damage.size()); };
	auto playEffect = [&](uint index, bool wait) {
		if (_hasEffectHandle)
			_engine->_mixer->stopHandle(_effectHandle);
		_effectSamples = effects[index].samples;
		Audio::AudioStream *audio = Audio::makeRawStream(_effectSamples.data(), _effectSamples.size(), effects[index].rate, Audio::FLAG_UNSIGNED, DisposeAfterUse::NO);
		_engine->_mixer->playStream(Audio::Mixer::kPlainSoundType, &_effectHandle, audio);
		_hasEffectHandle = true;
		while (wait && _engine->_mixer->isSoundHandleActive(_effectHandle)) {
			if (!waitUntil(g_system->getMillis() + 5))
				return false;
		}
		return true;
	};
	if (!startSound(songs[0], waves, 0x2692) || !present() || !waitForSoundMarker() || !playEffect(0, false))
		return interrupted();
	for (uint hit = 0; hit < 3; ++hit) {
		const uint32 until = deadline(20);
		if (!playEffect(1, true))
			return interrupted();
		const AboutPlacement &placement = placements[hit + 2];
		const Graphics::ManagedSurface &glyph = _bitmaps[uint16(placement.picture)]->pixels;
		for (int y = 0; y < glyph.h; ++y) {
			for (int x = 0; x < glyph.w; ++x) {
				if (glyph.getPixel(x, y) == kColorBlack) {
					const int px = placement.x + x, py = placement.y + y;
					_buffer.setPixel(px, py, _buffer.getPixel(px, py) == kColorBlack ? kColorWhite : kColorBlack);
				}
			}
		}
		for (uint index : crackGroups[hit]) {
			Common::Array<Common::Point> covered;
			if (!rasterizeAboutLine(lines[index], viewport, covered))
				return false;
			for (const Common::Point &point : covered)
				_buffer.setPixel(point.x, point.y, _buffer.getPixel(point.x, point.y) == kColorBlack ? kColorWhite : kColorBlack);
		}
		markDamage();
		if (!present() || !playEffect(2, true) || !waitUntil(until))
			return interrupted();
	}
	if (!waitUntil(deadline(60)))
		return interrupted();
	Common::Array<byte> sourcePixels, backgroundPixels, targetPixels;
	for (int y = 0; y < height; ++y) {
		for (int x = 0; x < width; ++x) {
			sourcePixels.push_back(_background->pixels.getPixel(x, y) == kColorBlack);
			backgroundPixels.push_back(_buffer.getPixel(x, y) == kColorBlack);
			targetPixels.push_back(target.getPixel(x, y) == kColorBlack);
		}
	}
	AboutFragmentScene fragments;
	if (!fragments.initialize(sourcePixels, backgroundPixels, targetPixels, width, height, polygons, viewport) || !fragments.start(3))
		return false;
	_phase = 2;
	uint retired = 0;
	while (!fragments.isFinished()) {
		const uint32 until = deadline(4);
		if (!poll())
			return interrupted();
		if (!fragments.advanceFrame())
			return false;
		const Common::Array<byte> &pixels = fragments.framePixels();
		for (int y = 0; y < viewport.height(); ++y)
			for (int x = 0; x < viewport.width(); ++x)
				_buffer.setPixel(x, y, pixels[y * viewport.width() + x] ? kColorBlack : kColorWhite);
		_presentationFrames = fragments.frameCount();
		if (fragments.retiredIndices().size() != retired) {
			retired = fragments.retiredIndices().size();
			if (!playEffect(3, false))
				return false;
		}
		markDamage();
		if (!present() || !waitUntil(until))
			return interrupted();
	}
	if (!startSound(songs[1], waves, 0x2692))
		return false;
	Common::Array<uint> order;
	if (!shuffleAboutCredits(16, localRandom, order))
		return false;
	_presentationSeed = localRandom.seed();
	_phase = 4;
	for (uint index : order) {
		const uint32 until = deadline(20);
		if (!waitForSoundMarker())
			return interrupted();
		const AboutPlacement &placement = placements[index + 5];
		const Graphics::ManagedSurface &picture = _bitmaps[uint16(placement.picture)]->pixels;
		const Graphics::ManagedSurface &mask = _bitmaps[uint16(placement.mask)]->pixels;
		for (int y = 0; y < picture.h; ++y) {
			for (int x = 0; x < picture.w; ++x) {
				const int px = placement.x + x, py = placement.y + y;
				const bool clear = mask.getPixel(x * mask.w / picture.w, y * mask.h / picture.h) == kColorBlack;
				const bool ink = picture.getPixel(x, y) == kColorBlack;
				if (clear || ink)
					_buffer.setPixel(px, py, ink ? kColorBlack : kColorWhite);
			}
		}
		++_creditsPresented;
		markDamage();
		if (!present() || !waitUntil(until))
			return interrupted();
	}
	if (!waitForSoundMarker())
		return interrupted();
	stopSound();
	if (!waitUntil(deadline(30)))
		return interrupted();
	panel.translate((_screen.w - panel.width()) / 2, _origin.y + height + 13 - panel.height());
	Common::Rect border = panel;
	border.grow(8);
	const int dx = MAX(0, -int(border.left)) + MIN(0, _screen.w - int(border.right));
	const int dy = MAX(0, -int(border.top)) + MIN(0, _screen.h - int(border.bottom));
	panel.translate(dx, dy);
	border.translate(dx, dy);
	_buttonBounds.translate(panel.left, panel.top);
	_phase = 3;
	bool pressed = false, confirmed = false;
	auto drawButton = [&](bool highlight) {
		_screen.fillRect(border, kColorWhite);
		_screen.frameRect(border, kColorBlack);
		Common::Rect inner = border;
		inner.grow(-2);
		_screen.frameRect(inner, kColorBlack);
		_screen.drawRoundRect(_buttonBounds, 4, highlight ? kColorBlack : kColorWhite, true);
		_screen.drawRoundRect(_buttonBounds, 4, kColorBlack, false);
		_font.drawString(&_screen, title, _buttonBounds.left, _buttonBounds.top + 1, _buttonBounds.width(), highlight ? kColorWhite : kColorBlack, Graphics::kTextAlignCenter);
		g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, _screen.w, _screen.h);
		g_system->updateScreen();
	};
	drawButton(false);
	while (!_engine->shouldQuit() && !confirmed) {
		Common::Event event;
		while (_engine->getEventManager()->pollEvent(event)) {
			if (event.type == Common::EVENT_QUIT || event.type == Common::EVENT_RETURN_TO_LAUNCHER) {
				_engine->requestQuit();
				return true;
			}
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_RETURN)
				confirmed = true;
			if (event.type == Common::EVENT_LBUTTONDOWN)
				pressed = _buttonBounds.contains(event.mouse);
			if (event.type == Common::EVENT_LBUTTONUP) {
				confirmed = pressed && _buttonBounds.contains(event.mouse);
				pressed = false;
			}
			drawButton(pressed && _buttonBounds.contains(_engine->getEventManager()->getMousePos()));
		}
		g_system->delayMillis(5);
	}
	_phase = 5;
	return playEffect(0, false);
}

} // End of namespace MacVenture
