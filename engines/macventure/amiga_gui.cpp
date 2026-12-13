// SPDX-License-Identifier: GPL-3.0-or-later
#include "macventure/amiga_gui.h"
#include "macventure/amiga_engine_data.h"
#include "macventure/amiga_drag.h"
#include "macventure/amiga_transition.h"
#include "macventure/amiga_font.h"
#include "macventure/amiga_controls.h"
#include "macventure/amiga_console.h"

#include "common/file.h"
#include "common/config-manager.h"
#include "common/memstream.h"
#include "common/savefile.h"
#include "common/translation.h"
#include "gui/message.h"
#include "macventure/printing.h"
#include "macventure/presentation.h"
#include "macventure/console_document.h"
#include "common/ptr.h"
#include "common/system.h"
#include "engines/ce_test_cli.h"
#include "graphics/cursorman.h"
#include "graphics/palette.h"
#include "graphics/paletteman.h"
#include "image/iff.h"
#include "macventure/amiga_resources.h"
#include "macventure/macventure.h"
#include "macventure/saveformat.h"

namespace MacVenture {

static const int kExitMarkerSize = 6;

static Common::Array<byte> amigaPicturePalette(const Graphics::Palette &palette) {
	// Picture components pass through the Amiga's four-bit color registers.
	Common::Array<byte> colors;
	colors.resize(palette.size() * 3);
	for (uint i = 0; i < colors.size(); ++i)
		colors[i] = (palette.data()[i] >> 4) * 17;
	return colors;
}

static bool amigaPictureOrigin(const Image::IFFDecoder::Header &header, Common::Point &origin) {
	if (header.x > 320 || header.y > 200 || header.width > 320 - header.x || header.height > 200 - header.y)
		return false;
	// The stored bitmap occupies its declared position within the display page.
	origin = Common::Point(header.x, header.y);
	return true;
}

bool AmigaGui::validateResources(Common::String &failure) {
	Common::File font;
	if (!font.open("fonts/topaz6/8") || !validAmigaFont(font, 6)) {
		failure = "Missing or invalid original game font: fonts/topaz6/8. Include all supported original game files.";
		return false;
	}
	Common::File busy;
	AmigaPointer pointer;
	if (!busy.open("cursor-busy") || !readAmigaPointer(busy, pointer)) {
		failure = "Cannot read the busy pointer from the original Amiga game interpreter.";
		return false;
	}
	Common::File commands;
	if (!commands.open("command-art") || !validAmigaCommandArt(commands)) {
		failure = "Cannot read command artwork from the original Amiga game interpreter.";
		return false;
	}
	return true;
}

AmigaGui::AmigaGui(MacVentureEngine *engine) : _engine(engine) {
	_screen.create(320, 200, Graphics::PixelFormat::createFormatCLUT8());
	_consolePot = engine->isDejaVu() ? 65535 : 0;
	Common::File font;
	if (!font.open("fonts/topaz6/8") || !validAmigaFont(font, 6))
		error("Amiga MacVenture: Missing game font");
	_smallFont = new Graphics::AmigaFont(&font, true);
	font.close();
	const auto &engineData = engine->getAmigaEngineData();
	_font = new Graphics::AmigaFont(engineData.font.data(), engineData.font.size(), true);
	Common::File about;
	if (about.open("about-menu") && about.size() <= 4096) {
		bool people = false;
		while (!about.eos() && !about.err()) {
			Common::String line = about.readLine();
			if (line.empty() && about.eos())
				break;
			if (line == "---") {
				people = true;
				continue;
			}
			if (line.size() > 38)
				line = line.substr(0, 38);
			auto &rows = people ? _aboutPeople : _aboutRows;
			if (rows.size() < 20)
				rows.push_back(line);
		}
	}
	if (_aboutRows.empty())
		_aboutRows.push_back(engine->getAmigaResources().title());
	_graphics = new Container(engine->getFilePath(kGraphicPathID), true);
	const auto &palette = engine->getAmigaResources().palette();
	g_system->getPaletteManager()->setPalette(palette.data(), 0, 16);
	CursorMan.disableCursorPalette(false);
	CursorMan.showMouse(true);
	_pointers[0] = engineData.pointer;
	Common::File busy;
	if (!busy.open("cursor-busy") || !readAmigaPointer(busy, _pointers[1]))
		error("Amiga MacVenture: Cannot read original busy pointer");
	setWaitCursor(false);
	Common::File commands;
	if (!commands.open("command-art") || !validAmigaCommandArt(commands) || commands.readUint32BE() != MKTAG('M', 'V', 'C', 'C'))
		error("Amiga MacVenture: Missing command artwork");
	for (uint i = 0; i < 8; ++i) {
		const uint width = commands.readUint16BE();
		const uint height = commands.readUint16BE();
		if (width < 10 || width > 60 || height < 12 || height > 14 || commands.size() - commands.pos() < width * height)
			error("Amiga MacVenture: Invalid command artwork");
		_commandPictures[i].create(width, height, Graphics::PixelFormat::createFormatCLUT8());
		for (uint y = 0; y < height; ++y) {
			for (uint x = 0; x < width; ++x) {
				const byte pen = commands.readByte();
				if (pen != 1 && pen != 5)
					error("Amiga MacVenture: Invalid command pen");
				_commandPictures[i].setPixel(x, y, pen);
			}
		}
	}
	Common::File continuation;
	Image::IFFDecoder continuationDecoder;
	if (continuation.open(engine->getAmigaResources().path(engine->isDejaVu() ? 7 : 6)) && continuationDecoder.loadStream(continuation)) {
		const Graphics::Surface *surface = continuationDecoder.getSurface();
		if (surface && surface->w <= 125 && surface->h <= 39 && surface->format.bytesPerPixel == 1)
			_continuePicture.copyFrom(*surface);
	}
	const auto &layout = engine->getAmigaResources().windows();
	const WindowReference refs[] = {kExitsWindow, kCommandsWindow, kSelfWindow, kMainGameWindow, kOutConsoleWindow};
	// Resource layout order is Self, Commands, Exits, Scene, Console, Inventory.
	const uint layoutIndex[] = {2, 1, 0, 3, 4};
	const int16 exitLeft = engine->isUninvited() ? 270 : 271;
	const Common::Rect defaults[] = {{exitLeft, 74, 320, 128}, {195, 0, 320, 39}, {278, 43, 314, 68}, {0, 17, 166, 129}, {0, 138, 320, 200}};
	for (uint i = 0; i < ARRAYSIZE(refs); ++i) {
		WindowData data = {};
		data.refcon = refs[i];
		data.bounds = layout.empty() ? defaults[i] : layout[layoutIndex[i]];
		if (refs[i] == kMainGameWindow && !layout.empty())
			data.scrollPos.x = -1;
		data.visible = true;
		if (refs[i] == kExitsWindow)
			_exitBaseline = data.bounds;
		data.type = kDocument;
		data.title = refs[i] == kExitsWindow ? "Exits" : refs[i] == kOutConsoleWindow ? engine->getAmigaResources().title()
																					  : "";
		_windows.push_back(data);
		_stack.push_back(refs[i]);
	}
}

AmigaGui::~AmigaGui() {
	for (auto &item : _assets)
		delete item._value;
	delete _graphics;
	delete _font;
	delete _smallFont;
}

WindowData &AmigaGui::window(WindowReference reference) {
	for (auto &data : _windows) {
		if (data.refcon == reference)
			return data;
	}
	error("Amiga MacVenture: Invalid window reference %u", uint(reference));
}

const WindowData &AmigaGui::getWindowData(WindowReference reference) { return window(reference); }
Graphics::MacWindow *AmigaGui::findWindow(WindowReference) const { return nullptr; }

Common::Rect AmigaGui::commandBounds(uint index) {
	const Common::Rect outer = window(kCommandsWindow).bounds;
	int left = outer.left + (outer.width() - 118 + 1) / 2;
	for (uint i = index / 4 * 4; i < index; ++i)
		left += _commandPictures[i].w;
	const int top = outer.top + 10 + (index / 4) * 14;
	return Common::Rect(left, top, left + _commandPictures[index].w, top + _commandPictures[index].h);
}

Common::Rect AmigaGui::content(WindowReference reference) const {
	for (const auto &data : _windows) {
		if (data.refcon == reference) {
			Common::Rect rect = data.bounds;
			const bool oldLayout = _engine->getAmigaResources().windows().empty();
			const int side = (reference < kCommandsWindow || reference == kMainGameWindow) && oldLayout ? 4
																										: 2;
			rect.left += reference == kOutConsoleWindow || reference == kExitsWindow ? 4
																					 : side;
			rect.top += reference == kOutConsoleWindow ? 11 : 10;
			rect.right -= reference == kOutConsoleWindow ? 12 : reference < kCommandsWindow ? 14
																							: side;
			rect.bottom -= reference < kCommandsWindow ? 10 : reference == kSelfWindow || (reference == kMainGameWindow && !oldLayout) ? 1
																																	   : 2;
			return rect;
		}
	}
	return Common::Rect();
}

Common::Point AmigaGui::minimumWindowSize(WindowReference reference) const {
	const bool oldLayout = _engine->getAmigaResources().windows().empty();
	if (reference == kOutConsoleWindow)
		return oldLayout ? Common::Point(80, 30) : Common::Point(108, 54);
	return oldLayout ? Common::Point(30, 30) : Common::Point(45, 45);
}

Common::Point AmigaGui::objectOrigin(WindowReference reference) const {
	const Common::Rect inner = content(reference);
	const bool oldLayout = _engine->getAmigaResources().windows().empty();
	if (reference == kSelfWindow && !oldLayout) {
		for (const auto &data : _windows) {
			if (data.refcon == reference)
				return Common::Point(data.bounds.left, data.bounds.top);
		}
	}
	int inset = 0;
	if (reference == kSelfWindow && oldLayout)
		inset = 2;
	else if (reference < kCommandsWindow && !oldLayout)
		inset = 2;
	return Common::Point(inner.left + inset, inner.top);
}

Common::Rect AmigaGui::menuBounds(int menu) const {
	int width = menu == 0 ? 168 : 96;
	if (menu == 0) {
		for (const auto &row : _aboutRows)
			width = MAX<int>(width, _font->getStringWidth(row) + 8);
	}
	const int left = menu == 0 ? 0 : 44;
	const int rows = menu == 0 ? _aboutRows.size() : 5;
	return Common::Rect(left, 9, left + width, 17 + rows * 8);
}

Common::Rect AmigaGui::aboutPeopleBounds() const {
	const bool oldMenu = !_engine->isDejaVu2();
	int width = 80;
	for (const auto &row : _aboutPeople)
		width = MAX<int>(width, _font->getStringWidth(row) + (oldMenu ? 8 : 16));
	const int left = MAX<int>(0, MIN<int>(oldMenu ? 149 : 49, 320 - width));
	const int height = (oldMenu ? 17 : 8) + _aboutPeople.size() * 8;
	const int top = MIN<int>((oldMenu ? 12 : 9) + _aboutRows.size() * 8, 200 - height);
	return Common::Rect(left, top, left + width, top + height);
}

int AmigaGui::menuAtHeading(Common::Point point) const {
	if (!_menuEnabled || point.y < 0 || point.y >= 10)
		return -1;
	if (point.x >= 0 && point.x < 44)
		return 0;
	return point.x >= 46 && point.x < 104 ? 1 : -1;
}

int AmigaGui::menuItemAt(Common::Point point) const {
	if (_menu < 0)
		return -1;
	const Common::Rect bounds = menuBounds(_menu);
	const int rows = _menu == 0 ? _aboutRows.size() : 5;
	if (point.x < bounds.left + 4 || point.x >= bounds.right - 4 || point.y < 13 || point.y >= 13 + rows * 8)
		return -1;
	return (point.y - 13) / 8;
}

WindowReference AmigaGui::at(Common::Point point) const {
	for (int i = int(_stack.size()) - 1; i >= 0; --i) {
		for (const auto &data : _windows) {
			if (data.refcon == _stack[i] && data.visible && data.bounds.contains(point))
				return data.refcon;
		}
	}
	return kNoWindow;
}

ImageAsset *AmigaGui::asset(ObjID object) {
	if (object >= _engine->getGlobalSettings()._numObjects || object * 2 >= _graphics->getItemCount())
		return nullptr;
	if (!_assets.contains(object)) {
		_assets[object] = new ImageAsset(object, _graphics);
		_assets[object]->setAmigaBitmapStyle((_engine->isDejaVu2() || _engine->isShadowgate()) ? kAmigaOccupancyBitmap : (_engine->isUninvited() ? kAmigaUninvitedBitmap : kAmigaDejaVuBitmap));
	}
	return _assets[object];
}

void AmigaGui::text(const Common::String &value, int x, int y, byte pen, int width) {
	_font->drawString(&_screen, value, x, y, width, pen);
}

int AmigaGui::inputTextLeft(const Common::String &visibleText) const {
	// Text entry is centered in pairs of eight-pixel glyph cells.
	const int width = (_font->getStringWidth(visibleText) + 15) & ~15;
	return 10 + (291 - width) / 2;
}

void AmigaGui::smallText(const Common::String &value, int x, int y, byte pen, int width) {
	for (uint i = 0; i < value.size() && int(i * 5 + 5) <= width; ++i)
		_smallFont->drawChar(_screen.surfacePtr(), byte(value[i]), x + i * 5, y, pen);
}

AmigaGui::ScrollLimits AmigaGui::scrollLimits(WindowReference reference) {
	const Common::Rect inner = content(reference);
	if (reference == kOutConsoleWindow) {
		layoutConsole();
		return {0, 0, 0, MAX<int>(0, int(_lines.size()) - int(getConsoleVisibleRows()))};
	}
	const WindowData &data = window(reference);
	const int padding = _engine->getAmigaResources().windows().empty() ? 4 : 0;
	const int trailingPadding = padding ? 6 : 0;
	int left = 0, top = 0, right = 0, bottom = 0;
	bool first = true;
	for (const auto &child : data.children) {
		if (!_engine->isObjVisible(child.obj))
			continue;
		AmigaObjectBounds bounds;
		if (!getCachedObjectBounds(child.obj, bounds)) {
			const Common::Point position = _engine->getObjPosition(child.obj);
			const Common::Point size = getObjMeasures(child.obj);
			bounds = {position.x, position.y, amigaSignedWord(uint16(uint16(position.x) + uint16(size.x))), amigaSignedWord(uint16(uint16(position.y) + uint16(size.y)))};
		}
		if (first) {
			left = bounds.left - padding;
			top = bounds.top - padding;
			right = bounds.right + trailingPadding;
			bottom = bounds.bottom + trailingPadding;
			first = false;
		} else {
			left = MIN<int>(left, bounds.left - padding);
			top = MIN<int>(top, bounds.top - padding);
			right = MAX<int>(right, bounds.right + trailingPadding);
			bottom = MAX<int>(bottom, bounds.bottom + trailingPadding);
		}
	}
	left = CLIP<int>(left, -32768, 32767);
	top = CLIP<int>(top, -32768, 32767);
	right = CLIP<int>(MAX<int>(left, right - inner.width()), left, 32767);
	bottom = CLIP<int>(MAX<int>(top, bottom - inner.height()), top, 32767);
	return {left, top, right, bottom};
}

void AmigaGui::clampScroll(WindowReference reference) {
	if (reference == kOutConsoleWindow) {
		scrollConsoleToPot(_consolePot, true);
		return;
	}
	const ScrollLimits limits = scrollLimits(reference);
	WindowData &data = window(reference);
	data.scrollPos.x = CLIP<int>(data.scrollPos.x, limits.left, limits.right);
	data.scrollPos.y = CLIP<int>(data.scrollPos.y, limits.top, limits.bottom);
	if (_sceneRasters.contains(reference) && _sceneRasters[reference]->scroll != data.scrollPos) {
		refreshObjectBounds(reference);
		_sceneRasters[reference]->scroll = data.scrollPos;
		invalidateScene(reference);
	}
}

Common::Rect AmigaGui::verticalScrollTrack(WindowReference reference) const {
	const Common::Rect inner = content(reference);
	for (const auto &data : _windows) {
		if (data.refcon == reference) {
			if (reference < kCommandsWindow)
				return Common::Rect(inner.right + 2, inner.top, data.bounds.right - 2, inner.bottom);
			return Common::Rect(data.bounds.right - 12, data.bounds.top + 9, data.bounds.right - 2, data.bounds.bottom - 9);
		}
	}
	return Common::Rect();
}

Common::Rect AmigaGui::verticalScrollKnob(WindowReference reference) {
	Common::Rect track = verticalScrollTrack(reference);
	if (reference == kOutConsoleWindow) {
		track.grow(-2);
		const int knob = int(MAX<uint32>(1, (uint32(track.height()) * _consoleBody + 65534) / 65535));
		const int pot = _pointerDown && _gesture == 5 && _gestureWindow == reference ? _consoleScrollPreview : _consolePot;
		const bool positioned = _engine->isDejaVu() && (_consoleThumbPositioned ||
														(_pointerDown && _gesture == 5 && _gestureWindow == reference && _consoleScrollPreview != _consolePot));
		const int offset = positioned ? int((uint64(track.height() - knob) * pot + 32768) / 65536)
									  : int(uint32(track.height() - knob) * pot / 65535);
		return Common::Rect(track.left, track.top + offset, track.right, track.top + offset + knob);
	}
	if (reference < kCommandsWindow) {
		track.left += 2;
		track.right -= 2;
		++track.top;
		--track.bottom;
	}
	const ScrollLimits limits = scrollLimits(reference);
	const int range = limits.bottom - limits.top;
	const int current = reference == kOutConsoleWindow ? (_pointerDown && _gesture == 5 && _gestureWindow == reference ? _consoleScrollPreview : int(_consoleRow)) : int(_pointerDown && _gestureWindow == reference && (_gesture == 5 || _gesture == 8) ? _inventoryScrollPreview.y : window(reference).scrollPos.y) - limits.top;
	const int visible = reference == kOutConsoleWindow ? getConsoleVisibleRows() : content(reference).height();
	const int knob = MIN<int>(track.height(), MAX<int>(5, track.height() * visible / MAX<int>(1, visible + range)));
	const int offset = range ? CLIP<int>(current, 0, range) * (track.height() - knob) / range : 0;
	return Common::Rect(track.left + (reference < kCommandsWindow ? 0 : 1), track.top + offset, track.right, track.top + offset + knob);
}

Common::Rect AmigaGui::horizontalScrollTrack(WindowReference reference) const {
	const Common::Rect inner = content(reference);
	for (const auto &data : _windows) {
		if (data.refcon == reference)
			return Common::Rect(inner.left, inner.bottom + 1, data.bounds.right - 11, data.bounds.bottom - 1);
	}
	return Common::Rect();
}

Common::Rect AmigaGui::horizontalScrollKnob(WindowReference reference) {
	const Common::Rect track = horizontalScrollTrack(reference);
	const ScrollLimits limits = scrollLimits(reference);
	const int range = limits.right - limits.left;
	const int extent = MAX<int>(1, track.width() - 4);
	const int visible = content(reference).width();
	const int knob = MIN<int>(extent, MAX<int>(5, extent * visible / MAX<int>(1, visible + range)));
	const int current = (_pointerDown && _gestureWindow == reference && (_gesture == 6 || _gesture == 9) ? _inventoryScrollPreview.x : window(reference).scrollPos.x) - limits.left;
	const int offset = range ? CLIP<int>(current, 0, range) * (extent - knob) / range : 0;
	return Common::Rect(track.left + 2 + offset, track.top + 1, track.left + 2 + offset + knob, track.bottom - 1);
}

void AmigaGui::frame(const WindowData &data) {
	const Common::Rect r = data.bounds;
	_screen.fillRect(r, 1);
	_screen.fillRect(content(data.refcon), 0);
	if (data.refcon == kOutConsoleWindow) {
		Common::Rect background = content(data.refcon);
		--background.top;
		++background.bottom;
		_screen.fillRect(background, 0);
	}
	_screen.fillRect(Common::Rect(r.left + 1, r.top + 1, r.right - 1, r.top + 9), 1);
	const int titleLeft = r.left + (data.hasCloseBox ? 16 : 4);
	const Common::String title = data.refcon == kOutConsoleWindow && _engine->getAmigaResources().windows().empty() ? "" : data.title;
	const int titleEnd = MIN<int>(r.right - 3, titleLeft + MAX(0, _smallFont->getStringWidth(title)));
	_smallFont->drawString(&_screen, title, titleLeft, r.top + 1, r.right - titleLeft - 3, 0);
	if (_active != data.refcon) {
		for (int y = r.top + 1; y < r.top + 9; ++y) {
			for (int x = titleLeft; x < titleEnd; ++x) {
				if ((x - r.left) % 4 == 1 + 2 * ((y - r.top) % 2))
					_screen.setPixel(x, y, 1);
			}
		}
	}
	const int stripeStart = title.empty() ? r.left + 4 : titleEnd + 3;
	for (int x = stripeStart; x < r.right - 3; ++x) {
		const int phase = (x - r.left + 2) % 4;
		for (int row = 0; row < 2; ++row) {
			if (_active == data.refcon || phase != 3)
				_screen.setPixel(x, r.top + 2 + row * 4, 0);
			if (_active == data.refcon || phase != 1)
				_screen.setPixel(x, r.top + 3 + row * 4, 0);
		}
	}
	if (data.hasCloseBox) {
		_screen.fillRect(Common::Rect(r.left + 2, r.top + 1, r.left + 12, r.top + 9), 0);
		_screen.fillRect(Common::Rect(r.left + 4, r.top + 2, r.left + 10, r.top + 8), 1);
		_screen.fillRect(Common::Rect(r.left + 6, r.top + 4, r.left + 8, r.top + 6), 2);
		const Common::Rect close(r.left, r.top, r.left + 14, r.top + 10);
		if (_pointerDown && _gesture == 3 && _gestureWindow == data.refcon && close.contains(_last)) {
			for (int y = close.top; y < close.bottom; ++y) {
				for (int x = close.left; x < close.right; ++x)
					_screen.setPixel(x, y, *static_cast<const byte *>(_screen.getBasePtr(x, y)) ^ 15);
			}
		}
	}
	if (data.refcon != kCommandsWindow && data.refcon != kMainGameWindow && data.refcon != kSelfWindow && data.refcon != kExitsWindow) {
		const Common::Rect inner = content(data.refcon);
		_screen.fillRect(verticalScrollTrack(data.refcon), 0);
		if (data.refcon == kOutConsoleWindow) {
			const Common::Rect track = verticalScrollTrack(data.refcon);
			_screen.fillRect(Common::Rect(inner.right - 2, track.top, inner.right, track.bottom), 1);
			_screen.drawLine(track.left, track.top, track.right - 1, track.top, 1);
			_screen.drawLine(track.left, track.bottom - 1, track.right - 1, track.bottom - 1, 1);
			_screen.fillRect(Common::Rect(r.right - 16, r.bottom - 9, r.right - 11, r.bottom - 1), 0);
		}
		_screen.fillRect(verticalScrollKnob(data.refcon), data.refcon == kOutConsoleWindow && _pointerDown && _gesture == 5 && _gestureWindow == data.refcon ? 14 : 1);
		if (data.refcon == kOutConsoleWindow) {
			const byte resizeInk = _pointerDown && _gesture == 2 && _gestureWindow == data.refcon ? 13 : 2;
			_screen.fillRect(Common::Rect(r.right - 9, r.bottom - 9, r.right - 6, r.bottom - 6), resizeInk);
			_screen.fillRect(Common::Rect(r.right - 6, r.bottom - 6, r.right - 2, r.bottom - 1), resizeInk);
		}
		if (data.refcon < kCommandsWindow) {
			if (_engine->getAmigaResources().windows().empty())
				_screen.fillRect(Common::Rect(r.left + 2, inner.top, inner.left, inner.bottom), 0);
			const Common::Rect track = horizontalScrollTrack(data.refcon);
			_screen.fillRect(track, 0);
			_screen.fillRect(horizontalScrollKnob(data.refcon), 1);
			if (_pointerDown && _gestureWindow == data.refcon && (_gesture == 5 || _gesture == 6 || _gesture == 8 || _gesture == 9)) {
				const Common::Rect pressed = _gesture == 5 || _gesture == 8 ? verticalScrollTrack(data.refcon) : track;
				for (int y = pressed.top; y < pressed.bottom; ++y) {
					for (int x = pressed.left; x < pressed.right; ++x)
						_screen.setPixel(x, y, *static_cast<const byte *>(_screen.getBasePtr(x, y)) ^ 15);
				}
			}
			const byte resizeInk = _pointerDown && _gesture == 2 && _gestureWindow == data.refcon ? 13 : 2;
			_screen.fillRect(Common::Rect(r.right - 9, r.bottom - 9, r.right - 6, r.bottom - 6), resizeInk);
			_screen.fillRect(Common::Rect(r.right - 6, r.bottom - 6, r.right - 2, r.bottom - 1), resizeInk);
		}
	}
}

void AmigaGui::selfBitmap() {
	const WindowData &data = window(kSelfWindow);
	const Common::Rect inner = content(kSelfWindow);
	const bool recreate = _selfRaster.w != data.bounds.width() || _selfRaster.h != data.bounds.height();
	const bool active = _active == kSelfWindow;
	if (recreate) {
		_selfRaster.create(data.bounds.width(), data.bounds.height(), Graphics::PixelFormat::createFormatCLUT8());
		_selfRaster.clear(0);
		_selfNeedsPaint = true;
	}
	if (recreate || active != _selfFrameActive || data.title != _selfFrameTitle) {
		for (int y = 0; y < _selfRaster.h; ++y) {
			for (int x = 0; x < _selfRaster.w; ++x) {
				const Common::Point screen(x + data.bounds.left, y + data.bounds.top);
				if ((recreate || !inner.contains(screen)) && screen.x >= 0 && screen.y >= 0 && screen.x < _screen.w && screen.y < _screen.h)
					_selfRaster.setPixel(x, y, *static_cast<const byte *>(_screen.getBasePtr(screen.x, screen.y)));
			}
		}
		_selfFrameActive = active;
		_selfFrameTitle = data.title;
	}
	ImageAsset *image = asset(1);
	const Common::Point position = _engine->getObjPosition(1) - data.scrollPos + objectOrigin(kSelfWindow) - Common::Point(data.bounds.left, data.bounds.top);
	if (_selfNeedsPaint) {
		if (_engine->isObjVisible(1)) {
			_selfObjectPosition = _engine->getObjPosition(1);
			if (image)
				image->blitInto(&_selfRaster, position.x, position.y, kBlitBIC);
		} else if (_engine->isDejaVu2() || _engine->isShadowgate()) {
			Common::Rect clear = inner;
			clear.translate(-data.bounds.left, -data.bounds.top);
			_selfRaster.fillRect(clear, 0);
		}
		_selfNeedsPaint = false;
	}
	const bool pressed = _pointerDown && !_gesture && _gestureWindow == kSelfWindow && _gestureObject == 1;
	const bool selected = !_engine->isCommandInProgress() && (_engine->isObjSelected(1) || pressed);
	if (selected && _engine->isObjVisible(1) && image) {
		Graphics::ManagedSurface preview;
		preview.copyFrom(_selfRaster);
		image->blitInto(&preview, position.x, position.y, kBlitXOR);
		_screen.blitFrom(preview, Common::Point(data.bounds.left, data.bounds.top));
	} else {
		_screen.blitFrom(_selfRaster, Common::Point(data.bounds.left, data.bounds.top));
	}
}

void AmigaGui::composeSceneRegion(WindowReference reference, SceneRaster &scene, Graphics::ManagedSurface &target, Common::Rect region, bool selection) {
	region.clip(Common::Rect(target.w, target.h));
	if (region.isEmpty())
		return;
	Graphics::ManagedSurface tile(region.width(), region.height(), Graphics::PixelFormat::createFormatCLUT8());
	tile.blitFrom(scene.background, region, Common::Point());
	const WindowData &data = window(reference);
	const Common::Rect inner = content(reference);
	const Common::Point origin = objectOrigin(reference) - data.scrollPos - Common::Point(inner.left + region.left, inner.top + region.top);
	for (const auto &child : data.children) {
		const bool cached = _objectBounds.contains(child.obj) && _objectBounds[child.obj].window == reference;
		if (cached ? !_objectBounds[child.obj].visible : !_engine->isObjVisible(child.obj))
			continue;
		const Common::Point position = objectPaintPosition(reference, child.obj) + origin;
		const bool pressed = _pointerDown && !_gesture && reference == _gestureWindow && child.obj == _gestureObject;
		const bool selected = selection && !_engine->isCommandInProgress() && (_engine->isObjSelected(child.obj) || pressed);
		if (asset(child.obj))
			asset(child.obj)->blitInto(&tile, position.x, position.y, selected ? kBlitXOR : kBlitBIC);
	}
	target.blitFrom(tile, Common::Point(region.left, region.top));
}

void AmigaGui::objects(WindowReference reference) {
	if (reference == kSelfWindow) {
		selfBitmap();
		return;
	}
	const WindowData &data = window(reference);
	const Common::Rect inner = content(reference);
	if (inner.isEmpty())
		return;
	if (!_sceneRasters.contains(reference))
		_sceneRasters[reference] = Common::SharedPtr<SceneRaster>(new SceneRaster());
	SceneRaster &scene = *_sceneRasters[reference];
	const bool viewportChanged = scene.image.w != inner.width() || scene.image.h != inner.height() || scene.scroll != data.scrollPos;
	if (viewportChanged) {
		refreshObjectBounds(reference);
		scene.scroll = data.scrollPos;
		scene.image.create(inner.width(), inner.height(), Graphics::PixelFormat::createFormatCLUT8());
		scene.background.create(inner.width(), inner.height(), Graphics::PixelFormat::createFormatCLUT8());
		invalidateScene(reference);
	}
	if (scene.backgroundDirty) {
		scene.background.clear(reference < kCommandsWindow ? 8 : 0);
		if (reference == kMainGameWindow && data.objRef && asset(data.objRef))
			asset(data.objRef)->blitInto(&scene.background, _engine->getAmigaResources().windows().empty() ? -1 : 0, 0, kBlitDirect);
		if (reference == kMainGameWindow && _mainPictureOriginClear)
			scene.background.setPixel(0, 0, 15);
		scene.backgroundDirty = false;
	}
	for (const Common::Rect &damage : scene.damage)
		composeSceneRegion(reference, scene, scene.image, damage, false);
	scene.damage.clear();
	Graphics::ManagedSurface preview;
	bool selected = false;
	if (!_engine->isCommandInProgress()) {
		for (const auto &child : data.children) {
			const bool pressed = _pointerDown && !_gesture && reference == _gestureWindow && child.obj == _gestureObject;
			selected |= _engine->isObjSelected(child.obj) || pressed;
		}
	}
	if (reference == kMainGameWindow && _suppressMainCopy) {
		_screen.blitFrom(_forcedMainImage, Common::Point(inner.left, inner.top));
		return;
	}
	if (selected) {
		preview.copyFrom(scene.image);
		for (const auto &child : data.children) {
			const bool pressed = _pointerDown && !_gesture && reference == _gestureWindow && child.obj == _gestureObject;
			if (!_engine->isObjSelected(child.obj) && !pressed)
				continue;
			if (_objectBounds.contains(child.obj) && _objectBounds[child.obj].pendingMeasurement)
				continue;
			const Common::Point position = objectPaintPosition(reference, child.obj) - data.scrollPos + objectOrigin(reference) - Common::Point(inner.left, inner.top);
			const Common::Point size = getObjMeasures(child.obj);
			const int left = MAX<int>(0, position.x), top = MAX<int>(0, position.y);
			const int right = MIN<int>(inner.width(), int(position.x) + size.x), bottom = MIN<int>(inner.height(), int(position.y) + size.y);
			if (right > left && bottom > top)
				composeSceneRegion(reference, scene, preview, Common::Rect(left, top, right, bottom), true);
		}
		_screen.blitFrom(preview, Common::Point(inner.left, inner.top));
	} else {
		_screen.blitFrom(scene.image, Common::Point(inner.left, inner.top));
	}
	if (reference == kMainGameWindow)
		_mainPicturePresented = true;
}

void AmigaGui::layoutConsole() {
	if (usesEncodedConsoleHistory() || usesSynchronousConsoleWriter())
		return;
	layoutAmigaConsole(_console, consoleColumns(), _lines, _lineStarts);
}

void AmigaGui::draw() {
	updateDisplayBeep();
	if (_showDiploma) {
		_screen.blitFrom(_diploma);
		drawDiplomaName(_screen, true);
		_screen.frameRect(Common::Rect(96, 186, 152, 199), _diplomaInk);
		_screen.frameRect(Common::Rect(168, 186, 224, 199), _diplomaInk);
		text("Print", 104, 189, _diplomaInk, 40);
		text("Quit", 180, 189, _diplomaInk, 32);
		g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, 320, 200);
		return;
	}
	_screen.clear(0);
	_screen.fillRect(Common::Rect(0, 0, 320, 10), 14);
	text(_engine->needsClickToContinue() ? "Press any key" : _engine->getAmigaResources().title(), 2, 1, 6, 316);
	if (_engine->shouldShowDejaVuTurnCounter() || _engine->shouldShowAmigaTurnCounter()) {
		const int turns = _engine->isDejaVu() ? _engine->getDejaVuTurnCount() : _engine->getAmigaTurnCount();
		const Common::String counter = Common::String::format("Turn: %d", turns);
		const int width = _font->getStringWidth(counter) + 4;
		const int right = CLIP<int>(window(kCommandsWindow).bounds.left, width, 320);
		_screen.fillRect(Common::Rect(right - width, 0, right, 10), 14);
		text(counter, right - width + 2, 1, 6, width - 4);
	}
	for (WindowReference reference : _stack) {
		const WindowData &data = window(reference);
		if (!data.visible)
			continue;
		frame(data);
		const Common::Rect inner = content(reference);
		if (reference == kCommandsWindow) {
			_screen.fillRect(inner, _engine->needsClickToContinue() ? 2 : 5);
			if (_engine->needsClickToContinue() && _continuePicture.w) {
				_screen.blitFrom(_continuePicture, Common::Point(data.bounds.left, data.bounds.top));
			} else if (_engine->needsClickToContinue()) {
				smallText("Click to Continue", inner.left + 2, inner.top + 5, 1, inner.width() - 4);
			} else {
				static const ControlAction actions[] = {kExamine, kOpen, kClose, kSpeak, kOperate, kGo, kHit, kConsume};
				for (uint i = 0; i < 8; ++i) {
					const Common::Rect bounds = commandBounds(i);
					_screen.blitFrom(_commandPictures[i], Common::Point(bounds.left, bounds.top));
					if (_scriptControlSet ? _scriptControl == actions[i] : (!_engine->isCommandInProgress() && _engine->getSelectedControl() == actions[i])) {
						for (int y = bounds.top; y < bounds.bottom; ++y) {
							for (int x = bounds.left; x < bounds.right; ++x)
								_screen.setPixel(x, y, *static_cast<const byte *>(_screen.getBasePtr(x, y)) ^ 15);
						}
					}
				}
			}
		} else if (reference == kSelfWindow) {
			objects(reference);
		} else if (reference == kOutConsoleWindow) {
			layoutConsole();
			Common::Array<Common::String> visibleLines;
			Common::Array<uint32> starts;
			const Common::Array<Common::String> *lines = &_lines;
			uint first = _consoleRow;
			if (!usesEncodedConsoleHistory() && !usesSynchronousConsoleWriter() && _consoleCharacter != 0xffffffff) {
				layoutAmigaConsole(_console.substr(MIN<uint32>(_consoleCharacter, _console.size())), consoleColumns(), visibleLines, starts, true, _engine->isDejaVu());
				lines = &visibleLines;
				first = 0;
			}
			for (uint i = first; i < lines->size() && i < first + getConsoleVisibleRows(); ++i)
				text((*lines)[i], inner.left, inner.top + (i - first) * 8, 1, inner.width());
		} else if (reference == kExitsWindow) {
			const bool oldLayout = _engine->getAmigaResources().windows().empty();
			Common::Rect background = data.bounds;
			background.left += oldLayout ? 4 : 2;
			background.top += 10;
			background.right -= oldLayout ? 4 : 2;
			background.bottom -= oldLayout ? 2 : 1;
			_screen.fillRect(background, !_engine->isCommandInProgress() && !_engine->isDejaVu2() && _selectedExit == _engine->getParent(1) ? 14 : 8);
			for (int y = 0; y < MIN<int>(inner.height(), _exitRaster.h); ++y) {
				for (int x = 0; x < MIN<int>(inner.width(), _exitRaster.w); ++x) {
					const byte pen = *static_cast<const byte *>(_exitRaster.getBasePtr(x, y));
					if (pen != 255)
						_screen.setPixel(inner.left + x, inner.top + y, pen);
				}
			}
		} else {
			objects(reference);
		}
		if (reference == kMainGameWindow && _mainInverted) {
			Common::Rect flash = inner;
			if (!_engine->isDejaVu()) {
				const int left = data.bounds.left + (_engine->isUninvited() ? 4 : 2);
				const int top = data.bounds.top + 10;
				flash = Common::Rect(left, top, left + 162, top + (_engine->isUninvited() ? 110 : 101));
				// The temporary flash clip must not alter the retained scene or
				// the clip used by subsequent window painting.
				flash.clip(data.bounds);
				flash.clip(Common::Rect(0, 0, _screen.w, _screen.h));
			}
			for (int y = flash.top; y < flash.bottom; ++y) {
				for (int x = flash.left; x < flash.right; ++x)
					*static_cast<byte *>(_screen.getBasePtr(x, y)) ^= 15;
			}
		}
	}
	if (_pointerDown && _moved && !_gesture && _gestureObject && _gestureWindow != kNoWindow) {
		const WindowData &source = window(_gestureWindow);
		const Common::Point travel = _last - _press;
		for (const auto &child : source.children) {
			if (child.obj != _gestureObject && !_engine->isObjSelected(child.obj))
				continue;
			ImageAsset *image = asset(child.obj);
			if (image) {
				const Common::Point position = _engine->getObjPosition(child.obj) - source.scrollPos + objectOrigin(_gestureWindow) + travel;
				image->blitInto(&_screen, position.x, position.y, kBlitBIC);
			}
		}
	}
	if (_pointerDown && _moved && _gesture == kRectangleSelection) {
		const Common::Rect bounds = selectionBounds(_last);
		for (int y = bounds.top; y < bounds.bottom; ++y) {
			for (int x = bounds.left; x < bounds.right; ++x) {
				// The closed complement outline visits its starting pixel twice.
				if ((x == bounds.left || x == bounds.right - 1 || y == bounds.top || y == bounds.bottom - 1) && Common::Point(x, y) != _press)
					_screen.setPixel(x, y, *static_cast<const byte *>(_screen.getBasePtr(x, y)) ^ 15);
			}
		}
	}
	if (_pointerDown && _moved && (_gesture == 1 || _gesture == 2)) {
		for (int y = _gestureBounds.top; y < _gestureBounds.bottom; ++y) {
			for (int x = _gestureBounds.left; x < _gestureBounds.right; ++x) {
				if (x < _gestureBounds.left + 2 || x >= _gestureBounds.right - 2 || y == _gestureBounds.top || y == _gestureBounds.bottom - 1)
					_screen.setPixel(x, y, *static_cast<const byte *>(_screen.getBasePtr(x, y)) ^ 15);
			}
		}
	}
	if (_dialog == 2) {
		_screen.fillRect(Common::Rect(5, 60, 305, 124), 4);
		_screen.fillRect(Common::Rect(7, 70, 303, 123), 0);
		const Common::String title = "Click in Box to Enter Text";
		text(title, 9, 61, 1, 292);
		for (int x = 12 + _font->getStringWidth(title); x < 302; ++x) {
			for (int row = 0; row < 2; ++row) {
				_screen.setPixel(x, 62 + row * 4, 1);
				_screen.setPixel(x, 63 + row * 4, 1);
			}
		}
		Common::Array<Common::String> promptLines;
		_font->wordWrapText(_prompt, 292, promptLines);
		for (uint i = 0; i < promptLines.size() && 74 + int(i) * 9 + _font->getFontHeight() <= 97; ++i)
			text(promptLines[i], 11, 74 + int(i) * 9, 1, 291);
		_screen.frameRect(Common::Rect(10, 97, 301, 107), 6);
		const uint start = _inputCursor > 30 ? _inputCursor - 30 : 0;
		const Common::String visible = _input.substr(start, 30);
		const int left = inputTextLeft(visible);
		const int caret = left + (_inputCursor - start) * 8;
		if (_inputActive)
			_screen.fillRect(Common::Rect(caret, 98, caret + 8, 106), 15);
		text(visible, left, 98, 1, 280);
		_screen.fillRect(Common::Rect(27, 112, 93, 122), 3);
		_screen.frameRect(Common::Rect(27, 112, 93, 122), 8);
		text("CANCEL", 36, 113, 1, 56);
		_screen.fillRect(Common::Rect(223, 112, 273, 122), 6);
		_screen.frameRect(Common::Rect(223, 112, 273, 122), 8);
		text("OK", 240, 113, 1, 32);
	} else if (_dialog == 4 || _dialog == 6 || _dialog == 7) {
		if (_dialog == 7) {
			_screen.fillRect(Common::Rect(0, 0, 235, 44), 1);
			_screen.fillRect(Common::Rect(210, 0, 212, 10), 0);
			_screen.fillRect(Common::Rect(227, 0, 229, 10), 0);
			_screen.fillRect(Common::Rect(214, 1, 221, 7), 0);
			_screen.fillRect(Common::Rect(216, 2, 219, 6), 1);
			_screen.fillRect(Common::Rect(4, 2, 207, 4), 0);
			_screen.fillRect(Common::Rect(4, 6, 207, 8), 0);
		}
		_screen.fillRect(Common::Rect(2, 10, 233, 43), 0);
		_screen.fillRect(Common::Rect(4, 11, 231, 42), 1);
		_screen.fillRect(Common::Rect(5, 12, 230, 41), 0);
		_screen.fillRect(Common::Rect(7, 13, 228, 40), 1);
		text(_dialog == 7 ? "You haven't saved the game!" : _dialog == 4 ? "Do you want to play again?"
																		 : "Select:",
			 _dialog == 4 ? 10 : 9, 14, 4, 216);
		for (uint i = 0; i < 2; ++i) {
			const Common::Rect bounds = restartButtonBounds(i);
			_screen.fillRect(bounds, 3);
			_screen.fillRect(Common::Rect(bounds.left + 2, bounds.top + 1, bounds.right - 2, bounds.bottom - 1), 1);
			_screen.fillRect(Common::Rect(bounds.left + 2, bounds.top + 2, bounds.right - 2, bounds.bottom - 2), 0);
			const bool adjacentChoice = _dialog == 6 && i == 0;
			_screen.fillRect(Common::Rect(bounds.left + 4, bounds.top + 3, bounds.right - (adjacentChoice ? 3 : 4), bounds.bottom - 3), 1);
			const Common::String label = restartButtonLabel(i);
			text(label, bounds.left + (bounds.width() - _font->getStringWidth(label)) / 2 + int(adjacentChoice), 26, (_dialog == 6 ? i == 1 : i == 0) ? 6 : 3, bounds.width() - 8);
		}
		if (_dialog == 6) {
			// The adjacent gadget borders overlap at the shared corners.
			_screen.setPixel(94, 23, 3);
			_screen.setPixel(94, 36, 3);
		}
	} else if (_dialog) {
		_screen.fillRect(Common::Rect(24, 56, 296, 134), 4);
		_screen.fillRect(Common::Rect(26, 66, 294, 132), 0);
		text(_prompt, 30, 57, 1, 260);
		if (_dialog != 5) {
			text("Start a new game, open a saved", 32, 76, 1, 256);
			text("game, or quit.", 32, 86, 1, 256);
		}
		const char *labels[] = {"New", "Open", "Quit"};
		for (uint i = 0; i < (_dialog == 5 ? 1U : 3U); ++i) {
			const int left = _dialog == 5 ? 132 : 48 + i * 80;
			const Common::String label = _dialog == 5 ? "OK" : labels[i];
			_screen.fillRect(Common::Rect(left, 112, left + 56, 122), 14);
			_screen.frameRect(Common::Rect(left, 112, left + 56, 122), 8);
			text(label, left + (56 - _font->getStringWidth(label)) / 2, 113, 1, 54);
		}
	}
	if (_menuOpen) {
		_screen.fillRect(Common::Rect(0, 0, 320, 10), 1);
		if (_menuEnabled) {
			if (_menu >= 0)
				_screen.fillRect(_menu == 0 ? Common::Rect(0, 0, 44, 10) : Common::Rect(46, 0, 104, 10), 14);
			text("About", 3, 1, _menu == 0 ? 15 : 0, 40);
			text("Project", 47, 1, _menu == 1 ? 15 : 0, 56);
		}
	}
	if (_menu >= 0) {
		static const char *entries[] = {"New", "Load", "Save", "Save As ...", "Quit"};
		const int rows = _menu == 0 ? _aboutRows.size() : ARRAYSIZE(entries);
		const Common::Rect bounds = menuBounds(_menu);
		_screen.fillRect(bounds, 0);
		_screen.fillRect(Common::Rect(bounds.left + 2, bounds.top + 1, bounds.right - 2, bounds.bottom - 1), 1);
		for (int i = 0; i < rows; ++i) {
			const bool highlight = i == _menuRow && !(_menu == 0 && i == rows - 1 && !_aboutPeople.empty());
			if (highlight)
				_screen.fillRect(Common::Rect(bounds.left + 4, 13 + i * 8, bounds.right - 4, 21 + i * 8), 14);
			text(_menu == 0 ? _aboutRows[i] : entries[i], bounds.left + 4, 13 + i * 8, highlight ? 11 : 4, bounds.width() - 8);
		}
		if (_menu == 0 && _aboutExpanded && !_aboutPeople.empty()) {
			const Common::Rect people = aboutPeopleBounds();
			_screen.fillRect(people, 0);
			_screen.fillRect(Common::Rect(people.left + 2, people.top + 1, people.right - 2, people.bottom - 1), 1);
			for (uint i = 0; i < _aboutPeople.size(); ++i)
				text(_aboutPeople[i], people.left + 4, people.top + (_engine->isDejaVu2() ? 4 : 13) + i * 8, 4, people.width() - 8);
		}
	}
	g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, 320, 200);
	_dirty = false;
}

