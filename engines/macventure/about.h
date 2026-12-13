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

#ifndef MACVENTURE_ABOUT_H
#define MACVENTURE_ABOUT_H

#include "common/array.h"
#include "common/events.h"
#include "common/hashmap.h"
#include "common/rect.h"
#include "graphics/managed_surface.h"
#include "graphics/font.h"
#include "audio/mixer.h"

namespace Common {
class MacResManager;
class JSONValue;
} // namespace Common

namespace MacVenture {

class MacVentureEngine;

/** Play supported resource-defined About presentations without native code. */
class AboutPlayer {
public:
	AboutPlayer(MacVentureEngine *engine, Common::MacResManager &resources, Graphics::ManagedSurface &screen, const Graphics::Font &font);
	~AboutPlayer();
	bool run();
	bool runUninvited();
	bool runDejaVu2();
	Common::JSONValue *diagnosticState() const;

private:
	struct Bitmap {
		Graphics::ManagedSurface pixels;
		Common::Point position;
	};
	bool readWord(uint32 &position, uint16 &value);
	bool readRelative(uint32 &position, uint32 &target);
	bool loadBitmaps(uint32 table);
	bool loadUninvitedPictures();
	bool runSequence(uint32 position, uint16 repeats, uint depth);
	bool poll(bool allowDismiss = true);
	bool waitUntil(uint32 time);
	bool present();
	bool drawBitmap(uint32 key, uint16 mode);
	bool restoreBitmap(uint32 key);
	bool startSound(uint32 notes, const Common::Array<uint32> &waves, uint32 rateTable = 0x1b40);
	void stopSound();
	void updateSoundMarkers();
	bool waitForSoundMarker();
	void changeClip(uint16 operation, const Common::Rect &rectangle);

	MacVentureEngine *_engine;
	Common::MacResManager &_resources;
	Graphics::ManagedSurface &_screen;
	const Graphics::Font &_font;
	Common::Array<byte> _program;
	Common::HashMap<uint32, Bitmap *> _bitmaps;
	Bitmap *_background;
	Graphics::ManagedSurface _buffer;
	Graphics::ManagedSurface _backdrop;
	Common::Array<byte> _clip;
	Common::Array<byte> _damage;
	Common::Point _origin;
	uint32 _deadline;
	uint32 _instructions;
	bool _dismissed;
	Audio::SoundHandle _soundHandle;
	bool _hasSoundHandle;
	Common::Array<byte> _samples;
	Common::Array<uint32> _soundMarkers;
	uint _nextSoundMarker;
	uint _pendingSoundMarkers;
	uint32 _soundStart;
	bool _uninvited = false;
	uint _phase = 0;
	Common::Rect _buttonBounds;
	Common::Array<Common::Event> _deferredEvents;
	Audio::SoundHandle _effectHandle;
	Common::Array<byte> _effectSamples;
	bool _hasEffectHandle = false;
	bool _dejaVu2 = false;
	uint32 _presentationSeed = 0;
	uint _presentationFrames = 0;
	uint _creditsPresented = 0;
};

} // End of namespace MacVenture

#endif