Common::Rect AmigaGui::selectionBounds(Common::Point end) const {
	const Common::Rect inner = content(_gestureWindow);
	end.x = CLIP<int>(end.x, inner.left, inner.right - 1);
	end.y = CLIP<int>(end.y, inner.top, inner.bottom - 1);
	return Common::Rect(MIN(_press.x, end.x), MIN(_press.y, end.y), MAX(_press.x, end.x) + 1, MAX(_press.y, end.y) + 1);
}

Common::Rect AmigaGui::selectionQueryBounds(Common::Point end) {
	const WindowData &data = window(_gestureWindow);
	if (_engine->isDejaVu()) {
		Common::Rect bounds = selectionBounds(end);
		const Common::Point origin = data.scrollPos - objectOrigin(_gestureWindow);
		bounds.translate(origin.x, origin.y);
		return bounds;
	}
	const Common::Point windowOrigin(data.bounds.left, data.bounds.top);
	const Common::Point nativeScroll = data.scrollPos - (objectOrigin(_gestureWindow) - windowOrigin);
	return amigaSelectionQuery(_press, end, windowOrigin, nativeScroll);
}

void AmigaGui::completeRectangleSelection(Common::Point end) {
	if (_gestureWindow == kNoWindow)
		return;
	const WindowData &data = window(_gestureWindow);
	const Common::Rect bounds = selectionQueryBounds(end);
	Common::Array<ObjID> objects;
	for (const auto &child : data.children) {
		const Common::Rect childBounds = _engine->getObjBounds(child.obj);
		if (!bounds.isEmpty() && !childBounds.isEmpty() &&
			(!_engine->isDejaVu() || _engine->isObjVisible(child.obj)) &&
			_engine->isObjClickable(child.obj) && bounds.intersects(childBounds))
			objects.push_back(child.obj);
	}
	_engine->finishAmigaRectangleSelection(_gestureWindow, objects, _modifiedRectangleCapture, _doubleClick);
}

bool AmigaGui::dispatchObjectPress(ObjID object, WindowReference reference, bool allowCapture) {
	const bool noCommand = _engine->getSelectedControl() == kNoCommand;
	_modifiedObjectCapture = (_engine->isDejaVu2() || _engine->isShadowgate()) && (_pressModifiers & Common::KBD_SHIFT);
	const bool capture = _engine->beginAmigaObjectPress(object, reference, _modifiedObjectCapture, _doubleClick, allowCapture);
	if (noCommand && _engine->getSelectedControl() == kActivateObject && (_engine->isDejaVu2() || _engine->isShadowgate()))
		_clickHistory.reset();
	return capture;
}

bool AmigaGui::ownsCaptureKey(const Common::Event &event) const {
	return hasPendingCommandCapture() && (event.type == Common::EVENT_KEYDOWN || event.type == Common::EVENT_KEYUP);
}

bool AmigaGui::completeRectangleButton(const Common::Event &event) {
	if (_pointerDown && _gesture == kRectangleSelection &&
		(event.type == Common::EVENT_LBUTTONDOWN || event.type == Common::EVENT_LBUTTONUP ||
		 event.type == Common::EVENT_RBUTTONDOWN || event.type == Common::EVENT_RBUTTONUP)) {
		completeRectangleSelection(event.mouse);
		cancelInteraction();
		return event.type != Common::EVENT_RBUTTONDOWN;
	}
	return false;
}

void AmigaGui::dispatchMenuPick(int menu, int row) {
	if (hasPendingObjectCapture() || _engine->needsClickToContinue() || _engine->isSessionEnding())
		return;
	if (menu == 1 && row >= 0)
		_pendingMenuAction = 1 + row;
	if (menu == 0 && row >= 0) {
		const AmigaMenuSoundPolicy policy = _engine->isDejaVu2() ? kDejaVu2MenuSound : (_engine->isShadowgate() ? kShadowgateMenuSound : kNoAmigaMenuSound);
		const int16 cue = _menuSoundCounter.select(policy, menu, row);
		if (cue >= 0)
			_pendingMenuSounds.push_back(cue);
	}
	processPendingMenuAction();
}

bool AmigaGui::processEvent(Common::Event &event) {
	if (ownsCaptureKey(event))
		return true;
	if (event.type == Common::EVENT_LBUTTONDOWN && !_dialog && !_showDiploma && !_menuOpen && !_engine->needsClickToContinue()) {
		// Backends without occurrence timestamps use the button-down dispatch time.
		const uint32 timestamp = event.hasMouseButtonTimestamp ? event.mouseButtonTimestamp : g_system->getMillis();
		// The shared explicit preference overrides the engine's own default.
		const int configured = ConfMan.hasKey("double_click_time") ? ConfMan.getInt("double_click_time") : 0;
		_doubleClick = _clickHistory.press(timestamp, configured > 0 ? uint32(configured) : 1500);
		if (at(event.mouse) == kNoWindow && (_engine->isDejaVu2() || _engine->isShadowgate()))
			_clickHistory.reset();
	}
	// Intuition consumes the pointer gesture and sends one completed menu pick.
	const bool menuPointerEvent = !_dialog && !_showDiploma &&
								  (event.type == Common::EVENT_RBUTTONDOWN ||
								   (_menuOpen && (event.type == Common::EVENT_MOUSEMOVE || event.type == Common::EVENT_RBUTTONUP)));
	// Passive host pointer motion does not produce a window IDCMP message.
	const bool passivePointerEvent = event.type == Common::EVENT_MOUSEMOVE && !_pointerDown;
	if (!menuPointerEvent && !passivePointerEvent)
		_menuSoundCounter.nonMenuEvent();
	if (event.type == Common::EVENT_QUIT || event.type == Common::EVENT_RETURN_TO_LAUNCHER)
		return false;

	if (_showDiploma) {
		handleDiplomaEvent(event);
		return true;
	}
	if (_dialog) {
		if (_dialog == 4 || _dialog == 6 || _dialog == 7) {
			if (event.type == Common::EVENT_LBUTTONUP) {
				for (uint i = 0; i < 2; ++i) {
					if (restartButtonBounds(i).contains(event.mouse)) {
						if (_dialog == 7) {
							finishUnsavedMenuAction(i == 0);
						} else if (_dialog == 4) {
							if (i == 0)
								_dialog = 6;
							else
								_engine->requestQuit();
						} else if (i == 0) {
							_dialog = 0;
							_engine->newGame();
						} else {
							_dialog = 0;
							const SaveLoadDialogResult result = _engine->runSaveLoadDialog(false);
							if (result == kSaveLoadCanceled)
								_engine->resumeDeathAfterCanceledLoad();
							else if (result == kSaveLoadFailed)
								_dialog = 6;
						}
						markRedraw();
						break;
					}
				}
			}
			return true;
		}
		if (event.type == Common::EVENT_KEYDOWN) {
			if (_dialog == 2 && !_inputActive)
				return true;
			if (_dialog == 2 && event.kbd.keycode == Common::KEYCODE_BACKSPACE) {
				if (_inputCursor)
					_input.deleteChar(--_inputCursor);
			} else if (_dialog == 2 && event.kbd.keycode == Common::KEYCODE_DELETE) {
				if (_inputCursor < _input.size())
					_input.deleteChar(_inputCursor);
			} else if (_dialog == 2 && event.kbd.keycode == Common::KEYCODE_LEFT) {
				if (_inputCursor)
					--_inputCursor;
			} else if (_dialog == 2 && event.kbd.keycode == Common::KEYCODE_RIGHT) {
				_inputCursor = MIN<uint>(_input.size(), _inputCursor + 1);
			} else if (_dialog == 2 && event.kbd.keycode == Common::KEYCODE_HOME) {
				_inputCursor = 0;
			} else if (_dialog == 2 && event.kbd.keycode == Common::KEYCODE_END) {
				_inputCursor = _input.size();
			} else if (_dialog == 2 && event.kbd.ascii >= 32 && event.kbd.ascii < 127 && _input.size() < 79) {
				_input.insertChar(char(event.kbd.ascii), _inputCursor++);
			} else if (event.kbd.keycode == Common::KEYCODE_RETURN) {
				const uint dialog = _dialog;
				_dialog = 0;
				if (dialog == 2)
					_engine->setTextInput(_input);
				else if (dialog != 5)
					_engine->newGame();
			} else if (event.kbd.keycode == Common::KEYCODE_ESCAPE) {
				if (_dialog == 2) {
					if (_input.size() < 79)
						_input.insertChar(char(27), _inputCursor++);
				} else if (_dialog == 5) {
					_dialog = 0;
				}
			}
		} else if (_dialog == 2 && event.type == Common::EVENT_LBUTTONDOWN) {
			_inputActive = Common::Rect(10, 97, 301, 107).contains(event.mouse);
			if (_inputActive) {
				const uint start = _inputCursor > 30 ? _inputCursor - 30 : 0;
				const Common::String visible = _input.substr(start, 30);
				const int left = inputTextLeft(visible);
				_inputCursor = start + uint(CLIP<int>((event.mouse.x - left + 4) / 8, 0, int(visible.size())));
			}
		} else if (event.type == Common::EVENT_LBUTTONUP && event.mouse.y >= 112 && event.mouse.y < 122 && (_dialog != 2 || (event.mouse.y >= 112 && event.mouse.y < 122 && ((event.mouse.x >= 27 && event.mouse.x < 93) || (event.mouse.x >= 223 && event.mouse.x < 273))))) {
			if (_dialog != 2 && _dialog != 5 && !((event.mouse.x >= 48 && event.mouse.x < 104) || (event.mouse.x >= 128 && event.mouse.x < 184) || (event.mouse.x >= 208 && event.mouse.x < 264)))
				return true;
			if (_dialog == 5 && (event.mouse.x < 132 || event.mouse.x >= 188))
				return true;
			const uint dialog = _dialog;
			_dialog = 0;
			if (dialog == 2) {
				if (event.mouse.x >= 223 && event.mouse.x < 273)
					_engine->setTextInput(_input);
				else
					_engine->cancelTextInput();
			} else if (dialog == 5) {
				markRedraw();
			} else if (event.mouse.x < 120) {
				_engine->newGame();
			} else if (event.mouse.x < 220) {
				_engine->scummVMSaveLoadDialog(false);
			} else {
				_engine->requestQuit();
			}
		}
		return true;
	}
	if (_engine->needsClickToContinue() && !_consoleInputSession.active())
		beginConsoleContinuation();
	if (_engine->needsClickToContinue() && !_engine->isAmigaInputFromMainPort() && !_menuOpen && !_engine->isWaitingForSound() &&
		(event.type == Common::EVENT_LBUTTONDOWN || event.type == Common::EVENT_LBUTTONUP ||
		 event.type == Common::EVENT_RBUTTONDOWN || event.type == Common::EVENT_RBUTTONUP) &&
		at(event.mouse) == kCommandsWindow && content(kCommandsWindow).contains(event.mouse) && !_pointerDown) {
		_menuSoundCounter.nonMenuEvent();
		const bool leftButton = event.type == Common::EVENT_LBUTTONDOWN || event.type == Common::EVENT_LBUTTONUP;
		const bool pressed = event.type == Common::EVENT_LBUTTONDOWN || event.type == Common::EVENT_RBUTTONDOWN;
		if (_consoleInputSession.mouse(true, leftButton, pressed) == kAdvanceConsoleInput)
			_engine->selectControl(kClickToContinue);
		return true;
	}
	if (completeRectangleButton(event))
		return true;
	if (event.type == Common::EVENT_RBUTTONDOWN) {
		if (_pointerDown && ((_engine->isDejaVu2() && !_gesture && _gestureObject) ||
							 (!_engine->isDejaVu() && _gesture == kRectangleSelection))) {
			if (_objectCapture)
				_engine->finishAmigaObjectPress(_modifiedObjectCapture);
			cancelInteraction();
		}
		_menuEnabled = _engine->isWaitingForSound() || (!_engine->needsClickToContinue() && _engine->canSaveGameStateCurrently());
		_menuOpen = true;
		_menu = menuAtHeading(event.mouse);
		_menuRow = -1;
		_aboutExpanded = false;
		return true;
	}
	if (event.type == Common::EVENT_RBUTTONUP && _menuOpen) {
		const int menu = _menu;
		const int row = menuItemAt(event.mouse);
		_menuOpen = false;
		_menu = -1;
		_aboutExpanded = false;
		dispatchMenuPick(menu, row);
		return true;
	}
	if (event.type == Common::EVENT_MOUSEMOVE && _menuOpen) {
		if (event.mouse.y < 10) {
			_menu = menuAtHeading(event.mouse);
			_menuRow = -1;
			_aboutExpanded = false;
		} else if (_menu == 0 && _aboutExpanded && aboutPeopleBounds().contains(event.mouse)) {
			return true;
		} else {
			_menuRow = menuItemAt(event.mouse);
			_aboutExpanded = _menu == 0 && _menuRow == int(_aboutRows.size()) - 1 && !_aboutPeople.empty();
		}
		return true;
	}
	if (_menuOpen || _engine->isWaitingForSound())
		return true;
	if (_engine->needsClickToContinue() && event.type == Common::EVENT_LBUTTONDOWN && !_pointerDown) {
		const WindowReference reference = at(event.mouse);
		const bool mainPort = _engine->isAmigaInputFromMainPort() || (reference == kNoWindow ? Common::Rect(0, 10, 320, 200).contains(event.mouse)
																							 : reference != kCommandsWindow && content(reference).contains(event.mouse));
		if (mainPort) {
			if (reference != kNoWindow)
				bringToFront(reference);
			if (_consoleInputSession.mouse(false, true, true) == kFeedbackConsoleInput)
				_engine->playConsoleFeedback();
			return true;
		}
	}
	if (_engine->needsClickToContinue() && (event.type == Common::EVENT_KEYDOWN || event.type == Common::EVENT_KEYUP)) {
		const bool released = event.type == Common::EVENT_KEYUP;
		const AmigaConsoleInputAction action = _engine->isAmigaInputFromMainPort() ? _consoleInputSession.keyFromMainPort(released) : _consoleInputSession.key(released);
		if (!event.kbdRepeat && action == kAdvanceConsoleInput)
			_engine->selectControl(kClickToContinue);
		return true;
	}
	if (event.type == Common::EVENT_KEYDOWN) {
		if (event.kbd.keycode == Common::KEYCODE_F5)
			_engine->scummVMSaveLoadDialog(true);
		else if (event.kbd.keycode == Common::KEYCODE_F7)
			_engine->scummVMSaveLoadDialog(false);
		return true;
	}
	if (event.type == Common::EVENT_LBUTTONDOWN) {
		_press = _last = event.mouse;
		_pressModifiers = _engine->getInputModifiers();
		_pointerDown = true;
		_objectCapture = false;
		_modifiedObjectCapture = false;
		_modifiedRectangleCapture = (_engine->isDejaVu2() || _engine->isShadowgate()) && (_pressModifiers & Common::KBD_SHIFT);
		_moved = false;
		_gestureWindow = at(event.mouse);
		_gestureObject = 0;
		_gesture = 0;
		if (_gestureWindow == kNoWindow)
			return true;
		WindowData &data = window(_gestureWindow);
		_gestureBounds = data.bounds;
		_inventoryScrollPreview = data.scrollPos;
		const Common::Rect inner = content(_gestureWindow);
		Common::Rect verticalTrack = verticalScrollTrack(_gestureWindow);
		if (_gestureWindow == kOutConsoleWindow) {
			verticalTrack.left -= 2;
			verticalTrack.right += 2;
		}
		if (event.mouse.y < data.bounds.top + 10) {
			if (_gestureWindow == kCommandsWindow)
				_gesture = 1;
			else if (data.hasCloseBox && event.mouse.x < data.bounds.left + 14)
				_gesture = 3;
			else
				_gesture = 1;
		} else if ((_gestureWindow < kCommandsWindow || _gestureWindow == kOutConsoleWindow) && event.mouse.x >= data.bounds.right - 10 && event.mouse.y >= data.bounds.bottom - 10) {
			_gesture = 2;
		} else if ((_gestureWindow < kCommandsWindow || _gestureWindow == kOutConsoleWindow) && verticalTrack.contains(event.mouse)) {
			_gesture = 5;
			if (_gestureWindow == kOutConsoleWindow) {
				_consoleScrollPreview = _consolePot;
				Common::Rect knob = verticalScrollKnob(_gestureWindow);
				_consoleGestureKnob = knob.top - verticalScrollTrack(_gestureWindow).top - 2;
				knob.left -= 4;
				knob.right += 4;
				knob.top -= 2;
				knob.bottom += 2;
				if (!knob.contains(event.mouse)) {
					_gesture = 7;
					_consoleThumbPositioned = false;
					const int direction = event.mouse.y < knob.top ? -1 : 1;
					const uint step = _consoleBody == 65535 ? 65535 : uint32(65535) * _consoleBody / (65535 - _consoleBody);
					scrollConsoleToPot(uint16(CLIP<int>(_consolePot + direction * int(step), 0, 65535)));
					// The last upward page reaches the beginning before the pot reaches zero.
					if (direction < 0 && _consolePot < step) {
						_consoleCharacter = 0;
						_consoleRow = 0;
					}
				}
				_consoleScrollPreview = _consolePot;
			} else {
				const Common::Rect knob = verticalScrollKnob(_gestureWindow);
				if (!knob.contains(event.mouse)) {
					_gesture = 8;
					const ScrollLimits limits = scrollLimits(_gestureWindow);
					const int direction = event.mouse.y < knob.top ? -1 : 1;
					_inventoryScrollPreview.y = CLIP<int>(int(data.scrollPos.y) + direction * inner.height(), limits.top, limits.bottom);
				}
			}
			if (_gestureWindow != kOutConsoleWindow)
				clampScroll(_gestureWindow);
			_consoleGesturePot = _consolePot;
			_gestureScroll = _gestureWindow == kOutConsoleWindow ? Common::Point() : data.scrollPos;
		} else if (_gestureWindow < kCommandsWindow && horizontalScrollTrack(_gestureWindow).contains(event.mouse)) {
			_gesture = 6;
			const Common::Rect knob = horizontalScrollKnob(_gestureWindow);
			if (!knob.contains(event.mouse)) {
				_gesture = 9;
				const ScrollLimits limits = scrollLimits(_gestureWindow);
				const int direction = event.mouse.x < knob.left ? -1 : 1;
				_inventoryScrollPreview.x = CLIP<int>(int(data.scrollPos.x) + direction * inner.width(), limits.left, limits.right);
			}
			_gestureScroll = data.scrollPos;
		} else if (inner.contains(event.mouse) && _gestureWindow != kCommandsWindow && _gestureWindow != kExitsWindow && _gestureWindow != kOutConsoleWindow) {
			const Common::Point p = event.mouse - objectOrigin(_gestureWindow) + data.scrollPos;
			for (const auto &child : data.children) {
				if (child.obj == 1 && !_engine->isObjVisible(1))
					continue;
				const Common::Point local = p - objectPaintPosition(_gestureWindow, child.obj);
				if (_engine->isObjClickable(child.obj) && asset(child.obj) && asset(child.obj)->isPointInside(local))
					_gestureObject = child.obj;
			}
			if (!_gestureObject && _gestureWindow < kCommandsWindow) {
				if (_engine->isAmigaDestinationPending()) {
					bringToFront(_gestureWindow);
					dispatchObjectPress(0, _gestureWindow, false);
					cancelInteraction();
					return true;
				}
				_gesture = kRectangleSelection;
				if (!_modifiedRectangleCapture)
					_engine->unselectAll();
			}
		}
		bringToFront(_gestureWindow);
		if (!_gesture && _gestureWindow == kExitsWindow && content(kExitsWindow).contains(event.mouse)) {
			dispatchObjectPress(pickExit(event.mouse - Common::Point(inner.left, inner.top)), kExitsWindow, false);
			cancelInteraction();
		} else if (!_gesture && (_gestureObject || _gestureWindow == kMainGameWindow)) {
			_objectCapture = dispatchObjectPress(_gestureObject, _gestureWindow, _gestureObject != 0);
			if (!_objectCapture)
				cancelInteraction();
		}
		return true;
	}
	if (event.type == Common::EVENT_MOUSEMOVE && _pointerDown && _gestureWindow != kNoWindow) {
		WindowData &data = window(_gestureWindow);
		Common::Point pointer = event.mouse;
		if (_gesture == 1) {
			const Common::Point grab = _press - Common::Point(data.bounds.left, data.bounds.top);
			pointer.x = CLIP<int>(pointer.x, grab.x, 320 - data.bounds.width() + grab.x);
			pointer.y = CLIP<int>(pointer.y, grab.y, 200 - data.bounds.height() + grab.y);
		} else if (_gesture == 2) {
			const Common::Point minimum = minimumWindowSize(_gestureWindow);
			const Common::Point grab = Common::Point(data.bounds.right, data.bounds.bottom) - _press;
			pointer.x = CLIP<int>(pointer.x, data.bounds.left + MIN<int>(minimum.x, 320 - data.bounds.left) - grab.x, 320 - grab.x);
			pointer.y = CLIP<int>(pointer.y, data.bounds.top + MIN<int>(minimum.y, 200 - data.bounds.top) - grab.y, 200 - grab.y);
		}
		if (pointer != event.mouse) {
			g_system->warpMouse(pointer.x, pointer.y);
			event.mouse = pointer;
		}
		const Common::Point delta = event.mouse - _last;
		if (!_gesture && _gestureObject)
			_moved |= amigaObjectDragCaptured(_engine->isDejaVu2() || _engine->isShadowgate(), event.mouse.x - _press.x, event.mouse.y - _press.y);
		else
			_moved |= ABS(event.mouse.x - _press.x) + ABS(event.mouse.y - _press.y) > 3;
		if (_gesture == 1) {
			_gestureBounds.translate(CLIP<int>(delta.x, -_gestureBounds.left, 320 - _gestureBounds.right), CLIP<int>(delta.y, -_gestureBounds.top, 200 - _gestureBounds.bottom));
		} else if (_gesture == 2) {
			const Common::Point minimum = minimumWindowSize(_gestureWindow);
			const int width = MIN<int>(minimum.x, 320 - data.bounds.left);
			const int height = MIN<int>(minimum.y, 200 - data.bounds.top);
			_gestureBounds.right = MAX<int>(data.bounds.left + width, MIN<int>(320, data.bounds.right + event.mouse.x - _press.x));
			_gestureBounds.bottom = MAX<int>(data.bounds.top + height, MIN<int>(200, data.bounds.bottom + event.mouse.y - _press.y));
		} else if (_gesture == 5 || _gesture == 6) {
			const ScrollLimits limits = scrollLimits(_gestureWindow);
			if (_gesture == 5) {
				if (_gestureWindow == kOutConsoleWindow) {
					const int travel = verticalScrollTrack(_gestureWindow).height() - 4 - verticalScrollKnob(_gestureWindow).height();
					if (_engine->isDejaVu()) {
						const int pixel = CLIP<int>(_consoleGestureKnob + event.mouse.y - _press.y, 0, MAX(1, travel));
						_consoleScrollPreview = MIN<int>(65535, int(uint64(pixel) * 65536 / MAX(1, travel)));
					} else {
						const int64 value = _consoleGesturePot + int64(event.mouse.y - _press.y) * 65535 / MAX(1, travel);
						_consoleScrollPreview = int(CLIP<int64>(value, 0, 65535));
					}
				} else {
					const int range = limits.bottom - limits.top;
					const Common::Rect track = verticalScrollTrack(_gestureWindow);
					const int knob = verticalScrollKnob(_gestureWindow).height();
					const int travel = track.height() - knob - (_gestureWindow < kCommandsWindow ? 2 : 0);
					const int64 value = _gestureScroll.y + int64(event.mouse.y - _press.y) * range / MAX<int>(1, travel);
					_inventoryScrollPreview.y = static_cast<int16>(CLIP<int64>(value, limits.top, limits.bottom));
				}
			} else {
				const int travel = horizontalScrollTrack(_gestureWindow).width() - 4 - horizontalScrollKnob(_gestureWindow).width();
				const int64 value = _gestureScroll.x + int64(event.mouse.x - _press.x) * (limits.right - limits.left) / MAX<int>(1, travel);
				_inventoryScrollPreview.x = static_cast<int16>(CLIP<int64>(value, limits.left, limits.right));
			}
		}
		_last = event.mouse;
		return true;
	}
	if (event.type == Common::EVENT_LBUTTONUP && _pointerDown) {
		_pointerDown = false;
		const WindowReference reference = at(event.mouse);
		if ((_gesture == 1 || _gesture == 2) && _moved) {
			window(_gestureWindow).bounds = _gestureBounds;
			if (_gesture == 2 && _gestureWindow == kOutConsoleWindow && usesSynchronousConsoleWriter()) {
				const uint16 columns = MAX(1, (content(kOutConsoleWindow).width() - 16) / 8);
				if (_legacyConsolePage->resize(columns, uint16(consoleRows()), _consolePot))
					syncLegacyConsolePage();
			} else if (_gesture == 2) {
				clampScroll(_gestureWindow);
			}
		} else if (_gesture == 5 && _gestureWindow == kOutConsoleWindow) {
			if (_consoleScrollPreview != _consolePot) {
				_consoleThumbPositioned = _engine->isDejaVu();
				scrollConsoleToPot(uint16(_consoleScrollPreview));
			}
		} else if (_gestureWindow < kCommandsWindow && (_gesture == 5 || _gesture == 6 || _gesture == 8 || _gesture == 9)) {
			window(_gestureWindow).scrollPos = _inventoryScrollPreview;
			clampScroll(_gestureWindow);
		} else if (_gesture == 3) {
			if (reference == _gestureWindow && Common::Rect(window(reference).bounds.left, window(reference).bounds.top, window(reference).bounds.left + 14, window(reference).bounds.top + 10).contains(event.mouse)) {
				_engine->selectControl(kClose);
				_engine->handleObjectSelect(window(reference).objRef, reference, false, false);
				_engine->preparedToRun();
			}
		} else if (!_gesture && _moved && _gestureObject) {
			ObjID target = reference ? window(reference).objRef : 0;
			if (reference >= kCommandsWindow && reference <= kExitsWindow && reference != kMainGameWindow) {
				const ObjID special[] = {0xffff, 0, 0xfffe, 0xfffd, 0xfffc};
				target = special[reference - kCommandsWindow];
			}
			Common::Point travel = event.mouse - _press;
			if (reference != _gestureWindow) {
				travel += objectOrigin(_gestureWindow) - window(_gestureWindow).scrollPos;
				if (reference) {
					travel -= objectOrigin(reference) - window(reference).scrollPos;
				}
			}
			if (_engine->isDejaVu2()) {
				const bool objectWindow = reference == kMainGameWindow || (reference != kNoWindow && reference < kCommandsWindow);
				bool converted = objectWindow;
				if (objectWindow) {
					const Common::Point local = event.mouse - Common::Point(window(reference).bounds.left, window(reference).bounds.top);
					if (local.y < 10) {
						target = 0xfff7;
						converted = false;
					} else if (reference < kCommandsWindow && local.x < 1) {
						target = 0xfffb;
						converted = false;
					}
				} else if (reference == kNoWindow || reference > kExitsWindow) {
					target = 0xfffb;
				}
				// A failed coordinate conversion preserves the preceding command delta.
				if (!converted)
					travel = _engine->getDeltaPoint();
			}
			if (!_engine->isObjSelected(_gestureObject)) {
				_engine->unselectAll();
				_engine->selectObject(_gestureObject);
			}
			_outlineOrigin = event.mouse;
			if ((reference != kNoWindow || _engine->isDejaVu2()) &&
				amigaObjectDragCompleted(_engine->isDejaVu2() || _engine->isShadowgate(), reference != _gestureWindow, event.mouse.x - _press.x, event.mouse.y - _press.y))
				_engine->handleObjectDrop(_gestureObject, travel, target);
		} else if (!_objectCapture && !_gesture && reference == _gestureWindow && reference) {
			if (_engine->needsClickToContinue()) {
				if (_consoleInputSession.mouse(!_engine->isAmigaInputFromMainPort() && reference == kCommandsWindow, true, false) == kAdvanceConsoleInput)
					_engine->selectControl(kClickToContinue);
			} else if (reference == kCommandsWindow) {
				static const ControlAction actions[] = {kExamine, kOpen, kClose, kSpeak, kOperate, kGo, kHit, kConsume};
				for (uint i = 0; i < 8; ++i) {
					if (commandBounds(i).contains(_press) && commandBounds(i).contains(event.mouse)) {
						_engine->selectControl(actions[i]);
						_engine->preparedToRun();
						break;
					}
				}
			}
		}
		if (_objectCapture)
			_engine->finishAmigaObjectPress(_modifiedObjectCapture);
		_objectCapture = false;
		_modifiedObjectCapture = false;
		_gestureWindow = kNoWindow;
		return true;
	}
	if ((event.type == Common::EVENT_WHEELUP || event.type == Common::EVENT_WHEELDOWN) && at(event.mouse) == kOutConsoleWindow) {
		scrollConsoleToRow(event.type == Common::EVENT_WHEELUP ? (_consoleRow > 2 ? _consoleRow - 2 : 0) : _consoleRow + 2);
		return true;
	}
	return false;
}

void AmigaGui::processPendingMenuAction() {
	if (hasPendingCommandCapture() || _engine->isWaitingForSound() || _engine->isCommandInProgress() ||
		isDialogOpen() || _engine->needsClickToContinue() || _engine->isSessionEnding())
		return;
	if (!_pendingMenuSounds.empty()) {
		const int16 cue = _pendingMenuSounds[0];
		_pendingMenuSounds.remove_at(0);
		_engine->enqueueSound(kSoundPlay, cue);
		_engine->playSounds(false);
		return;
	}
	if (_pendingMenuAction < 0)
		return;
	const uint action = _pendingMenuAction;
	_pendingMenuAction = -1;
	menuAction(action);
}

void AmigaGui::finishUnsavedMenuAction(bool proceed) {
	const int action = _unsavedMenuAction;
	_unsavedMenuAction = -1;
	_dialog = 0;
	if (proceed && action >= 0)
		menuAction(uint(action), true);
}

void AmigaGui::menuAction(uint action, bool discardConfirmed) {
	const bool needsConfirmation = action == 1 || (_engine->isDejaVu2() && (action == 2 || action == 5));
	if (!discardConfirmed && needsConfirmation && _engine->hasUnsavedChanges()) {
		_unsavedMenuAction = action;
		_dialog = 7;
		return;
	}
	switch (action) {
	case 0:
		_dialog = 5;
		_prompt = _engine->getAmigaResources().title();
		break;
	case 1:
		_engine->newGame();
		break;
	case 2:
		_engine->scummVMSaveLoadDialog(false);
		break;
	case 3:
	case 4:
		_engine->scummVMSaveLoadDialog(true);
		break;
	case 5:
		_engine->requestQuit();
		break;
	default:
		break;
	}
}

void AmigaGui::picture(const Common::Path &path) {
	Common::File file;
	Image::IFFDecoder decoder;
	if (!file.open(path) || !decoder.loadStream(file))
		return;
	const Graphics::Surface *surface = decoder.getSurface();
	Common::Point origin;
	if (!surface || surface->w <= 0 || surface->h <= 0 || surface->w > 320 || surface->h > 200 ||
		!amigaPictureOrigin(*decoder.getHeader(), origin))
		return;
	const auto &palette = decoder.getPalette();
	const Common::Array<byte> colors = amigaPicturePalette(palette);
	g_system->getPaletteManager()->setPalette(colors.data(), 0, palette.size());
	_screen.clear(0);
	_screen.blitFrom(*surface, origin);
	g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, 320, 200);
	g_system->updateScreen();
	// Keep startup artwork readable and consume launch input before gameplay.
	const uint32 started = g_system->getMillis();
	while (!_engine->shouldQuit() && g_system->getMillis() - started < 4000) {
		Common::Event event;
		while (g_system->getEventManager()->pollEvent(event)) {
			if (event.type == Common::EVENT_QUIT || event.type == Common::EVENT_RETURN_TO_LAUNCHER)
				return;
		}
		g_system->updateScreen();
		g_system->delayMillis(10);
	}
}

void AmigaGui::drawStartup() {
	const auto &resources = _engine->getAmigaResources();
	picture(resources.path(_engine->isDejaVu() ? 9 : 8));
}

void AmigaGui::drawTitle() {
	const auto &resources = _engine->getAmigaResources();
	picture(resources.path(_engine->isDejaVu() ? 8 : 7));
	if (_engine->isDejaVu())
		acceptConsoleContinuation();
	const auto &palette = resources.palette();
	g_system->getPaletteManager()->setPalette(palette.data(), 0, 16);
}

void AmigaGui::updateDiplomaCursor() {
	const uint columns = MAX(1, _diplomaNameBounds.width() / _font->getMaxCharWidth());
	_diplomaCursor = MIN<uint>(_diplomaCursor, _diplomaName.size());
	if (_diplomaName.size() < columns)
		_diplomaFirstChar = 0;
	else if (_diplomaCursor < _diplomaFirstChar)
		_diplomaFirstChar = _diplomaCursor;
	else if (_diplomaCursor >= _diplomaFirstChar + columns)
		_diplomaFirstChar = _diplomaCursor - columns + 1;
}

void AmigaGui::drawDiplomaName(Graphics::ManagedSurface &surface, bool editing) {
	const int cellWidth = _font->getMaxCharWidth();
	const int width = _diplomaNameBounds.width() / cellWidth * cellWidth;
	if (!width)
		return;
	Common::String visible = _diplomaName;
	int left = _diplomaNameBounds.left + (width - _font->getStringWidth(visible)) / 2;
	if (editing) {
		if (!_diplomaNameActive && _diplomaName.empty() && !_diplomaClearEmptyName)
			return;
		const int bottom = MIN<int>(_diplomaNameBounds.bottom, _diplomaNameBounds.top + _font->getFontHeight());
		surface.fillRect(Common::Rect(_diplomaNameBounds.left, _diplomaNameBounds.top,
									  _diplomaNameBounds.left + width, bottom),
						 0);
		visible = _diplomaName.substr(_diplomaFirstChar, width / cellWidth);
		left = _diplomaNameBounds.left;
		if (_diplomaName.size() < uint(width / cellWidth))
			left += (width / cellWidth - visible.size()) / 2 * cellWidth;
	}
	const int limit = editing ? _diplomaNameBounds.left + width : surface.w;
	left = MAX(0, left);
	_font->drawString(&surface, visible, left, _diplomaNameBounds.top, MAX(0, limit - left), editing ? 1 : _diplomaInk);
	if (editing && _diplomaNameActive) {
		const int cursorLeft = left + (_diplomaCursor - _diplomaFirstChar) * cellWidth;
		const int cursorRight = MIN(cursorLeft + cellWidth, limit);
		const int bottom = MIN<int>(_diplomaNameBounds.bottom, _diplomaNameBounds.top + _font->getFontHeight());
		const byte mask = _diplomaPalette.size() / 3 - 1;
		for (int y = _diplomaNameBounds.top; y < bottom; ++y) {
			for (int x = cursorLeft; x < cursorRight; ++x)
				*static_cast<byte *>(surface.getBasePtr(x, y)) ^= mask;
		}
	}
}

void AmigaGui::handleDiplomaEvent(const Common::Event &event) {
	if (event.type == Common::EVENT_KEYDOWN && _diplomaNameActive) {
		const bool shift = event.kbd.flags & Common::KBD_SHIFT;
		switch (event.kbd.keycode) {
		case Common::KEYCODE_LEFT:
			if (shift)
				_diplomaCursor = 0;
			else if (_diplomaCursor)
				--_diplomaCursor;
			break;
		case Common::KEYCODE_RIGHT:
			_diplomaCursor = shift ? _diplomaName.size() : MIN<uint>(_diplomaCursor + 1, _diplomaName.size());
			break;
		case Common::KEYCODE_HOME:
			_diplomaCursor = 0;
			break;
		case Common::KEYCODE_END:
			_diplomaCursor = _diplomaName.size();
			break;
		case Common::KEYCODE_BACKSPACE:
			if (shift) {
				_diplomaName = _diplomaName.substr(_diplomaCursor);
				_diplomaCursor = 0;
			} else if (_diplomaCursor) {
				_diplomaName.deleteChar(--_diplomaCursor);
			}
			break;
		case Common::KEYCODE_DELETE:
			if (shift)
				_diplomaName = _diplomaName.substr(0, _diplomaCursor);
			else if (_diplomaCursor < _diplomaName.size())
				_diplomaName.deleteChar(_diplomaCursor);
			break;
		case Common::KEYCODE_RETURN:
		case Common::KEYCODE_KP_ENTER:
			_diplomaNameActive = false;
			printDiploma();
			break;
		default:
			if (event.kbd.ascii >= 32 && event.kbd.ascii < 127 && _diplomaName.size() + 1 < _diplomaMaxChars)
				_diplomaName.insertChar(char(event.kbd.ascii), _diplomaCursor++);
			break;
		}
		updateDiplomaCursor();
		markRedraw();
	} else if (event.type == Common::EVENT_LBUTTONUP) {
		if (_diplomaNameBounds.contains(event.mouse)) {
			_diplomaNameActive = true;
			const int cellWidth = _font->getMaxCharWidth();
			const int width = _diplomaNameBounds.width() / cellWidth * cellWidth;
			int left = _diplomaNameBounds.left;
			if (_diplomaName.size() < uint(width / cellWidth))
				left += (width / cellWidth - _diplomaName.size()) / 2 * cellWidth;
			_diplomaCursor = MIN<uint>(_diplomaName.size(), _diplomaFirstChar + MAX(0, event.mouse.x - left + cellWidth / 2) / cellWidth);
			updateDiplomaCursor();
		} else {
			_diplomaNameActive = false;
			if (Common::Rect(96, 186, 152, 199).contains(event.mouse))
				printDiploma();
			else if (Common::Rect(168, 186, 224, 199).contains(event.mouse))
				_engine->requestQuit();
		}
		markRedraw();
	}
}

bool AmigaGui::loadDiploma() {
	Common::File file;
	Image::IFFDecoder decoder;
	if (!file.open(_engine->getDiplomaFileName()) || !decoder.loadStream(file))
		return false;
	const Graphics::Surface *image = decoder.getSurface();
	if (!image || image->w <= 0 || image->h <= 0 || image->w > 320 || image->h > 200 || image->format.bytesPerPixel != 1)
		return false;
	Common::Point origin;
	if (!amigaPictureOrigin(*decoder.getHeader(), origin))
		return false;
	const auto &palette = decoder.getPalette();
	if (palette.size() < 2 || palette.size() > 256 || (palette.size() & (palette.size() - 1)))
		return false;
	_diploma.create(320, 200, Graphics::PixelFormat::createFormatCLUT8());
	_diploma.clear(0);
	_diploma.blitFrom(*image, origin);
	_diplomaPalette = amigaPicturePalette(palette);
	// Intuition reserves the final pens for the string gadget complement.
	for (uint component = 0; component < 3; ++component) {
		_diplomaPalette[(palette.size() - 2) * 3 + component] = 0xdd;
		_diplomaPalette[(palette.size() - 1) * 3 + component] = 0xee;
	}
	g_system->getPaletteManager()->setPalette(_diplomaPalette.data(), 0, palette.size());
	uint darkest = 766;
	for (uint i = 0; i < palette.size(); ++i) {
		const uint light = _diplomaPalette[i * 3] + _diplomaPalette[i * 3 + 1] + _diplomaPalette[i * 3 + 2];
		if (light < darkest) {
			darkest = light;
			_diplomaInk = i;
		}
	}
	_diplomaName.clear();
	_diplomaCursor = _diplomaFirstChar = 0;
	_diplomaMaxChars = 34;
	_diplomaNameActive = true;
	_diplomaClearEmptyName = false;
	_diplomaNameBounds = Common::Rect(80, 113, 240, 121);
	Common::File layout;
	if (layout.open("diploma-layout") && (layout.size() == 8 || layout.size() == 12)) {
		const int left = layout.readUint16BE(), top = layout.readUint16BE();
		const int right = layout.readUint16BE(), bottom = layout.readUint16BE();
		if (left < right && top < bottom && right <= 320 && bottom <= 200)
			_diplomaNameBounds = Common::Rect(left, top, right, bottom);
		if (layout.size() == 12) {
			const uint maxChars = layout.readUint16BE();
			const uint flags = layout.readUint16BE();
			// The empty field can be drawn before its caret is activated.
			if (maxChars >= 1 && maxChars <= 256 && !(flags & ~3U)) {
				_diplomaMaxChars = maxChars;
				_diplomaNameActive = flags & 1;
				_diplomaClearEmptyName = flags & 2;
			}
		}
	}
	cancelInteraction();
	_showDiploma = true;
	return true;
}
void AmigaGui::printDiploma() {
	Graphics::ManagedSurface image;
	image.copyFrom(_diploma);
	drawDiplomaName(image, false);
	Common::MemoryWriteStreamDynamic pdf(DisposeAfterUse::YES);
	if (!writeCertificatePDF(pdf, image, 0, 1, _diplomaPalette.data(), _diplomaPalette.size() / 3)) {
		GUI::MessageDialog dialog(_("The certificate image could not be exported."));
		dialog.runModal();
		return;
	}
	Common::SaveFileManager *manager = g_system->getSavefileManager();
	Common::String filename;
	for (uint index = 0; index < 100000; ++index) {
		const Common::String candidate = Common::String::format("%s-certificate-%05u.pdf", ConfMan.getActiveDomainName().c_str(), index);
		if (!manager->exists(candidate)) {
			filename = candidate;
			break;
		}
	}
	Common::ScopedPtr<Common::OutSaveFile> output(filename.empty() ? nullptr : manager->openForSaving(filename, false));
	bool saved = false;
	if (output) {
		output->write(pdf.getData(), pdf.size());
		output->finalize();
		saved = !output->err();
	}
	output.reset();
	GUI::MessageDialog dialog(saved ? Common::U32String::format(_("Certificate saved as %s in the save folder."), filename.c_str()) : _("Could not save the certificate PDF. Check that the save folder is writable."));
	dialog.runModal();
	markRedraw();
}

void AmigaGui::initializeSelfScroll(Common::Point position) {
	_initialSelfScroll = position - Common::Point(2, 10);
}

void AmigaGui::reloadInternals() {
	_clickHistory.reset();
	_doubleClick = false;
	markRedraw();
}
void AmigaGui::markRedraw() { _dirty = true; }
void AmigaGui::clearControls() {
	_scriptControlSet = false;
	markRedraw();
}
void AmigaGui::setScriptControl(uint16 control) {
	_scriptControl = control;
	_scriptControlSet = true;
	markRedraw();
}
void AmigaGui::clearExits() {
	_exitMarkers.clear();
	if (!_exitRaster.w)
		_exitRaster.create(320, 200, Graphics::PixelFormat::createFormatCLUT8());
	_exitRaster.clear(255);
	unselectExits();
}
void AmigaGui::unselectExits() {
	_selectedExit = 0;
	markRedraw();
}
void AmigaGui::paintExitMarker(ObjID object, Common::Point point) {
	if (!_exitRaster.w) {
		_exitRaster.create(320, 200, Graphics::PixelFormat::createFormatCLUT8());
		_exitRaster.clear(255);
	}
	const Common::Rect button(point.x, point.y, point.x + kExitMarkerSize, point.y + kExitMarkerSize);
	const bool selected = !_engine->isDejaVu2() && object == _selectedExit;
	_exitRaster.fillRect(button, selected ? 2 : 0);
	_exitRaster.frameRect(button, selected ? 3 : 1);
}
void AmigaGui::updateExitMarker(ObjID object) {
	if (!_engine->isObjExit(object) || _engine->isHiddenExit(object) || _engine->getParent(object) != _engine->getParent(1))
		return;
	const Common::Point point = _engine->getObjExitPosition(object);
	bool found = false;
	for (const auto &marker : _exitMarkers)
		found |= marker.object == object;
	if (!found) {
		ExitMarker marker = {object, point};
		_exitMarkers.insert_at(0, marker);
	}
	paintExitMarker(object, point);
}
ObjID AmigaGui::pickExit(Common::Point point) const {
	const int hitOffset = _engine->isDejaVu2() ? -1 : 0;
	for (const auto &marker : _exitMarkers) {
		if (Common::Rect(marker.point.x + hitOffset, marker.point.y, marker.point.x + hitOffset + kExitMarkerSize, marker.point.y + kExitMarkerSize).contains(point))
			return marker.object;
	}
	return 0;
}

void AmigaGui::resizeExits() {
	WindowData &data = window(kExitsWindow);
	int width = _exitBaseline.width(), height = _exitBaseline.height();
	for (const auto &marker : _exitMarkers) {
		width = MAX<int>(width, marker.point.x + 4 + kExitMarkerSize + 2);
		height = MAX<int>(height, marker.point.y + 10 + kExitMarkerSize + 2);
	}
	data.bounds.right = MIN<int>(320, data.bounds.left + width);
	data.bounds.bottom = MIN<int>(200, data.bounds.top + height);
	markRedraw();
}
void AmigaGui::rebuildExits() {
	const ObjID selected = _selectedExit;
	clearExits();
	_selectedExit = selected;
	for (ObjID object = 1; object < _engine->getGlobalSettings()._numObjects; ++object)
		updateExitMarker(object);
	resizeExits();
}
void AmigaGui::beginForcedMainUpdate() {
	const Common::Rect bounds = content(kMainGameWindow);
	_forcedMainImage.create(bounds.width(), bounds.height(), Graphics::PixelFormat::createFormatCLUT8());
	_forcedMainImage.blitFrom(_screen, bounds, Common::Point());
	_suppressMainCopy = true;
}

void AmigaGui::finishForcedMainUpdate() {
	if (_sceneRasters.contains(kMainGameWindow)) {
		Graphics::ManagedSurface &source = _sceneRasters[kMainGameWindow]->image;
		AmigaTransitionOrder order;
		Common::Point point;
		// Nominal cadence for the supported Amiga presentation profile.
		const uint32 duration = 1500;
		const uint32 pixelCount = 15999;
		const uint32 start = g_system->getMillis();
		uint32 copied = 0;
		while (copied < pixelCount && !_engine->shouldQuit()) {
			const uint32 elapsed = MIN<uint32>(g_system->getMillis() - start, duration);
			const uint32 target = uint32(uint64(elapsed) * pixelCount / duration);
			const uint32 previous = copied;
			while (copied < target && order.next(point)) {
				if (point.x < source.w && point.y < source.h && point.x < _forcedMainImage.w && point.y < _forcedMainImage.h)
					_forcedMainImage.setPixel(point.x, point.y, source.getPixel(point.x, point.y));
				++copied;
			}
			// Draw through the retained destination while the complete source
			// remains suppressed. Slow hosts catch up without changing order.
			if (copied != previous)
				_engine->presentScreen();
			if (elapsed < duration)
				g_system->delayMillis(MIN<uint32>(duration - elapsed, 16));
		}
		// The native copy omits the origin. Retain it in the backing raster
		// until a subsequent ordinary repaint damages that pixel.
		source.copyFrom(_forcedMainImage);
	}
	_suppressMainCopy = false;
}

void AmigaGui::finishObjectUpdates() {
	if (_mainSceneDirtyAtDrain) {
		_mainSceneDirtyAtDrain = false;
		updateWindow(kMainGameWindow, true);
	}
	if (_exitRebuildAtDrain) {
		_exitRebuildAtDrain = false;
		rebuildExits();
	}
}
void AmigaGui::updateExit(ObjID object) {
	if (_engine->isDejaVu2() || _engine->isShadowgate())
		rebuildExits();
	else {
		updateExitMarker(object);
		resizeExits();
	}
}
void AmigaGui::highlightExitButton(ObjID object) {
	_selectedExit = _engine->isObjSelected(object) ? object : 0;
	rebuildExits();
}
void AmigaGui::resetExitBackgroundPattern() { markRedraw(); }
void AmigaGui::setWaitCursor(bool wait) {
	const AmigaPointer &pointer = _pointers[wait ? 1 : 0];
	if (pointer.pixels.empty())
		return;
	CursorMan.replaceCursorPalette(pointer.palette.data(), 0, 4);
	CursorMan.disableCursorPalette(false);
	CursorMan.replaceCursor(pointer.pixels.data(), pointer.width, pointer.height, pointer.hotspotX, pointer.hotspotY, 0);
	_cursorBusy = wait;
	_cursorInstalled = true;
}
void AmigaGui::animateObject(ObjID object) {
	AmigaOutlineBounds target = {};
	bool found = false;
	for (const WindowData &data : _windows) {
		if (!data.visible)
			continue;
		for (const auto &child : data.children) {
			if (child.obj != object)
				continue;
			const AmigaObjectBounds bounds = getObjectBounds(object);
			const Common::Point inset = objectOrigin(data.refcon) - Common::Point(data.bounds.left, data.bounds.top);
			const Common::Point nativeScroll(amigaSignedWord(uint16(uint16(data.scrollPos.x) - uint16(inset.x))),
											 amigaSignedWord(uint16(uint16(data.scrollPos.y) - uint16(inset.y))));
			target = {int32(amigaSignedWord(uint16(uint16(bounds.left) - uint16(nativeScroll.x)))) + data.bounds.left,
					  int32(amigaSignedWord(uint16(uint16(bounds.top) - uint16(nativeScroll.y)))) + data.bounds.top,
					  int32(amigaSignedWord(uint16(uint16(bounds.right) - uint16(nativeScroll.x)))) + data.bounds.left,
					  int32(amigaSignedWord(uint16(uint16(bounds.bottom) - uint16(nativeScroll.y)))) + data.bounds.top};
			found = true;
			break;
		}
		if (found)
			break;
	}
	if (!found)
		return;
	draw();
	Graphics::ManagedSurface background;
	background.copyFrom(_screen);
	// Calibrated nominal NTSC cadence; rendering work consumes the same budget.
	const uint32 durationMicros = _engine->isDejaVu2() ? 188331 : 183418;
	const uint32 started = g_system->getMillis();
	for (uint step = 0; step < 68 && !_engine->shouldQuit(); ++step) {
		for (uint phase = 0; phase < 2; ++phase) {
			if ((!phase && step >= 63) || (phase && step <= 4))
				continue;
			const AmigaOutlineBounds rect = amigaOutlineFrame(_outlineOrigin, target, phase ? step - 5 : step);
			// Connected complement lines omit shared starting vertices. The
			// closing line revisits the first vertex; collapsed edges still
			// participate in the same sequence.
			auto line = [this](int x1, int y1, int x2, int y2, bool skipStart) {
				if (y1 == y2) {
					if (y1 < 0 || y1 >= 200)
						return;
					for (int x = MAX(0, MIN(x1, x2)); x <= MIN(319, MAX(x1, x2)); ++x) {
						if (!skipStart || x != x1)
							*static_cast<byte *>(_screen.getBasePtr(x, y1)) ^= 15;
					}
				} else {
					if (x1 < 0 || x1 >= 320)
						return;
					for (int y = MAX(0, MIN(y1, y2)); y <= MIN(199, MAX(y1, y2)); ++y) {
						if (!skipStart || y != y1)
							*static_cast<byte *>(_screen.getBasePtr(x1, y)) ^= 15;
					}
				}
			};
			line(rect.left, rect.top, rect.right, rect.top, false);
			line(rect.right, rect.top, rect.right, rect.bottom, true);
			line(rect.right, rect.bottom, rect.left, rect.bottom, true);
			line(rect.left, rect.bottom, rect.left, rect.top, true);
		}
		g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, 320, 200);
		g_system->updateScreen();
		observePresentedScene(g_system->getMillis());
		const uint32 deadline = (durationMicros * (step + 1) + 67999) / 68000;
		const uint32 elapsed = g_system->getMillis() - started;
		if (elapsed < deadline)
			g_system->delayMillis(deadline - elapsed);
	}
	_screen.copyFrom(background);
	g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, 320, 200);
	g_system->updateScreen();
	observePresentedScene(g_system->getMillis());
}
void AmigaGui::observePresentedScene(uint32 millis) {
	if (!CETestCLI::active())
		return;
	++_scenePresentationSequence;
	const Common::Rect bounds = content(kMainGameWindow);
	uint32 hash = 2166136261U;
	for (int y = bounds.top; y < bounds.bottom; ++y) {
		for (int x = bounds.left; x < bounds.right; ++x)
			hash = (hash ^ *static_cast<const byte *>(_screen.getBasePtr(x, y))) * 16777619U;
	}
	byte palette[48];
	g_system->getPaletteManager()->grabPalette(palette, 0, 16);
	uint32 paletteHash = 2166136261U;
	for (uint i = 0; i < sizeof(palette); ++i)
		paletteHash = (paletteHash ^ palette[i]) * 16777619U;
	if (!_sceneFrames.empty() && _sceneFrames.back().hash == hash && _sceneFrames.back().paletteHash == paletteHash) {
		SceneFrame &frame = _sceneFrames.back();
		frame.lastMillis = millis;
		if (frame.presentations != 0xffffffffU)
			++frame.presentations;
	} else {
		if (_sceneFrames.size() == 128)
			_sceneFrames.remove_at(0);
		_sceneFrames.push_back({hash, paletteHash, millis, millis, 1});
	}
}
Common::JSONValue *AmigaGui::sceneFrameState() const {
	Common::JSONObject result;
	result["presentation_sequence"] = new Common::JSONValue((long long)_scenePresentationSequence);
	Common::JSONArray frames;
	for (const SceneFrame &frame : _sceneFrames) {
		Common::JSONObject entry;
		entry["hash"] = new Common::JSONValue(Common::String::format("%08x", frame.hash));
		entry["palette_hash"] = new Common::JSONValue(Common::String::format("%08x", frame.paletteHash));
		entry["first_millis"] = new Common::JSONValue((long long)frame.firstMillis);
		entry["last_millis"] = new Common::JSONValue((long long)frame.lastMillis);
		entry["presentations"] = new Common::JSONValue((long long)frame.presentations);
		frames.push_back(new Common::JSONValue(entry));
	}
	result["ok"] = new Common::JSONValue(true);
	result["frames"] = new Common::JSONValue(frames);
	return new Common::JSONValue(result);
}

bool AmigaGui::lastPresentedScene(uint32 &hash, uint32 &paletteHash, uint32 &sequence) const {
	if (_sceneFrames.empty())
		return false;
	hash = _sceneFrames.back().hash;
	paletteHash = _sceneFrames.back().paletteHash;
	sequence = _scenePresentationSequence;
	return true;
}
bool AmigaGui::hasPendingInteraction() const { return _pointerDown || _menuOpen || _pendingMenuAction >= 0 || !_pendingMenuSounds.empty(); }
void AmigaGui::cancelInteraction() {
	_pointerDown = false;
	_objectCapture = false;
	_modifiedObjectCapture = false;
	_modifiedRectangleCapture = false;
	_gestureWindow = kNoWindow;
}
bool AmigaGui::isDialogOpen() { return _dialog != 0 || _showDiploma; }
Common::Rect AmigaGui::restartButtonBounds(uint index) const {
	if (_dialog == 7)
		return index ? Common::Rect(156, 22, 218, 38) : Common::Rect(17, 22, 103, 38);
	if (_dialog == 4)
		return index ? Common::Rect(172, 22, 218, 38) : Common::Rect(17, 22, 71, 38);
	return index ? Common::Rect(92, 22, 218, 38) : Common::Rect(17, 22, 94, 38);
}
Common::String AmigaGui::restartButtonLabel(uint index) const {
	if (_dialog == 7)
		return index ? "OOPS" : "So What";
	if (_dialog == 4)
		return index ? "No" : "Yes";
	return index ? "Use Saved Game" : "New Game";
}
void AmigaGui::getTextFromUser(Common::String &title) { showPrebuiltDialog(kSpeakDialog, title); }
void AmigaGui::showPrebuiltDialog(PrebuiltDialogs type, const Common::String &title) {
	_dialog = uint(type) + 1;
	_prompt = title.empty() ? (type == kLoseGameDialog ? "Game over" : "Congratulations") : Common::U32String(Common::String(title.c_str()), Common::kUtf8).encode(Common::kLatin1);
	_input.clear();
	_inputCursor = 0;
	_inputActive = type == kSpeakDialog && !_engine->getAmigaResources().windows().empty();
}

WindowReference AmigaGui::createInventoryWindow(ObjID object) {
	for (const auto &data : _windows) {
		if (data.refcon < kCommandsWindow && data.objRef == object)
			return data.refcon;
	}
	WindowReference reference = kInventoryStart;
	while (reference < kCommandsWindow) {
		bool found = false;
		for (const auto &data : _windows)
			found |= data.refcon == reference;
		if (!found)
			break;
		reference = WindowReference(uint(reference) + 1);
	}
	if (reference >= kCommandsWindow)
		return kNoWindow;
	WindowData data = {};
	data.refcon = reference;
	data.objRef = object;
	const auto &layout = _engine->getAmigaResources().windows();
	data.bounds = layout.empty() ? Common::Rect(176, 43, 264, 133) : layout[5];
	uint inventoryCount = 0;
	for (const auto &existing : _windows)
		inventoryCount += existing.refcon < kCommandsWindow;
	const int cascade = inventoryCount % 6;
	data.bounds.translate(MIN<int>(cascade * 4, 320 - data.bounds.right), MIN<int>(cascade * 10, 200 - data.bounds.bottom));
	data.hasCloseBox = true;
	data.visible = true;
	_windows.push_back(data);
	_stack.push_back(reference);
	return reference;
}

void AmigaGui::bringToFront(WindowReference reference) {
	if (!_stack.empty() && _stack.back() == reference && _active == reference) {
		_consoleInputSession.focusPrompt(reference == kCommandsWindow);
		return;
	}
	for (uint i = 0; i < _stack.size(); ++i) {
		if (_stack[i] == reference) {
			_stack.remove_at(i);
			_stack.push_back(reference);
			_active = reference;
			_consoleInputSession.focusPrompt(reference == kCommandsWindow);
			if (_engine->isShadowgate() && reference < kCommandsWindow) {
				refreshObjectBounds(reference);
				invalidateScene(reference);
			}
			return;
		}
	}
}

void AmigaGui::setWindowTitle(WindowReference reference, const Common::String &title) {
	window(reference).title = Common::U32String(Common::String(title.c_str()), Common::kUtf8).encode(Common::kLatin1);
}
void AmigaGui::updateWindow(WindowReference reference, bool visible) {
	if (reference == kMainGameWindow)
		_mainSceneDirtyAtDrain = false;
	if (reference == kMainGameWindow && _mainPicturePresented && _engine->isCommandInProgress() && _engine->getExecutingControl() != kStartOrResume)
		_mainPictureOriginClear = false;
	if (reference == kSelfWindow && (_engine->isDejaVu2() || _engine->isShadowgate()))
		_selfNeedsPaint = true;
	if (reference != kNoWindow) {
		window(reference).visible = reference >= kCommandsWindow || visible;
		refreshObjectBounds(reference);
		invalidateScene(reference);
	}
}
void AmigaGui::updateWindowInfo(WindowReference reference, ObjID object, const Common::Array<ObjID> &children) {
	WindowData &data = window(reference);
	if (reference == kMainGameWindow && data.objRef != object) {
		_mainPictureOriginClear = _engine->isDejaVu2();
		_mainPicturePresented = false;
	}
	if (reference == kMainGameWindow && data.objRef && data.objRef != object)
		data.scrollPos = Common::Point();
	data.objRef = object;
	for (const auto &child : data.children)
		_objectBounds.erase(child.obj);
	data.children.clear();
	for (ObjID child : children) {
		if (child != 1)
			data.children.push_back(DrawableObject(child, 0));
	}
	data.visible = true;
	for (const auto &child : data.children)
		cacheObjectBounds(reference, child.obj, true);
	invalidateScene(reference);
}

void AmigaGui::initializeInventoryScroll(WindowReference reference) {
	WindowData &data = window(reference);
	data.scrollPos = Common::Point();
	const int padding = _engine->getAmigaResources().windows().empty() ? 4 : 0;
	bool first = true;
	for (const auto &child : data.children) {
		if (child.obj == 1 || !_engine->isObjVisible(child.obj))
			continue;
		const Common::Point p = _engine->getObjPosition(child.obj);
		if (first || p.x - padding < data.scrollPos.x)
			data.scrollPos.x = p.x - padding;
		if (first || p.y - padding < data.scrollPos.y)
			data.scrollPos.y = p.y - padding;
		first = false;
	}
	refreshObjectBounds(reference);
	invalidateScene(reference);
}

void AmigaGui::transferWindowInfo(WindowReference reference, ObjID object, const Common::Array<ObjID> &children) {
	WindowData &data = window(reference);
	for (const auto &child : data.children)
		_objectBounds.erase(child.obj);
	data.children.clear();
	data.objRef = object;
	// Retargeting attaches empty child rectangles without repainting the
	// retained window or resetting its scroll/title. A later painter measures.
	for (ObjID child : children) {
		if (child == 1)
			continue;
		data.children.push_back(DrawableObject(child, 0));
		_objectBounds[child] = {{0, 0, 0, 0}, Common::Point(), Common::Point(), false, object, reference, true};
	}
}

void AmigaGui::addChild(WindowReference reference, ObjID child) {
	if (reference == kMainGameWindow && (_engine->isDejaVu() || _engine->isUninvited()))
		_mainSceneDirtyAtDrain = true;
	for (const auto &item : window(reference).children) {
		if (item.obj == child)
			return;
	}
	if (reference == kSelfWindow && child == 1 && (_engine->isDejaVu2() || _engine->isShadowgate()))
		window(reference).scrollPos = _initialSelfScroll;
	auto &children = window(reference).children;
	uint index = 0;
	while (index < children.size() && children[index].obj < child)
		++index;
	children.insert_at(index, DrawableObject(child, 0));
	cacheObjectBounds(reference, child, true);
	if (reference == kMainGameWindow)
		_mainSceneDirtyAtDrain = true;
	else
		damageObject(reference, child, true);
	if (!_engine->isDejaVu()) {
		updateExitMarker(child);
		resizeExits();
	}
	if (_engine->isDejaVu2() && reference == kMainGameWindow)
		_exitRebuildAtDrain = true;
}
void AmigaGui::removeChild(WindowReference reference, ObjID child) {
	if (reference == kMainGameWindow && (_engine->isDejaVu() || _engine->isUninvited()))
		_mainSceneDirtyAtDrain = true;
	auto &children = window(reference).children;
	for (uint i = 0; i < children.size(); ++i) {
		if (children[i].obj == child) {
			children.remove_at(i);
			if (reference == kMainGameWindow)
				_mainSceneDirtyAtDrain = true;
			else
				damageObject(reference, child, false);
			_objectBounds.erase(child);
			if (_engine->isShadowgate())
				rebuildExits();
			if (_engine->isDejaVu2() && reference == kMainGameWindow)
				_exitRebuildAtDrain = true;
			return;
		}
	}
}
WindowReference AmigaGui::getObjWindow(ObjID object) {
	if (object >= 0xfffc && object <= 0xffff) {
		const WindowReference refs[] = {kExitsWindow, kSelfWindow, kOutConsoleWindow, kCommandsWindow};
		return refs[object - 0xfffc];
	}
	for (const auto &data : _windows) {
		if (data.visible && data.objRef == object && (data.refcon == kMainGameWindow || data.refcon < kCommandsWindow))
			return data.refcon;
	}
	return kNoWindow;
}
bool AmigaGui::getCachedObjectBounds(ObjID object, AmigaObjectBounds &bounds) {
	if (!_objectBounds.contains(object))
		return false;
	const CachedObjectBounds &cached = _objectBounds[object];
	if (cached.parent != _engine->getParent(object) || !window(cached.window).visible)
		return false;
	bounds = cached.bounds;
	return true;
}

AmigaObjectBounds AmigaGui::getObjectBounds(ObjID object) {
	AmigaObjectBounds bounds;
	if (getCachedObjectBounds(object, bounds))
		return bounds;
	Common::Point position = _engine->getObjPosition(object);
	const Common::Point size = getObjMeasures(object);
	const WindowData &mainWindow = window(kMainGameWindow);
	if ((_engine->isDejaVu2() || _engine->isShadowgate()) && !position.x && mainWindow.objRef && _engine->getParent(object) == mainWindow.objRef) {
		const Common::Point origin = objectOrigin(kMainGameWindow);
		position.x = 2 + mainWindow.scrollPos.x - (origin.x - mainWindow.bounds.left);
	}
	bounds = {position.x, position.y,
			  amigaSignedWord(uint16(uint16(position.x) + uint16(size.x))),
			  amigaSignedWord(uint16(uint16(position.y) + uint16(size.y)))};
	return bounds;
}

void AmigaGui::cacheObjectBounds(WindowReference reference, ObjID object, bool inserted) {
	if (object == 1)
		return;
	const WindowData &data = window(reference);
	if (!data.visible && !inserted)
		return;
	const bool existing = _objectBounds.contains(object) && _objectBounds[object].window == reference;
	const Common::Rect inner = content(reference);
	const Common::Point origin = objectOrigin(reference);
	if (!inserted && existing && !_objectBounds[object].pendingMeasurement) {
		const AmigaObjectBounds &old = _objectBounds[object].bounds;
		const int32 left = int32(old.left) - data.scrollPos.x + origin.x;
		const int32 top = int32(old.top) - data.scrollPos.y + origin.y;
		const int32 right = int32(old.right) - data.scrollPos.x + origin.x;
		const int32 bottom = int32(old.bottom) - data.scrollPos.y + origin.y;
		if (right <= inner.left || left >= inner.right || bottom <= inner.top || top >= inner.bottom)
			return;
		if (!_engine->isObjVisible(object)) {
			_objectBounds[object].visible = false;
			return;
		}
	}
	const Common::Point position = _engine->getObjPosition(object);
	const Common::Point size = getObjMeasures(object);
	const bool newLayout = _engine->isDejaVu2() || _engine->isShadowgate();
	const int16 left = newLayout && reference == kMainGameWindow && !position.x ? 2 + data.scrollPos.x - (origin.x - data.bounds.left) : position.x;
	AmigaObjectBounds bounds = {left, position.y,
								amigaSignedWord(uint16(uint16(left) + uint16(size.x))),
								amigaSignedWord(uint16(uint16(position.y) + uint16(size.y)))};
	AmigaObjectBounds expanded = bounds;
	if (newLayout && reference < kCommandsWindow && inserted) {
		expanded.top = amigaSignedWord(uint16(uint16(expanded.top) - 1));
		expanded.bottom = amigaSignedWord(uint16(uint16(expanded.bottom) + 1));
		expanded.right = amigaSignedWord(uint16(uint16(expanded.right) + 1));
	}
	const int32 screenLeft = int32(expanded.left) - data.scrollPos.x + origin.x;
	const int32 screenTop = int32(expanded.top) - data.scrollPos.y + origin.y;
	const int32 screenRight = int32(expanded.right) - data.scrollPos.x + origin.x;
	const int32 screenBottom = int32(expanded.bottom) - data.scrollPos.y + origin.y;
	const bool painted = data.visible && _engine->isObjVisible(object) &&
						 screenRight > inner.left && screenLeft < inner.right && screenBottom > inner.top && screenTop < inner.bottom;
	CachedObjectBounds cached = {painted || !inserted ? bounds : expanded, Common::Point(left, position.y), size,
								 _engine->isObjVisible(object), data.objRef, reference, false};
	_objectBounds[object] = cached;
}

void AmigaGui::refreshObjectBounds(WindowReference reference, const AmigaObjectBounds *damage) {
	for (const auto &child : window(reference).children) {
		if (damage && _objectBounds.contains(child.obj)) {
			const AmigaObjectBounds &bounds = _objectBounds[child.obj].bounds;
			if (MIN(bounds.right, damage->right) <= MAX(bounds.left, damage->left) || MIN(bounds.bottom, damage->bottom) <= MAX(bounds.top, damage->top))
				continue;
		}
		cacheObjectBounds(reference, child.obj, false);
	}
}

Common::Point AmigaGui::objectPaintPosition(WindowReference reference, ObjID object) const {
	if (reference == kSelfWindow && object == 1)
		return _selfObjectPosition;
	if (_objectBounds.contains(object) && _objectBounds[object].window == reference)
		return _objectBounds[object].position;
	return _engine->getObjPosition(object);
}

void AmigaGui::invalidateScene(WindowReference reference) {
	if (reference == kNoWindow || (reference >= kCommandsWindow && reference != kMainGameWindow))
		return;
	if (!_sceneRasters.contains(reference))
		_sceneRasters[reference] = Common::SharedPtr<SceneRaster>(new SceneRaster());
	SceneRaster &scene = *_sceneRasters[reference];
	scene.backgroundDirty = true;
	scene.damage.clear();
	const Common::Rect inner = content(reference);
	scene.damage.push_back(Common::Rect(inner.width(), inner.height()));
}

void AmigaGui::damageObject(WindowReference reference, ObjID object, bool inserted) {
	if (!_objectBounds.contains(object) || reference == kSelfWindow)
		return;
	const CachedObjectBounds original = _objectBounds[object];
	AmigaObjectBounds damage = original.bounds;
	if (inserted) {
		damage.left = original.position.x;
		damage.top = original.position.y;
		damage.right = amigaSignedWord(uint16(uint16(damage.left) + uint16(original.size.x)));
		damage.bottom = amigaSignedWord(uint16(uint16(damage.top) + uint16(original.size.y)));
	}
	if (reference < kCommandsWindow && (_engine->isDejaVu2() || _engine->isShadowgate())) {
		damage.top = amigaSignedWord(uint16(uint16(damage.top) - 1));
		damage.right = amigaSignedWord(uint16(uint16(damage.right) + 1));
		damage.bottom = amigaSignedWord(uint16(uint16(damage.bottom) + 1));
	}
	refreshObjectBounds(reference, &damage);
	const WindowData &data = window(reference);
	const Common::Rect inner = content(reference);
	const Common::Point offset = objectOrigin(reference) - data.scrollPos - Common::Point(inner.left, inner.top);
	const int left = MAX<int>(0, MIN<int>(damage.left, original.position.x) + offset.x);
	const int top = MAX<int>(0, MIN<int>(damage.top, original.position.y) + offset.y);
	const int right = MIN<int>(inner.width(), MAX<int>(damage.right, int(original.position.x) + original.size.x) + offset.x);
	const int bottom = MIN<int>(inner.height(), MAX<int>(damage.bottom, int(original.position.y) + original.size.y) + offset.y);
	if (right <= left || bottom <= top)
		return;
	if (!_sceneRasters.contains(reference))
		_sceneRasters[reference] = Common::SharedPtr<SceneRaster>(new SceneRaster());
	_sceneRasters[reference]->damage.push_back(Common::Rect(left, top, right, bottom));
}

void AmigaGui::refreshObject(ObjID object) {
	if (object == 1) {
		updateWindow(kSelfWindow, true);
		return;
	}
	if (_objectBounds.contains(object))
		damageObject(_objectBounds[object].window, object, false);
}

Common::Point AmigaGui::getObjMeasures(ObjID object) {
	ImageAsset *image = asset(object);
	return image ? image->getBoundsSize(false) : Common::Point();
}
bool AmigaGui::tryCloseWindow(WindowReference reference, bool) {
	if (reference == kSelfWindow)
		return false;
	_sceneRasters.erase(reference);
	for (const auto &data : _windows) {
		if (data.refcon == reference) {
			for (const auto &child : data.children)
				_objectBounds.erase(child.obj);
			break;
		}
	}
	if (reference == kMainGameWindow) {
		window(reference).objRef = 0;
		window(reference).children.clear();
		window(reference).scrollPos = Common::Point();
		return true;
	}
	for (uint i = 0; i < _windows.size(); ++i) {
		if (_windows[i].refcon == reference) {
			if (reference >= kCommandsWindow) {
				_windows[i].visible = false;
			} else {
				if (_active == reference) {
					_active = kMainGameWindow;
					_consoleInputSession.focusPrompt(false);
				}
				_windows.remove_at(i);
				for (uint j = 0; j < _stack.size(); ++j) {
					if (_stack[j] == reference) {
						_stack.remove_at(j);
						break;
					}
				}
			}
			return true;
		}
	}
	return false;
}
void AmigaGui::resetWindows() {
	_suppressMainCopy = false;
	_forcedMainImage.free();
	_objectBounds.clear();
	_sceneRasters.clear();
	_selfRaster.free();
	_selfNeedsPaint = true;
	_exitRebuildAtDrain = false;
	_mainSceneDirtyAtDrain = false;
	clearExits();
	const bool reusedScene = window(kMainGameWindow).objRef != 0;
	cancelInteraction();
	_menuOpen = false;
	_pendingMenuAction = -1;
	_unsavedMenuAction = -1;
	_pendingMenuSounds.clear();
	_menuSoundCounter = AmigaMenuSoundCounter();
	_showDiploma = false;
	_mainInverted = false;
	_selectedExit = 0;
	const auto &palette = _engine->getAmigaResources().palette();
	g_system->getPaletteManager()->setPalette(palette.data(), 0, 16);
	_dialog = 0;
	for (int i = int(_windows.size()) - 1; i >= 0; --i) {
		if (_windows[i].refcon < kCommandsWindow)
			tryCloseWindow(_windows[i].refcon);
		else {
			_windows[i].children.clear();
			_windows[i].objRef = 0;
			_windows[i].visible = true;
		}
	}
	window(kSelfWindow).objRef = 0;
	_selfObjectPosition = _engine->getObjPosition(1);
	window(kSelfWindow).children.push_back(DrawableObject(1, 0));
	if (_engine->isDejaVu2() || _engine->isShadowgate())
		window(kSelfWindow).scrollPos = _initialSelfScroll;
	// A newly opened scene starts one pixel left of the reused viewport.
	window(kMainGameWindow).scrollPos = Common::Point(_engine->getAmigaResources().windows().empty() || reusedScene ? 0 : -1, 0);
}
bool AmigaGui::invertWindowColors(WindowReference reference) {
	if (reference != kMainGameWindow)
		return false;
	_mainInverted = !_mainInverted;
	draw();
	return true;
}

void AmigaGui::displayBeep() {
	if (_displayBeepActive)
		return;
	const auto &palette = _engine->getAmigaResources().palette();
	byte color[3];
	for (uint i = 0; i < 3; ++i)
		color[i] = palette[i] ^ 255;
	g_system->getPaletteManager()->setPalette(color, 0, 1);
	_displayBeepStarted = g_system->getMillis();
	// The visual bell is an asynchronous palette effect, restored on the
	// system tick rather than after the script's duration operand.
	_displayBeepDuration = _displayBeepClock.waitMillis(_displayBeepStarted);
	_displayBeepActive = true;
}

bool AmigaGui::updateDisplayBeep() {
	if (!_displayBeepActive || g_system->getMillis() - _displayBeepStarted < _displayBeepDuration)
		return false;
	const auto &palette = _engine->getAmigaResources().palette();
	g_system->getPaletteManager()->setPalette(palette.data(), 0, 1);
	_displayBeepActive = false;
	return true;
}

void AmigaGui::beginConsoleContinuation() {
	const AmigaConsoleInputPolicy policy = _engine->isDejaVu() ? kLegacyConsoleInput : _engine->isDejaVu2() ? kMainKeyReleaseConsoleInput
																											: kPromptKeyReleaseConsoleInput;
	_consoleInputSession.begin(policy);
}

void AmigaGui::endConsoleContinuation() {
	_consoleInputSession.close();
}

bool AmigaGui::usesSynchronousConsoleWriter() const {
	return _engine->isDejaVu() && _legacyConsolePage.get();
}

bool AmigaGui::isConsoleWriteSuspended() const {
	return usesSynchronousConsoleWriter() && _legacyConsolePage->waiting();
}

void AmigaGui::enableLegacyConsolePage() {
	if (_legacyConsolePage)
		return;
	const uint16 columns = MAX(1, (content(kOutConsoleWindow).width() - 16) / 8);
	_legacyConsolePage.reset(new AmigaLegacyConsolePage(columns, uint16(consoleRows())));
	if (!_console.empty()) {
		AmigaConsoleHistory history;
		Common::String text = _console;
		for (char &value : text) {
			if (value == '\n')
				value = '\r';
		}
		history.appendLegacyFragment(text);
		if (!_legacyConsolePage->restoreHistory(history.bytes(), history.reader(), history.writer(), history.wrapped()))
			_legacyConsolePage->restoreHistory(history.bytes(), history.reader(), history.writer(), history.wrapped(), 0);
	}
}

void AmigaGui::syncLegacyConsolePage(bool updateScrollBar) {
	_lines = _legacyConsolePage->lines();
	_lineStarts.clear();
	uint32 position = 0;
	for (const auto &line : _lines) {
		_lineStarts.push_back(position);
		position += line.size() + 1;
	}
	_consoleHistory = _legacyConsolePage->history();
	_console.clear();
	const uint32 first = _consoleHistory.wrapped() ? _consoleHistory.writer() : 0;
	for (uint32 i = 0; i < _consoleHistory.extent(); ++i) {
		const byte value = _consoleHistory.bytes()[(first + i) % AmigaConsoleHistory::kCapacity];
		if (value)
			_console += value == '\r' ? '\n' : char(value);
	}
	_consoleRow = 0;
	_consoleCharacter = 0xffffffff;
	if (updateScrollBar && !_legacyConsolePage->busy()) {
		const uint32 columns = MAX(1, (content(kOutConsoleWindow).width() - 16) / 8);
		_consoleBody = _consoleHistory.body(columns * consoleRows() / 3);
		_consolePot = 65535;
	}
	markRedraw();
	if (_legacyConsolePage->waiting())
		_engine->clickToContinue(false);
}

bool AmigaGui::usesEncodedConsoleHistory() const {
	return _encodedConsoleEnabled && (_engine->isDejaVu2() || _engine->isShadowgate() || _engine->isUninvited());
}

bool AmigaGui::hasUnreadConsoleOutput() const {
	return usesEncodedConsoleHistory() && _consoleHistory.reader() != _consoleHistory.writer();
}

bool AmigaGui::hasPendingConsoleOutput() const {
	return hasUnreadConsoleOutput() && _consoleHistory.active();
}

void AmigaGui::enableEncodedConsoleHistory() {
	if (_encodedConsoleEnabled)
		return;
	_consoleHistory.clear();
	// Older CE snapshots contain glyph text without output-fragment metadata.
	// Preserve their saved view until new output starts bounded history.
	Common::String text;
	for (char value : _console)
		text += value == '\n' ? '\r' : value;
	_consoleHistory.appendLaterFragment(text);
	_consoleHistory.setReader(_consoleHistory.writer());
	_consoleHistory.finishReading();
	_encodedConsoleEnabled = true;
}

void AmigaGui::renderEncodedConsolePage(bool automatic) {
	if (!hasUnreadConsoleOutput()) {
		_consoleHistory.finishReading();
		return;
	}
	const AmigaConsolePage page = _consoleHistory.readLaterPage(uint16(consoleColumns()), uint16(getConsoleVisibleRows()), !_engine->isUninvited());
	if (_engine->isUninvited()) {
		// Logical page progress does not include device wrapping of long tokens.
		_lines = layoutAmigaConsoleWrites(page, uint16(consoleColumns() + 1), uint16(getConsoleVisibleRows()));
		_lineStarts.clear();
		uint32 position = 0;
		for (const auto &line : _lines) {
			_lineStarts.push_back(position);
			position += line.size() + 1;
		}
	} else {
		_lines.clear();
		_lines.push_back(Common::String());
		_lineStarts.clear();
		_lineStarts.push_back(0);
		uint32 position = 0;
		for (const auto &write : page.writes) {
			for (char value : write) {
				++position;
				if (value == '\n') {
					_lines.push_back(Common::String());
					_lineStarts.push_back(position);
				} else {
					_lines.back() += value;
				}
			}
		}
	}
	_consoleHistory.finishReading();
	_consoleRow = 0;
	_consoleCharacter = 0xffffffff;
	if (automatic) {
		const uint32 cells = consoleScrollPageCharacters();
		_consoleBody = _consoleHistory.automaticBody(cells);
		_consolePot = _consoleHistory.automaticPot(cells);
	}
	markRedraw();
}

void AmigaGui::acceptConsoleContinuation() {
	if (!_engine->isDejaVu())
		return;
	enableLegacyConsolePage();
	_legacyConsolePage->acceptPrompt();
}

void AmigaGui::advanceConsolePage() {
	if (usesSynchronousConsoleWriter()) {
		const bool finishingFragment = _legacyConsolePage->busy();
		_legacyConsolePage->advance();
		syncLegacyConsolePage(finishingFragment);
		return;
	}
	if (usesEncodedConsoleHistory())
		renderEncodedConsolePage(true);
}

void AmigaGui::finishConsoleCommand() {
	if (usesSynchronousConsoleWriter())
		_legacyConsolePage->finishCommand();
}

Common::String AmigaGui::getConsoleText() const { return _console; }
uint32 AmigaGui::getConsoleTextSize() const { return _console.size(); }
uint32 AmigaGui::getConsoleCharacterCount() const { return _console.size(); }
void AmigaGui::setConsoleText(const Common::String &text) {
	endConsoleContinuation();
	_legacyConsolePage.reset();
	_console = text;
	_consoleHistory.clear();
	_encodedConsoleEnabled = text.empty();
	_lines.clear();
	_lines.push_back(Common::String());
	_lineStarts.clear();
	_lineStarts.push_back(0);
	_consoleThumbPositioned = false;
	_consoleCharacter = 0xffffffff;
	_consoleBlockStart = _console.size();
	_consoleBody = 65535;
	_consolePot = _engine->isDejaVu() ? 65535 : 0;
	layoutConsole();
}
uint AmigaGui::appendConsoleText(const Common::U32String &value, bool startBlock) {
	if (_engine->isDejaVu()) {
		enableLegacyConsolePage();
		_legacyConsolePage->append(value.encode(Common::kLatin1));
		syncLegacyConsolePage();
		return 0;
	}
	if (_engine->isDejaVu2() || _engine->isShadowgate() || _engine->isUninvited()) {
		enableEncodedConsoleHistory();
		_consoleHistory.appendLaterFragment(value.encode(Common::kLatin1));
		_console = _consoleHistory.laterText();
		return 0;
	}
	if (startBlock) {
		appendConsoleReturn();
		_consoleBlockStart = _console.size();
	}
	Common::String text = value.encode(Common::kLatin1);
	for (char &character : text) {
		if (character == '\r')
			character = '\n';
	}
	_console += text;
	layoutConsole();
	return 0;
}
bool AmigaGui::appendExplicitConsoleReturn() {
	if (_engine->isDejaVu()) {
		enableLegacyConsolePage();
		_legacyConsolePage->appendReturn();
		syncLegacyConsolePage(false);
		return true;
	}
	if (_engine->isDejaVu2() || _engine->isShadowgate() || _engine->isUninvited()) {
		enableEncodedConsoleHistory();
		_consoleHistory.appendLaterReturn();
		_console = _consoleHistory.laterText();
		return true;
	}
	_console += '\n';
	layoutConsole();
	return true;
}

bool AmigaGui::appendConsoleReturn() {
	if (_console.empty()) {
		_console = "\n";
		layoutConsole();
		return true;
	}
	Common::U32String document(_console, Common::kLatin1);
	if (!MacVenture::appendConsoleReturn(document))
		return false;
	_console = document.encode(Common::kLatin1);
	layoutConsole();
	return true;
}
uint AmigaGui::getConsoleRowAtCharacter(uint32 character) {
	layoutConsole();
	uint row = 0;
	while (row + 1 < _lineStarts.size() && _lineStarts[row + 1] <= character)
		++row;
	return row;
}
uint AmigaGui::getConsoleFirstVisibleRow() { return _consoleRow; }
uint AmigaGui::getConsoleRowCount() {
	layoutConsole();
	return _lines.size();
}
uint AmigaGui::getConsoleVisibleRows() {
	return consoleRows();
}
uint AmigaGui::consoleRows() const {
	return MAX(1, content(kOutConsoleWindow).height() / 8);
}
uint AmigaGui::consoleColumns() const {
	if (usesSynchronousConsoleWriter())
		return MAX(1, (content(kOutConsoleWindow).width() - 16) / 8);
	if (usesEncodedConsoleHistory())
		return MAX(1, (content(kOutConsoleWindow).width() - (_engine->isUninvited() ? 16 : 12)) / 8);
	return MAX(1, (content(kOutConsoleWindow).width() - 12) / MAX(1, _font->getMaxCharWidth()));
}
uint AmigaGui::consoleScrollPageCharacters(bool manual) const {
	if (usesSynchronousConsoleWriter())
		return MAX<uint>(1, consoleColumns() * consoleRows() / 2);
	if (usesEncodedConsoleHistory())
		return MAX<uint>(1, consoleColumns() * consoleRows() / 2);
	const uint maximum = _engine->isDejaVu() && !manual ? 2 : 3;
	const uint columns = consoleColumns();
	return MAX<uint>(1, MIN<uint>(maximum * columns, columns * content(kOutConsoleWindow).height() / 16));
}
void AmigaGui::scrollConsoleToPot(uint16 pot, bool reflow) {
	if (usesSynchronousConsoleWriter()) {
		const uint32 cells = MAX<uint>(1, uint32(MAX(1, (content(kOutConsoleWindow).width() - 16) / 8)) * consoleRows() / 2);
		if (_legacyConsolePage->reflow(cells, pot)) {
			syncLegacyConsolePage(false);
			_consolePot = pot;
		}
		return;
	}
	if (usesEncodedConsoleHistory()) {
		const uint32 cells = consoleScrollPageCharacters();
		_consoleHistory.setReader(_consoleHistory.selectReadIndex(cells, pot));
		renderEncodedConsolePage(false);
		_consolePot = pot;
		_consoleBody = _consoleHistory.body(cells);
		return;
	}
	const AmigaConsoleScrollMode mode = reflow ? kAmigaConsoleReflow : pot < _consolePot ? kAmigaConsoleScrollForward
																						 : kAmigaConsoleScrollBackward;
	const bool legacy = _engine->isDejaVu();
	const uint32 page = consoleScrollPageCharacters(legacy);
	// End-of-track text positioning includes two extra character cells per paragraph.
	const uint32 paragraphBytes = (amigaConsoleScrollLength(_console) - _console.size()) / 3;
	const uint32 padding = (legacy || (!reflow && pot == 65535)) ? paragraphBytes * 2 : 0;
	const uint32 visible = page > padding ? page - padding : 0;
	_consoleCharacter = legacy ? amigaLegacyConsoleScrollCharacter(_console, visible, pot, pot < _consolePot)
							   : amigaConsoleScrollCharacter(_console, visible, pot, mode);
	_consolePot = pot;
	_consoleRow = getConsoleRowAtCharacter(_consoleCharacter);
}
void AmigaGui::updateConsoleScrollBar(uint row) {
	if (usesEncodedConsoleHistory()) {
		const uint32 cells = consoleScrollPageCharacters();
		_consolePot = _consoleHistory.automaticPot(cells);
		_consoleBody = _consoleHistory.automaticBody(cells);
		return;
	}
	const uint first = getConsoleRowAtCharacter(_consoleBlockStart);
	if (row <= first || _lines.size() <= first + getConsoleVisibleRows())
		return;
	const uint32 length = MAX<uint32>(1, amigaConsoleScrollLength(_console, _engine->isDejaVu()));
	const uint32 page = MIN<uint32>(length, consoleScrollPageCharacters());
	_consoleBody = uint16(uint64(page) * 65535 / length);
	// Automatic paging advances in character cells, independently of word wrapping.
	const uint32 pot = uint32(MIN<uint64>(65535, uint64(row) * consoleColumns() * 65535 / length));
	const uint32 maximum = _engine->isDejaVu() ? 65535 : uint32(uint64(length - page) * 65535 / length);
	_consolePot = uint16(MIN(pot, maximum));
}
void AmigaGui::scrollConsoleToRow(uint row) {
	if (usesEncodedConsoleHistory() || usesSynchronousConsoleWriter())
		return;
	_consoleThumbPositioned = false;
	layoutConsole();
	_consoleCharacter = 0xffffffff;
	const uint maximum = _lines.size() > getConsoleVisibleRows() ? _lines.size() - getConsoleVisibleRows() : 0;
	_consoleRow = MIN<uint>(row, maximum);
	_consolePot = maximum ? uint16(uint64(_consoleRow) * 65535 / maximum) : 0;
}
void AmigaGui::scrollConsoleToPage(uint row) {
	if (usesEncodedConsoleHistory() || usesSynchronousConsoleWriter())
		return;
	_consoleThumbPositioned = false;
	layoutConsole();
	_consoleCharacter = 0xffffffff;
	_consoleRow = MIN<uint>(row, _lines.empty() ? 0 : _lines.size() - 1);
	updateConsoleScrollBar(_consoleRow);
}
uint AmigaGui::setConsoleFont(uint16, uint16, uint firstRow) {
	scrollConsoleToRow(firstRow);
	return firstRow;
}

void AmigaGui::captureSaveExtras(SaveExtras &state) {
	state.font = 0;
	state.platform = 1;
	state.fontSize = 8;
	state.consoleScroll = _consoleRow;
	state.amigaConsoleStatePresent = true;
	state.amigaConsoleCharacter = _consoleCharacter;
	state.amigaConsolePot = _consolePot;
	state.amigaConsoleBody = _consoleBody;
	state.amigaConsoleHistoryPresent = usesEncodedConsoleHistory() || usesSynchronousConsoleWriter();
	if (state.amigaConsoleHistoryPresent) {
		state.amigaConsoleHistory = _consoleHistory.bytes();
		state.amigaConsoleReader = _consoleHistory.reader();
		state.amigaConsoleWriter = _consoleHistory.writer();
		state.amigaConsoleWrapped = _consoleHistory.wrapped();
		state.amigaConsoleActive = _consoleHistory.active();
	}
	state.windows.clear();
	for (WindowReference reference : _stack) {
		const auto &data = window(reference);
		SavedWindowState saved;
		saved.reference = reference;
		saved.object = data.objRef;
		saved.bounds = data.bounds;
		saved.scroll = data.scrollPos;
		saved.visible = data.visible;
		state.windows.push_back(saved);
	}
	state.activeReference = _active;
	state.activeObject = window(_active).objRef;
}
void AmigaGui::restoreSaveExtras(const SaveExtras &state) {
	_stack.clear();
	for (const auto &saved : state.windows) {
		const WindowReference reference = saved.reference < kCommandsWindow ? getObjWindow(saved.object) : WindowReference(saved.reference);
		if (reference == kNoWindow)
			continue;
		WindowData &data = window(reference);
		data.bounds = saved.bounds;
		if (reference < kCommandsWindow || reference == kOutConsoleWindow) {
			// Older CE saves can contain windows below the platform's size limits.
			const Common::Point minimum = minimumWindowSize(reference);
			const int width = CLIP<int>(data.bounds.width(), minimum.x, 320);
			const int height = CLIP<int>(data.bounds.height(), minimum.y, 200);
			const int left = CLIP<int>(data.bounds.left, 0, 320 - width);
			const int top = CLIP<int>(data.bounds.top, 0, 200 - height);
			data.bounds = Common::Rect(left, top, left + width, top + height);
		}
		data.scrollPos = saved.scroll;
		// Earlier CE saves used a position-cancelling origin and zero self scroll.
		if (reference == kSelfWindow && (_engine->isDejaVu2() || _engine->isShadowgate()) && saved.scroll == Common::Point())
			data.scrollPos = _initialSelfScroll;
		if (data.bounds != saved.bounds)
			clampScroll(reference);
		data.visible = saved.visible;
		_stack.push_back(data.refcon);
	}
	_active = state.activeReference && state.activeReference < kCommandsWindow ? getObjWindow(state.activeObject) : WindowReference(state.activeReference);
	if (_active == kNoWindow)
		_active = kMainGameWindow;
	const uint16 savedPot = state.amigaConsoleStatePresent ? state.amigaConsolePot : 65535;
	if (state.amigaConsoleHistoryPresent && _engine->isDejaVu()) {
		const uint16 columns = MAX(1, (content(kOutConsoleWindow).width() - 16) / 8);
		Common::ScopedPtr<AmigaLegacyConsolePage> page(new AmigaLegacyConsolePage(columns, uint16(consoleRows())));
		uint16 pot = savedPot;
		bool restored = page->restoreHistory(state.amigaConsoleHistory, state.amigaConsoleReader, state.amigaConsoleWriter, state.amigaConsoleWrapped, pot);
		if (!restored) {
			pot = 0;
			restored = page->restoreHistory(state.amigaConsoleHistory, state.amigaConsoleReader, state.amigaConsoleWriter, state.amigaConsoleWrapped, pot);
		}
		if (restored) {
			_legacyConsolePage.reset(page.release());
			syncLegacyConsolePage();
			_consolePot = pot;
			if (state.amigaConsoleStatePresent)
				_consoleBody = state.amigaConsoleBody;
			return;
		}
	}
	if (state.amigaConsoleHistoryPresent && (_engine->isDejaVu2() || _engine->isShadowgate() || _engine->isUninvited()) &&
		_consoleHistory.restore(state.amigaConsoleHistory, state.amigaConsoleReader, state.amigaConsoleWriter,
								state.amigaConsoleWrapped, state.amigaConsoleActive)) {
		_encodedConsoleEnabled = true;
		_console = _consoleHistory.laterText();
		_consoleBody = state.amigaConsoleStatePresent ? state.amigaConsoleBody : _consoleHistory.body(consoleScrollPageCharacters());
		scrollConsoleToPot(savedPot, true);
		return;
	}
	scrollConsoleToPage(state.consoleScroll);
	if (state.amigaConsoleStatePresent) {
		_consoleCharacter = state.amigaConsoleCharacter == 0xffffffff ? 0xffffffff : MIN<uint32>(state.amigaConsoleCharacter, _console.size());
		_consolePot = state.amigaConsolePot;
		_consoleBody = state.amigaConsoleBody;
	} else {
		const uint32 block = _consoleBlockStart;
		_consoleBlockStart = 0;
		updateConsoleScrollBar(_consoleRow);
		_consoleBlockStart = block;
	}
}

Common::JSONValue *AmigaGui::diagnosticState() {
	using namespace Common;
	JSONObject result;
	const AmigaPointer &pointer = _pointers[_cursorBusy ? 1 : 0];
	JSONObject cursor;
	cursor["installed"] = new JSONValue(_cursorInstalled);
	cursor["busy"] = new JSONValue(_cursorBusy);
	cursor["width"] = new JSONValue((long long)pointer.width);
	cursor["height"] = new JSONValue((long long)pointer.height);
	cursor["hotspot_x"] = new JSONValue((long long)pointer.hotspotX);
	cursor["hotspot_y"] = new JSONValue((long long)pointer.hotspotY);
	uint32 cursorHash = 2166136261U;
	for (byte pixel : pointer.pixels)
		cursorHash = (cursorHash ^ pixel) * 16777619U;
	cursor["pixels_hash"] = new JSONValue((long long)cursorHash);
	result["cursor"] = new JSONValue(cursor);
	result["platform"] = new JSONValue("amiga");
	result["object_capture"] = new JSONValue(hasPendingObjectCapture());
	result["console_encoded_history"] = new JSONValue(usesEncodedConsoleHistory() || usesSynchronousConsoleWriter());
	result["console_write_suspended"] = new JSONValue(isConsoleWriteSuspended());
	if (usesEncodedConsoleHistory() || usesSynchronousConsoleWriter()) {
		uint32 hash = 2166136261U;
		for (byte value : _consoleHistory.bytes())
			hash = (hash ^ value) * 16777619U;
		result["console_history_hash"] = new JSONValue((long long)hash);
		result["console_history_reader"] = new JSONValue((long long)_consoleHistory.reader());
		result["console_history_writer"] = new JSONValue((long long)_consoleHistory.writer());
		result["console_history_extent"] = new JSONValue((long long)_consoleHistory.extent());
		result["console_history_wrapped"] = new JSONValue(_consoleHistory.wrapped());
		result["console_history_active"] = new JSONValue(_consoleHistory.active());
	}
	result["save_allowed"] = new JSONValue(_engine->canSaveGameStateCurrently());
	result["menu_open"] = new JSONValue(_menuOpen);
	result["pending_menu_action"] = new JSONValue((long long)_pendingMenuAction);
	result["font_size"] = new JSONValue((long long)8);
	result["console_scroll"] = new JSONValue((long long)_consoleRow);
	result["console_character_scroll"] = new JSONValue(_consoleCharacter == 0xffffffff ? -1LL : (long long)_consoleCharacter);
	result["console_scroll_pot"] = new JSONValue((long long)_consolePot);
	result["console_scroll_body"] = new JSONValue((long long)_consoleBody);
	result["console_scroll_page_characters"] = new JSONValue((long long)consoleScrollPageCharacters());
	result["console_scroll_storage_characters"] = new JSONValue((long long)amigaConsoleScrollLength(_console, _engine->isDejaVu()));
	JSONArray windows;
	for (const auto &data : _windows) {
		JSONObject item;
		item["reference"] = new JSONValue((long long)data.refcon);
		item["object"] = new JSONValue((long long)data.objRef);
		item["title"] = new JSONValue(Common::U32String(data.title, Common::kLatin1).encode(Common::kUtf8));
		item["visible"] = new JSONValue(bool(data.visible));
		JSONArray bounds;
		bounds.push_back(new JSONValue((long long)data.bounds.left));
		bounds.push_back(new JSONValue((long long)data.bounds.top));
		bounds.push_back(new JSONValue((long long)data.bounds.right));
		bounds.push_back(new JSONValue((long long)data.bounds.bottom));
		item["bounds"] = new JSONValue(bounds);
		const Common::Rect inner = content(data.refcon);
		JSONArray innerBounds;
		innerBounds.push_back(new JSONValue((long long)inner.left));
		innerBounds.push_back(new JSONValue((long long)inner.top));
		innerBounds.push_back(new JSONValue((long long)inner.right));
		innerBounds.push_back(new JSONValue((long long)inner.bottom));
		item["inner_bounds"] = new JSONValue(innerBounds);
		JSONArray scroll;
		scroll.push_back(new JSONValue((long long)data.scrollPos.x));
		scroll.push_back(new JSONValue((long long)data.scrollPos.y));
		item["scroll_origin"] = new JSONValue(scroll);
		item["active"] = new JSONValue(data.refcon == _active);
		JSONArray children;
		for (const auto &child : data.children) {
			if (children.size() >= 2048)
				break;
			JSONObject object;
			object["id"] = new JSONValue((long long)child.obj);
			const Common::Point position = objectPaintPosition(data.refcon, child.obj) - data.scrollPos + objectOrigin(data.refcon);
			ImageAsset *image = asset(child.obj);
			object["visible"] = new JSONValue(_engine->isObjVisible(child.obj));
			object["clickable"] = new JSONValue(_engine->isObjClickable(child.obj));
			if (!image) {
				children.push_back(new JSONValue(object));
				continue;
			}
			JSONArray origin;
			origin.push_back(new JSONValue((long long)position.x));
			origin.push_back(new JSONValue((long long)position.y));
			const Common::Point size = image->getBoundsSize(false);
			origin.push_back(new JSONValue((long long)size.x));
			origin.push_back(new JSONValue((long long)size.y));
			object["screen_geometry"] = new JSONValue(origin);
			bool found = false;
			const Common::Point hitPosition = position;
			for (int y = 0; _engine->isObjClickable(child.obj) && !found && y < size.y; ++y) {
				for (int x = 0; x < size.x; ++x) {
					const Common::Point pixel = hitPosition + Common::Point(x, y);
					if (!inner.contains(pixel) || at(pixel) != data.refcon || !image->isPointInside(Common::Point(x, y)))
						continue;
					bool covered = false;
					for (const auto &sibling : data.children) {
						if (sibling.obj <= child.obj || !_engine->isObjClickable(sibling.obj))
							continue;
						const Common::Point local = pixel - objectOrigin(data.refcon) + data.scrollPos - _engine->getObjPosition(sibling.obj);
						if (asset(sibling.obj) && asset(sibling.obj)->isPointInside(local)) {
							covered = true;
							break;
						}
					}
					if (covered)
						continue;
					JSONArray hit;
					hit.push_back(new JSONValue((long long)pixel.x));
					hit.push_back(new JSONValue((long long)pixel.y));
					object["hit"] = new JSONValue(hit);
					found = true;
					break;
				}
			}
			children.push_back(new JSONValue(object));
		}
		item["children"] = new JSONValue(children);

		windows.push_back(new JSONValue(item));
	}
	result["windows"] = new JSONValue(windows);
	JSONArray markers;
	for (const auto &marker : _exitMarkers) {
		JSONObject value;
		value["object"] = new JSONValue((long long)marker.object);
		value["cached_x"] = new JSONValue((long long)marker.point.x);
		value["cached_y"] = new JSONValue((long long)marker.point.y);
		value["interior_pick"] = new JSONValue((long long)pickExit(marker.point + Common::Point(2, 2)));
		markers.push_back(new JSONValue(value));
	}
	result["exit_markers"] = new JSONValue(markers);
	result["dialog_open"] = new JSONValue(isDialogOpen());
	if (_showDiploma || _dialog) {
		JSONObject dialog;
		JSONArray elements;
		if (!_showDiploma && (_dialog == 4 || _dialog == 6 || _dialog == 7)) {
			for (uint i = 0; i < 2; ++i) {
				const Common::Rect bounds = restartButtonBounds(i);
				JSONObject element;
				element["text"] = new JSONValue(restartButtonLabel(i));
				element["x"] = new JSONValue((long long)bounds.left);
				element["y"] = new JSONValue((long long)bounds.top);
				element["width"] = new JSONValue((long long)bounds.width());
				element["height"] = new JSONValue((long long)bounds.height());
				elements.push_back(new JSONValue(element));
			}
		} else {
			const char *labels[] = {_showDiploma ? "Print" : _dialog == 2 ? "Cancel"
																		  : "New",
									_showDiploma ? "Quit" : _dialog == 2 ? "OK"
																		 : "Open",
									"Quit"};
			const int count = _showDiploma || _dialog == 2 ? 2 : _dialog == 5 ? 1
																			  : 3;
			for (int i = 0; i < count; ++i) {
				JSONObject element;
				element["text"] = new JSONValue(_dialog == 5 && !_showDiploma ? "OK" : labels[i]);
				element["x"] = new JSONValue((long long)(_showDiploma ? 96 + i * 72 : _dialog == 5 ? 132
																				  : _dialog == 2   ? (i ? 223 : 27)
																								   : 48 + i * 80));
				element["y"] = new JSONValue((long long)(_showDiploma ? 186 : 112));
				element["width"] = new JSONValue((long long)(_dialog == 2 && !_showDiploma ? (i ? 50 : 66) : 56));
				element["height"] = new JSONValue((long long)(_showDiploma ? 13 : 10));
				elements.push_back(new JSONValue(element));
			}
		}
		dialog["elements"] = new JSONValue(elements);
		result["dialog"] = new JSONValue(dialog);
	}
	result["console_font_size"] = new JSONValue((long long)8);
	JSONArray order;
	for (WindowReference reference : _stack)
		order.push_back(new JSONValue((long long)reference));
	result["window_order"] = new JSONValue(order);
	JSONArray controls;
	static const char *labels[] = {"Examine", "Open", "Close", "Speak", "Operate", "Go", "Hit", "Consume"};
	static const ControlAction actions[] = {kExamine, kOpen, kClose, kSpeak, kOperate, kGo, kHit, kConsume};

	for (uint i = 0; i < ARRAYSIZE(labels); ++i) {
		JSONObject control;
		control["title"] = new JSONValue(labels[i]);
		control["action"] = new JSONValue((long long)actions[i]);
		JSONArray rect;
		const Common::Rect bounds = commandBounds(i);
		rect.push_back(new JSONValue((long long)bounds.left));
		rect.push_back(new JSONValue((long long)bounds.top));
		rect.push_back(new JSONValue((long long)bounds.right));
		rect.push_back(new JSONValue((long long)bounds.bottom));
		control["bounds"] = new JSONValue(rect);
		controls.push_back(new JSONValue(control));
	}
	result["controls"] = new JSONValue(controls);

	return new JSONValue(result);
}

} // namespace MacVenture
