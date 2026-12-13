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

#include "common/file.h"
#include "common/config-manager.h"
#include "common/formats/json.h"
#include "common/ptr.h"
#include "common/memstream.h"
#include "common/savefile.h"
#include "common/system.h"
#include "common/translation.h"
#include "common/debug-channels.h"
#include "common/debug.h"
#include "image/bmp.h"
#include "image/pict.h"
#include "graphics/macgui/macfontmanager.h"
#include "graphics/macgui/mactextwindow.h"
#include "gui/gui-manager.h"
#include "gui/message.h"

#include "macventure/gui.h"
#include "macventure/inventory_layout.h"
#include "macventure/menu_resources.h"
#include "macventure/saveformat.h"
#include "macventure/presentation.h"
#include "macventure/console_document.h"
#include "macventure/monochrome.h"
#include "macventure/printing.h"
#include "macventure/dialog.h"
#include "macventure/about.h"

namespace MacVenture {

enum {
	kExitButtonWidth = 10,
	kExitButtonHeight = 10
};

enum {
	kAboutFilenameID = 0x81
};

enum {
	kMenuHighLevel = -1,
	kMenuAbout = 0,
	kMenuFile = 1,
	kMenuEdit = 2,
	kMenuSpecial = 3,
	kMenuFont = 4,
	kMenuFontSize = 5
};

enum {
	kCommandNum = 8
};

enum {
	kDragThreshold = 5
};

const bool kLoadStaticMenus = true;

static const struct {
	const char *name;
	uint16 id;
} consoleFonts[] = {
	{"Chicago", Graphics::kMacFontSystem},
	{"Courier", Graphics::kMacFontCourier},
	{"Geneva", Graphics::kMacFontGeneva},
	{"Helvetica", Graphics::kMacFontHelvetica},
	{"Monaco", Graphics::kMacFontMonaco},
	{"New York", Graphics::kMacFontNewYork},
	{"Palatino", Graphics::kMacFontPalatino},
	{"Symbol", Graphics::kMacFontSymbol},
	{"Times", Graphics::kMacFontTimes}};

static void moveRectTo(Common::Rect &rect, int left, int top) {
	rect.translate(left - rect.left, top - rect.top);
}

static int centerIn(int outerSize, int innerSize) {
	return (outerSize - innerSize) / 2;
}

static int rightAlignToDesktop(const Common::Rect &rect, int desktopWidth) {
	return desktopWidth - (kScreenWidth - rect.right) - rect.width();
}

static int bottomAlignToDesktop(const Common::Rect &rect, int desktopHeight) {
	return desktopHeight - (kScreenHeight - rect.bottom) - rect.height();
}

static Common::SeekableReadStream *openRawResourceForkResource(const Common::Path &path, uint32 typeID, int16 resID) {
	Common::SeekableReadStream *fork = Common::MacResManager::openFileOrDataFork(path);
	if (!fork)
		return nullptr;

	if (fork->size() < 16) {
		delete fork;
		return nullptr;
	}

	uint32 dataOffset = fork->readUint32BE();
	uint32 mapOffset = fork->readUint32BE();
	uint32 dataLength = fork->readUint32BE();
	uint32 mapLength = fork->readUint32BE();
	if (dataOffset + dataLength > (uint32)fork->size() || mapOffset + mapLength > (uint32)fork->size()) {
		delete fork;
		return nullptr;
	}

	fork->seek(mapOffset + 24);
	uint16 typeListOffset = fork->readUint16BE();
	uint32 typeList = mapOffset + typeListOffset;
	if (typeList + 2 > (uint32)fork->size()) {
		delete fork;
		return nullptr;
	}

	fork->seek(typeList);
	uint16 typeCount = fork->readUint16BE() + 1;
	for (uint16 typeIndex = 0; typeIndex < typeCount; ++typeIndex) {
		uint32 typeEntry = typeList + 2 + typeIndex * 8;
		if (typeEntry + 8 > (uint32)fork->size())
			break;

		fork->seek(typeEntry);
		uint32 candidateType = fork->readUint32BE();
		uint16 resourceCount = fork->readUint16BE() + 1;
		uint32 refList = typeList + fork->readUint16BE();
		if (candidateType != typeID)
			continue;

		for (uint16 resourceIndex = 0; resourceIndex < resourceCount; ++resourceIndex) {
			uint32 ref = refList + resourceIndex * 12;
			if (ref + 12 > (uint32)fork->size())
				break;

			fork->seek(ref);
			int16 candidateID = fork->readSint16BE();
			fork->skip(3);
			uint32 itemOffset = fork->readByte() << 16;
			itemOffset |= fork->readByte() << 8;
			itemOffset |= fork->readByte();
			if (candidateID != resID)
				continue;

			uint32 itemPosition = dataOffset + itemOffset;
			if (itemPosition + 4 > (uint32)fork->size())
				break;

			fork->seek(itemPosition);
			uint32 itemLength = fork->readUint32BE();
			if (itemPosition + 4 + itemLength > (uint32)fork->size())
				break;

			Common::SeekableReadStream *resource = fork->readStream(itemLength);
			delete fork;
			return resource;
		}
	}

	delete fork;
	return nullptr;
}

static const Graphics::MacMenuData menuSubItems[] = {
	{kMenuHighLevel, "File", 0, 0, false},
	{kMenuHighLevel, "Edit", 0, 0, false},
	{kMenuHighLevel, "Special", 0, 0, false},
	{kMenuHighLevel, "Font", 0, 0, false},
	{kMenuHighLevel, "FontSize", 0, 0, false},

	{kMenuFile, "New", kMenuActionNew, 0, true},
	{kMenuFile, nullptr, 0, 0, false},
	{kMenuFile, "Open...", kMenuActionOpen, 'O', true},
	{kMenuFile, "Save", kMenuActionSave, 'S', true},
	{kMenuFile, "Save as...", kMenuActionSaveAs, 0, true},
	{kMenuFile, nullptr, 0, 0, false},
	{kMenuFile, "Quit", kMenuActionQuit, 'Q', true},

	{kMenuEdit, "Undo", kMenuActionUndo, 'Z', false},
	{kMenuEdit, nullptr, 0, 0, false},
	{kMenuEdit, "Cut", kMenuActionCut, 'X', false},
	{kMenuEdit, "Copy", kMenuActionCopy, 'C', false},
	{kMenuEdit, "Paste", kMenuActionPaste, 'V', false},
	{kMenuEdit, "Clear", kMenuActionClear, 0, false},

	{kMenuSpecial, "Clean Up", kMenuActionCleanUp, 0, true},
	{kMenuSpecial, "Mess Up", kMenuActionMessUp, 0, true},

	{0, nullptr, 0, 0, false}};

bool commandsWindowCallback(Graphics::WindowClick, Common::Event &event, void *gui);
bool mainGameWindowCallback(Graphics::WindowClick, Common::Event &event, void *gui);
bool outConsoleWindowCallback(Graphics::WindowClick, Common::Event &event, void *gui);
bool selfWindowCallback(Graphics::WindowClick, Common::Event &event, void *gui);
bool exitsWindowCallback(Graphics::WindowClick, Common::Event &event, void *gui);
bool diplomaWindowCallback(Graphics::WindowClick, Common::Event &event, void *gui);
bool inventoryWindowCallback(Graphics::WindowClick, Common::Event &event, void *gui);

void menuCommandsCallback(int action, Common::String &text, void *data);

Gui::Gui(MacVentureEngine *engine, Common::MacResManager *resman) {
	_engine = engine;
	_resourceManager = resman;
	_windowData = nullptr;
	_controlData = nullptr;
	_dialog = nullptr;
	_aboutPlaying = false;
	const GlobalSettings &settings = _engine->getGlobalSettings();
	_consoleFont = Graphics::MacFont(settings._defaultFont, settings._defaultSize);
	if (ConfMan.hasKey("macventure_text_font")) {
		const int configured = ConfMan.getInt("macventure_text_font");
		for (const auto &font : consoleFonts) {
			if (configured == font.id)
				_consoleFont.setId(font.id);
		}
	}
	if (ConfMan.hasKey("macventure_text_size"))
		_consoleFont = Graphics::MacFont(_consoleFont.getId(), CLIP(ConfMan.getInt("macventure_text_size"), 9, 32));
	_pendingDialogAction = kDANone;

	_activeWinRef = kNoWindow;

	_cursor = new Cursor(this);

	_consoleText = new ConsoleText(this);
	_needsRedraw = true;
	_menusContinuation = false;
	_closeBoxPressedWindow = kNoWindow;
	_closeBoxPressedObject = 0;
	_closeBoxReleasedWindow = kNoWindow;
	_graphics = nullptr;
	_diplomaImage = nullptr;
	_diplomaWindow = nullptr;
	_diplomaFontId = Graphics::kMacFontSystem;
	_diplomaFontSize = 12;
	_diplomaCaretTime = 0;
	_diplomaCaretVisible = false;
	_diplomaNameBounds = Common::Rect();

	_lassoStart = Common::Point(0, 0);
	_lassoEnd = Common::Point(0, 0);
	_lassoBeingDrawn = false;
	_lassoWinRef = WindowReference(0);

	initGUI();
}

Gui::~Gui() {

	if (_windowData)
		delete _windowData;

	if (_controlData)
		delete _controlData;

	if (_exitsData)
		delete _exitsData;

	if (_cursor)
		delete _cursor;

	if (_consoleText)
		delete _consoleText;

	if (_dialog)
		delete _dialog;

	clearAssets();

	if (_graphics)
		delete _graphics;
}

void Gui::initGUI() {
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.init.begin", "screen=%dx%d", _engine->getDesktopWidth(), _engine->getDesktopHeight());
#endif
	_screen.create(_engine->getDesktopWidth(), _engine->getDesktopHeight(), Graphics::PixelFormat::createFormatCLUT8());
	_wm.setScreen(&_screen);

	// Menu
	_menu = _wm.addMenu();
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.menu.created", "menu=%p", (const void *)_menu);
#endif
	if (!loadMenus())
		error("GUI: Could not load menus");
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.menus.loaded", "");
#endif
	_menu->setCommandsCallback(menuCommandsCallback, this);
	_menu->calcDimensions();

#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.graphics.before", "");
#endif
	loadGraphics();
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.graphics.after", "graphics=%p", (const void *)_graphics);
#endif

	if (!loadWindows())
		error("GUI: Could not load windows");
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.windows.loaded", "");
#endif

	initWindows();
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.windows.initialized", "");
#endif

	assignObjReferences();
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.obj_refs.assigned", "");
#endif

	if (!loadControls())
		error("GUI: Could not load controls");
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.controls.loaded", "");
#endif

	draw();
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.init.end", "");
#endif
}

void Gui::reloadInternals() {
	clearAssets();
	loadGraphics();
}

void Gui::draw() {
	updateDiplomaCaret();
	const bool continuation = _engine->needsClickToContinue();
	if (_menusContinuation != continuation) {
		_menusContinuation = continuation;
		_needsRedraw = true;
	}
	if (_needsRedraw) {
		// The separator shares action zero with About; leave its state untouched.
		Graphics::MacMenuItem *about = _menu->getSubMenuItem(_menu->getMenuItem(kMenuAbout), 0);
		_wm.setMenuItemEnabled(about, !continuation);
		const bool canSave = _engine->canSaveGameStateCurrently();
		_menu->enableCommand(kMenuFile, kMenuActionSave, canSave);
		_menu->enableCommand(kMenuFile, kMenuActionSaveAs, canSave);
		const bool canCopy = _activeWinRef == kOutConsoleWindow && _outConsoleWindow && !_outConsoleWindow->getSelection().empty();
		_menu->enableCommand(kMenuEdit, kMenuActionCopy, canCopy);
		for (int index = 0; index < _menu->numberOfMenus(); ++index) {
			Graphics::MacMenuItem *item = _menu->getMenuItem(index);
			if (item) {
				const bool inventory = _activeWinRef >= kInventoryStart && _activeWinRef < kCommandsWindow && findWindow(_activeWinRef);
				const bool gameMenu = index == kMenuFile || index == kMenuEdit || index == kMenuSpecial;
				_wm.setMenuItemEnabled(item, !isDialogOpen() && (!gameMenu || !continuation) && (index != kMenuSpecial || inventory));
			}
		}
		_wm.setFullRefresh(true);

		drawWindows();

		if (_activeWinRef != kNoWindow) {
			Graphics::MacWindow *activeWindow = findWindow(_activeWinRef);
			if (activeWindow)
				_wm.setActiveWindow(activeWindow->getId());
		}

		_needsRedraw = false;
	}

	_wm.draw();

	drawDraggedObjects();
	drawDialog();
	drawTurnCounterOverlay();
	// TODO: When window titles with custom borders are in MacGui, this should be used.
	//drawWindowTitle(kMainGameWindow, _mainGameWindow->getWindowSurface());
}

void Gui::markRedraw() {
	_needsRedraw = true;
}

void Gui::observePresentedScene(uint32 millis) {
	if (!_mainGameWindow)
		return;
	Common::Rect bounds = _mainGameWindow->getInnerDimensions();
	bounds.clip(Common::Rect(_screen.w, _screen.h));
	_sceneFrames.record(_screen.rawSurface(), bounds, kColorBlack, millis);
}

static Common::JSONValue *windowRectState(const Common::Rect &bounds) {
	Common::JSONArray values;
	values.push_back(new Common::JSONValue((long long)bounds.left));
	values.push_back(new Common::JSONValue((long long)bounds.top));
	values.push_back(new Common::JSONValue((long long)bounds.right));
	values.push_back(new Common::JSONValue((long long)bounds.bottom));
	return new Common::JSONValue(values);
}

Common::JSONValue *Gui::diagnosticState() {
	using namespace Common;
	JSONObject state;
	state["snap_effects"] = new JSONValue((long long)_snapEffects);
	state["close_effects"] = new JSONValue((long long)_closeEffects);
	state["outline_frames"] = new JSONValue((long long)_outlineFrames);
	JSONArray outlines;
	for (const auto &bounds : _lastOutlineFrames)
		outlines.push_back(windowRectState(bounds));
	state["last_outline_frames"] = new JSONValue(outlines);
	state["active_window"] = new JSONValue((long long)_activeWinRef);
	state["dialog_open"] = new JSONValue(isDialogOpen());
	state["about_playing"] = new JSONValue(_aboutPlaying);
	if (_aboutPlayer)
		state["about"] = _aboutPlayer->diagnosticState();
	state["console_font"] = new JSONValue((long long)_consoleFont.getId());
	state["console_font_size"] = new JSONValue((long long)_consoleFont.getSize());
	state["console_scroll"] = new JSONValue((long long)(_outConsoleWindow ? _outConsoleWindow->getScrollPosition() : 0));
	state["console_document_rows"] = new JSONValue((long long)(_outConsoleWindow ? getConsoleRowCount() : 0));
	state["console_line_height"] = new JSONValue((long long)(_outConsoleWindow && _outConsoleWindow->getRowCount() ? _outConsoleWindow->getLineHeight(0) + _outConsoleWindow->getLineSpacing() : 0));
	JSONArray sourceRows;
	bool completeSourceRows = false;
	if (_outConsoleWindow && _consoleHistory.size() <= 32768) {
		Common::Array<uint32> starts;
		const bool mapped = _outConsoleWindow->getSourceLineStarts(Common::U32String(_consoleHistory, Common::kUtf8), starts);
		completeSourceRows = mapped && starts.size() <= 512;
		for (uint i = 0; mapped && i < MIN<uint>(starts.size(), 512); ++i)
			sourceRows.push_back(new JSONValue((long long)starts[i]));
	}
	state["console_source_line_starts"] = new JSONValue(sourceRows);
	state["console_source_line_starts_complete"] = new JSONValue(completeSourceRows);
	if (_engine->getGameState() == kGameStateWinning && _diplomaWindow) {
		JSONObject diploma;
		const Graphics::Font *font = _wm._fontMan->getFont(Graphics::MacFont(_diplomaFontId, _diplomaFontSize));
		diploma["name"] = new JSONValue(_diplomaName);
		diploma["font_id"] = new JSONValue((long long)_diplomaFontId);
		diploma["font_size"] = new JSONValue((long long)_diplomaFontSize);
		diploma["font_max_width"] = new JSONValue((long long)font->getMaxCharWidth());
		diploma["font_height"] = new JSONValue((long long)font->getFontHeight());
		diploma["text_width"] = new JSONValue((long long)font->getStringWidth(_diplomaName));
		diploma["name_bounds"] = windowRectState(_diplomaNameBounds);
		diploma["caret_bounds"] = windowRectState(diplomaCaretBounds());
		diploma["caret_visible"] = new JSONValue(_diplomaCaretVisible);
		state["diploma"] = new JSONValue(diploma);
	}
	JSONArray windowOrder;
	if (_windowData) {
		for (const auto *stackWindow : _wm.getWindowStack()) {
			for (const auto &data : *_windowData) {
				if (findWindow(data.refcon) == stackWindow && windowOrder.size() < 64)
					windowOrder.push_back(new JSONValue((long long)data.refcon));
			}
		}
	}
	state["window_order"] = new JSONValue(windowOrder);
	if (_dialog)
		state["dialog"] = _dialog->diagnosticState();
	JSONArray windows;
	if (_windowData) {
		for (const auto &data : *_windowData) {
			Graphics::MacWindow *window = findWindow(data.refcon);
			if (!window)
				continue;
			if (windows.size() == 64)
				break;
			JSONObject item;
			item["reference"] = new JSONValue((long long)data.refcon);
			item["object"] = new JSONValue((long long)data.objRef);
			item["title"] = new JSONValue(U32String(window->getTitle()).substr(0, 256).encode());
			item["visible"] = new JSONValue(window->isVisible());
			item["active"] = new JSONValue(window->isActive());
			item["bounds"] = windowRectState(window->getDimensions());
			item["inner_bounds"] = windowRectState(window->getInnerDimensions());
			JSONArray origin;
			origin.push_back(new JSONValue((long long)data.scrollPos.x));
			origin.push_back(new JSONValue((long long)data.scrollPos.y));
			item["scroll_origin"] = new JSONValue(origin);
			windows.push_back(new JSONValue(item));
		}
		state["windows_truncated"] = new JSONValue(_windowData->size() > 64);
	}
	state["windows"] = new JSONValue(windows);
	JSONArray controls;
	if (_controlData) {
		for (const auto &data : *_controlData) {
			if (controls.size() == 32)
				break;
			JSONObject item;
			item["action"] = new JSONValue((long long)data.getData().refcon);
			item["title"] = new JSONValue(data.getData().title);
			item["bounds"] = windowRectState(data.getData().bounds);
			controls.push_back(new JSONValue(item));
		}
		state["controls_truncated"] = new JSONValue(_controlData->size() > 32);
	}
	state["controls"] = new JSONValue(controls);
	JSONArray menus;
	if (_menu) {
		for (int index = 0; index < _menu->numberOfMenus() && index < 16; ++index) {
			const Graphics::MacMenuItem *menu = _menu->getMenuItem(index);
			if (!menu)
				continue;
			JSONObject item;
			item["title"] = new JSONValue(menu->unicode ? menu->unicodeText.encode() : Common::String(Common::U32String(menu->text, Common::kMacRoman)));
			item["enabled"] = new JSONValue(menu->enabled);
			item["bounds"] = windowRectState(menu->bbox);
			JSONArray entries;
			if (menu->submenu) {
				item["dropdown_bounds"] = windowRectState(menu->submenu->bbox);
				item["row_height"] = new JSONValue((long long)_menu->getDropdownItemHeight());
				for (const auto *entry : menu->submenu->items) {
					if (entries.size() == 64)
						break;
					JSONObject details;
					details["title"] = new JSONValue(entry->unicode ? entry->unicodeText.encode() : Common::String(Common::U32String(entry->text, Common::kMacRoman)));
					details["action"] = new JSONValue((long long)entry->action);
					details["enabled"] = new JSONValue(entry->enabled);
					details["checked"] = new JSONValue(entry->checked);
					details["shortcut"] = new JSONValue((long long)(byte)entry->shortcut);
					details["bounds"] = windowRectState(entry->bbox);
					entries.push_back(new JSONValue(details));
				}
				item["entries_truncated"] = new JSONValue(menu->submenu->items.size() > 64);
			}
			item["entries"] = new JSONValue(entries);
			menus.push_back(new JSONValue(item));
		}
		state["menus_truncated"] = new JSONValue(_menu->numberOfMenus() > 16);
	}
	state["menus"] = new JSONValue(menus);
	return new JSONValue(state);
}

void Gui::drawMenu() {
	_menu->draw(&_screen);
}

bool Gui::decodeStartupScreen() {
	Common::SeekableReadStream *stream = Common::MacResManager::openFileOrDataFork("StartupScreen");

	if (!stream)
		return false;

	const int left = (_engine->getDesktopWidth() - kScreenWidth) / 2;
	const int top = (_engine->getDesktopHeight() - kScreenHeight) / 2;
	_screen.fillRect(Common::Rect(_engine->getDesktopWidth(), _engine->getDesktopHeight()), kColorBlack);

	for (int y = 0; y < kScreenHeight; y++) {
		for (int x = 0; x < kScreenWidth / 8; x++) {
			byte b = stream->readByte();

			for (int z = 0; z < 8; z++) {
				_screen.setPixel(left + 8 * x + z, top + y, (b & (0x80 >> z)) ? kColorBlack : kColorWhite);
			}
		}
	}

	return true;
}

bool Gui::decodeTitleScreen() {
	Common::MacResManager resMan;
	Common::Path titlePath = _engine->getFilePath(kTitlePathID);

#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.title.decode.begin", "path=%s", titlePath.toString().c_str());
#endif
	if (resMan.open(titlePath)) {
		Common::SeekableReadStream *stream = resMan.getResource(MKTAG('P', 'P', 'I', 'C'), 0);
		if (!stream) {
#ifdef MACVENTURE_TRACE_BUILD
			_engine->traceRuntime("gui.title.ppic.normal.missing", "path=%s", titlePath.toString().c_str());
#endif
			stream = openRawResourceForkResource(titlePath, MKTAG('P', 'P', 'I', 'C'), 0);
		}

		if (stream) {
			// New PPICT title screen
#ifdef MACVENTURE_TRACE_BUILD
			_engine->traceRuntime("gui.title.ppic.opened", "path=%s size=%d", titlePath.toString().c_str(), (int)stream->size());
#endif
			ImageAsset *title = new ImageAsset(stream);

			_screen.fillRect(Common::Rect(_engine->getDesktopWidth(), _engine->getDesktopHeight()), kColorBlack);
			title->blitInto(&_screen, (_engine->getDesktopWidth() - title->getWidth()) / 2,
							(_engine->getDesktopHeight() - title->getHeight()) / 2, kBlitDirect);

			delete title;
		} else {
			// Old PACK title screen
#ifdef MACVENTURE_TRACE_BUILD
			_engine->traceRuntime("gui.title.pack.open.begin", "path=%s", titlePath.toString().c_str());
#endif
			stream = Common::MacResManager::openFileOrDataFork(titlePath);
			if (!stream)
				return false;

			if (stream->size() >= 16) {
				uint32 dataOffset = stream->readUint32BE();
				uint32 mapOffset = stream->readUint32BE();
				uint32 dataLength = stream->readUint32BE();
				uint32 mapLength = stream->readUint32BE();
				stream->seek(0);
				if (dataOffset + dataLength <= (uint32)stream->size() && mapOffset + mapLength <= (uint32)stream->size()) {
#ifdef MACVENTURE_TRACE_BUILD
					_engine->traceRuntime("gui.title.pack.raw_fork.skip", "path=%s size=%d", titlePath.toString().c_str(), (int)stream->size());
#endif
					delete stream;
					return false;
				}
			}

			stream->seek(0x200);
			_screen.fillRect(Common::Rect(_engine->getDesktopWidth(), _engine->getDesktopHeight()), kColorBlack);
			const int left = (_engine->getDesktopWidth() - kScreenWidth) / 2;
			const int top = (_engine->getDesktopHeight() - 302) / 2;

			for (int y = 0; y < 302; y++) {
				byte line[72];
				int count = 0;

				while (count < 72) {
					byte n = stream->readByte();

					if (n == 0x80) {
						// Do nothing
					} else if (n & 0x80) {
						n = (n ^ 0xFF) + 2;
						byte v = stream->readByte();

						while (n--)
							line[count++] = v;
					} else {
						n++;
						while (n--)
							line[count++] = stream->readByte();
					}
				}

				for (int x = 0; x < 512; x++)
					_screen.setPixel(left + x, top + y, (line[x / 8] & (0x80 >> (x % 8))) ? kColorBlack : kColorWhite);
			}

			delete stream;
		}
	}

	return true;
}

bool Gui::displayTitleScreenAndWait(uint32 ms) {
	g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, _engine->getDesktopWidth(), _engine->getDesktopHeight());

	uint32 now = g_system->getMillis();
	while (g_system->getMillis() < now + 3000) {
		if (_engine->shouldQuit())
			return false;

		Common::Event event;

		while (_engine->getEventManager()->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				return false;
		}

		g_system->updateScreen();
		g_system->delayMillis(10);
	}

	return true;
}

void Gui::drawTitle() {
	bool success = true;

#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.title.begin", "");
#endif
	_wm.pushCursor(Graphics::kMacCursorOff);

	if (decodeStartupScreen()) {
#ifdef MACVENTURE_TRACE_BUILD
		_engine->traceRuntime("gui.title.startup.decoded", "");
#endif
		success = displayTitleScreenAndWait(4000);
#ifdef MACVENTURE_TRACE_BUILD
		_engine->traceRuntime("gui.title.startup.displayed", "success=%d", success ? 1 : 0);
#endif
	}

	if (success) {
		if (decodeTitleScreen()) {
#ifdef MACVENTURE_TRACE_BUILD
			_engine->traceRuntime("gui.title.title.decoded", "");
#endif
			displayTitleScreenAndWait(4000);
#ifdef MACVENTURE_TRACE_BUILD
			_engine->traceRuntime("gui.title.title.displayed", "");
#endif
		}
	}

	_wm.popCursor();
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.title.end", "success=%d", success ? 1 : 0);
#endif
}

Common::Path Gui::getAboutFileName() const {
	Common::SeekableReadStream *res = _resourceManager->getResource(MKTAG('S', 'T', 'R', ' '), kAboutFilenameID);
	if (!res)
		return Common::Path("Deja About");

	byte length = res->readByte();
	char *fileName = new char[length + 1];
	res->read(fileName, length);
	fileName[length] = '\0';

	Common::U32String result(fileName, Common::kMacRoman);

	delete[] fileName;
	delete res;

	Common::Path path(result);
	if (!Common::File::exists(path))
		path = Common::Path("Deja About");

	return path;
}

bool Gui::displayAboutFrameAndWait(uint32 ms) {
	g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, _engine->getDesktopWidth(), _engine->getDesktopHeight());
	g_system->updateScreen();

	uint32 startTime = g_system->getMillis();

	while (true) {
		if (_engine->shouldQuit())
			return false;

		Common::Event event;
		while (_engine->getEventManager()->pollEvent(event)) {
			switch (event.type) {
			case Common::EVENT_QUIT:
			case Common::EVENT_RETURN_TO_LAUNCHER:
				_engine->requestQuit();
				return false;
			case Common::EVENT_LBUTTONDOWN:
				return true;
			default:
				break;
			}
		}

		if (ms && g_system->getMillis() - startTime >= ms)
			return true;

		g_system->delayMillis(10);
	}

	return true;
}

void Gui::blitPictToScreen(const Graphics::Surface *surface, int left, int top, bool transparentWhite) {
	if (!surface)
		return;

	for (int y = 0; y < surface->h; y++) {
		int sy = top + y;
		if (sy < 0 || sy >= _engine->getDesktopHeight())
			continue;

		for (int x = 0; x < surface->w; x++) {
			int sx = left + x;
			if (sx < 0 || sx >= _engine->getDesktopWidth())
				continue;

			if (surface->getPixel(x, y))
				_screen.setPixel(sx, sy, kColorBlack);
			else if (!transparentWhite)
				_screen.setPixel(sx, sy, kColorWhite);
		}
	}
}

void Gui::showAbout() {
	_menu->closeMenu();
	markRedraw();
	draw();
	if (_engine->isShadowgate() || _engine->isUninvited() || _engine->isDejaVu2()) {
		Common::MacResManager resources;
		if (!resources.open(getAboutFileName())) {
			warning("MacVenture: Cannot open the About resources");
			return;
		}
		_aboutPlaying = true;
		markRedraw();
		draw();
		{
			AboutPlayer player(_engine, resources, _screen, getCurrentFont());
			_aboutPlayer = &player;
			const bool played = _engine->isUninvited() ? player.runUninvited() : _engine->isDejaVu2() ? player.runDejaVu2()
																									  : player.run();
			_aboutPlayer = nullptr;
			if (!played)
				warning("MacVenture: Unsupported or malformed About presentation");
		}
		_aboutPlaying = false;
		markRedraw();
		return;
	}
	if (!_engine->isDejaVu())
		return;

	Common::MacResManager aboutResources;
	Common::Path aboutPath = getAboutFileName();

	if (!aboutResources.open(aboutPath)) {
		warning("MacVenture About: Could not open %s", aboutPath.toString().c_str());
		return;
	}

	static const int16 pictIDs[] = {128, 129, 130, 131, 132, 133};
	static const uint32 frameDelays[] = {900, 450, 450, 450, 450, 0};
	static const Common::Point aboutLampPos(271, 235);
	static const Common::Point aboutSmokePos(60, 66);
	const int aboutStageLeft = (_engine->getDesktopWidth() - kScreenWidth) / 2;
	const int aboutStageTop = (_engine->getDesktopHeight() - kScreenHeight) / 2;

	Common::Event event;
	while (_engine->getEventManager()->pollEvent(event)) {
		switch (event.type) {
		case Common::EVENT_QUIT:
		case Common::EVENT_RETURN_TO_LAUNCHER:
			_engine->requestQuit();
			return;
		default:
			break;
		}
	}

	_aboutPlaying = true;
	markRedraw();
	draw();
	_wm.pushCursor(Graphics::kMacCursorOff);
	bool keepGoing = true;

	for (uint i = 0; keepGoing && i < ARRAYSIZE(pictIDs); i++) {
		Common::SeekableReadStream *stream = aboutResources.getResource(MKTAG('P', 'I', 'C', 'T'), pictIDs[i]);
		if (!stream) {
			warning("MacVenture About: Missing PICT %d", pictIDs[i]);
			continue;
		}

		Image::PICTDecoder decoder;
		_screen.fillRect(Common::Rect(_engine->getDesktopWidth(), _engine->getDesktopHeight()), kColorWhite);
		if (decoder.loadStream(*stream)) {
			const Graphics::Surface *surface = decoder.getSurface();
			if (i == 0) {
				blitPictToScreen(surface, aboutStageLeft + aboutLampPos.x, aboutStageTop + aboutLampPos.y);
			} else if (i < ARRAYSIZE(pictIDs) - 1) {
				blitPictToScreen(surface, aboutStageLeft + aboutSmokePos.x, aboutStageTop + aboutSmokePos.y);

				Common::SeekableReadStream *lampStream = aboutResources.getResource(MKTAG('P', 'I', 'C', 'T'), pictIDs[0]);
				if (lampStream) {
					Image::PICTDecoder lampDecoder;
					if (lampDecoder.loadStream(*lampStream))
						blitPictToScreen(lampDecoder.getSurface(), aboutStageLeft + aboutLampPos.x, aboutStageTop + aboutLampPos.y);
					delete lampStream;
				}
			} else {
				blitPictToScreen(surface, aboutStageLeft + (kScreenWidth - surface->w) / 2,
								 aboutStageTop + (kScreenHeight - surface->h) / 2);
			}
		} else {
			warning("MacVenture About: Could not decode PICT %d", pictIDs[i]);
		}

		delete stream;

		keepGoing = displayAboutFrameAndWait(frameDelays[i]);
	}

	_wm.popCursor();
	_aboutPlaying = false;
	markRedraw();
}

void Gui::clearControls() {
	if (!_controlData)
		return;

	Common::Array<CommandButton>::iterator it = _controlData->begin();
	for (; it != _controlData->end(); ++it) {
		it->unselect();
	}
}

void Gui::initWindows() {
	Common::Rect bounds;
	BorderBounds bbs(0 , 0, 0, 0, 0, 0);

	applyExpandedDesktopLayout();

	// Game Controls Window
	_controlsWindow = _wm.addWindow(false, false, false);


	bounds = getWindowData(kCommandsWindow).bounds;
	bbs = borderBounds(findWindowData(kCommandsWindow).type);
	loadBorders(_controlsWindow, findWindowData(kCommandsWindow).type);
	_controlsWindow->resizeInner(bounds.width(), bounds.height());
	_controlsWindow->move(bounds.left - bbs.leftOffset, bounds.top - bbs.topOffset);

	_controlsWindow->setActive(false);
	_controlsWindow->setCallback(commandsWindowCallback, this);

	// Main Game Window
	_mainGameWindow = _wm.addWindow(false, false, false);
	bounds = getWindowData(kMainGameWindow).bounds;
	bbs = borderBounds(findWindowData(kMainGameWindow).type);

	loadBorders(_mainGameWindow, findWindowData(kMainGameWindow).type);
	_mainGameWindow->resizeInner(bounds.width(), bounds.height());
	_mainGameWindow->move(bounds.left - bbs.leftOffset, bounds.top - bbs.topOffset);

	_mainGameWindow->setActive(false);
	_mainGameWindow->setCallback(mainGameWindowCallback, this);

	// In-game Output Console
	bounds = getWindowData(kOutConsoleWindow).bounds;
	bbs = borderBounds(findWindowData(kOutConsoleWindow).type);
	_outConsoleWindow = _wm.addTextWindow(&_consoleFont, kColorBlack, kColorWhite,
										  bounds.width() - bbs.rightScrollbarWidth, Graphics::kTextAlignLeft, _menu);
	_outConsoleWindow->enableScrollbar(true);
	_outConsoleWindow->setAllowBlankBelow(true);
	_outConsoleWindow->setTextEditMode(true);
	_outConsoleWindow->setEditable(false);
	_outConsoleWindow->setSelectable(true);
	loadBorders(_outConsoleWindow, findWindowData(kOutConsoleWindow).type);
	_outConsoleWindow->setDimensions(bounds);
	_outConsoleWindow->resizeInner(bounds.width() - bbs.rightScrollbarWidth, bounds.height() - bbs.bottomScrollbarHeight);
	_outConsoleWindow->setTextInsetLeft(2);
	_outConsoleWindow->move(bounds.left - bbs.leftOffset, bounds.top - bbs.topOffset);
	_outConsoleWindow->setActive(false);
	_outConsoleWindow->setCallback(outConsoleWindowCallback, this);
	_outConsoleWindow->setTitle("Untitled");
	// Self Window
	_selfWindow = _wm.addWindow(false, true, false);

	bounds = getWindowData(kSelfWindow).bounds;
	bbs = borderBounds(findWindowData(kSelfWindow).type);
	loadBorders(_selfWindow, findWindowData(kSelfWindow).type);
	_selfWindow->resizeInner(bounds.width(), bounds.height());
	_selfWindow->move(bounds.left - bbs.leftOffset, bounds.top - bbs.topOffset);

	_selfWindow->setActive(false);
	_selfWindow->setCallback(selfWindowCallback, this);

	// Exits Window
	_exitsWindow = _wm.addWindow(false, false, false);

	bounds = getWindowData(kExitsWindow).bounds;
	bbs = borderBounds(findWindowData(kExitsWindow).type);
	loadBorders(_exitsWindow, findWindowData(kExitsWindow).type);
	_exitsWindow->resizeInner(bounds.width(), bounds.height());
	_exitsWindow->move(bounds.left - bbs.leftOffset, bounds.top - bbs.topOffset);

	_exitsWindow->setActive(false);
	_exitsWindow->setCallback(exitsWindowCallback, this);
	_exitsWindow->setTitle(findWindowData(kExitsWindow).title);
	_exitsWindow->setBackgroundPattern(kPatternLightGray);
}

void Gui::applyExpandedDesktopLayout() {
	if (!_engine->shouldUseExpandedDesktop())
		return;

	const int desktopWidth = _engine->getDesktopWidth();
	const int desktopHeight = _engine->getDesktopHeight();

	WindowData &commands = findWindowData(kCommandsWindow);
	WindowData &mainGame = findWindowData(kMainGameWindow);
	WindowData &console = findWindowData(kOutConsoleWindow);
	WindowData &self = findWindowData(kSelfWindow);
	WindowData &exits = findWindowData(kExitsWindow);

	moveRectTo(commands.bounds, centerIn(desktopWidth, commands.bounds.width()), commands.bounds.top);
	moveRectTo(mainGame.bounds, centerIn(desktopWidth, mainGame.bounds.width()), mainGame.bounds.top);
	moveRectTo(console.bounds, centerIn(desktopWidth, console.bounds.width()), bottomAlignToDesktop(console.bounds, desktopHeight));

	moveRectTo(self.bounds, rightAlignToDesktop(self.bounds, desktopWidth), self.bounds.top);
	moveRectTo(exits.bounds, rightAlignToDesktop(exits.bounds, desktopWidth), exits.bounds.top);

#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("gui.expanded_desktop.layout",
						  "commands=(%d,%d,%d,%d) main=(%d,%d,%d,%d) console=(%d,%d,%d,%d) self=(%d,%d,%d,%d) exits=(%d,%d,%d,%d)",
						  commands.bounds.left, commands.bounds.top, commands.bounds.right, commands.bounds.bottom,
						  mainGame.bounds.left, mainGame.bounds.top, mainGame.bounds.right, mainGame.bounds.bottom,
						  console.bounds.left, console.bounds.top, console.bounds.right, console.bounds.bottom,
						  self.bounds.left, self.bounds.top, self.bounds.right, self.bounds.bottom,
						  exits.bounds.left, exits.bounds.top, exits.bounds.right, exits.bounds.bottom);
#endif
}

const WindowData &Gui::getWindowData(WindowReference reference) {
	return findWindowData(reference);
}

const Graphics::Font &Gui::getCurrentFont() {
	return *_wm._fontMan->getFont(Graphics::MacFont(Graphics::kMacFontSystem, 12));
}

void Gui::bringToFront(WindowReference winID) {
	if (winID != kNoWindow) {
		Graphics::MacWindow *win = findWindow(winID);
		_wm.setActiveWindow(win->getId());
	}
	_activeWinRef = winID;

	Graphics::MacMenuItem *specialItem = _menu->getMenuItem("Special");

	if (!_engine->needsClickToContinue() && !isDialogOpen() && winID >= kInventoryStart && winID < kCommandsWindow) {
		_wm.setMenuItemEnabled(specialItem, true);
	} else {
		_wm.setMenuItemEnabled(specialItem, false);
	}
}

void Gui::setWindowTitle(WindowReference winID, const Common::String &string) {
	findWindowData(winID).title = string;
	findWindowData(winID).titleLength = string.size();
	findWindow(winID)->setTitle(string);
}

void Gui::updateWindowInfo(WindowReference ref, ObjID objID, const Common::Array<ObjID> &children) {
	if (ref == kNoWindow) {
		return;
	}
	WindowData &data = findWindowData(ref);
	data.children.clear();
	data.objRef = objID;
	uint32 originx = 0x7fff;
	uint32 originy = 0x7fff;
	for (uint i = 0; i < children.size(); i++) {
		if (children[i] != 1) {
			ObjID child = children[i];
			if (ref != kMainGameWindow) {
				Common::Point childPos = _engine->getObjPosition(child);
				originx = originx > (uint)childPos.x ? (uint)childPos.x : originx;
				originy = originy > (uint)childPos.y ? (uint)childPos.y : originy;
			}
			data.children.push_back(DrawableObject(child, kBlitBIC));
		}
	}
	if (originx != 0x7fff) {
		data.bounds.left = originx;
	}
	if (originy != 0x7fff) {
		data.bounds.top = originy;
	}
	if (ref != kMainGameWindow) {
		data.updateScroll = true;
	}
}

void Gui::addChild(WindowReference target, ObjID child) {
	WindowData &winData = findWindowData(target);
	uint index = 0;
	while (index < winData.children.size() && winData.children[index].obj < child)
		++index;
	winData.children.insert_at(index, DrawableObject(child, kBlitBIC));
	winData.updateScroll = true;
	_engine->updateWindow(winData.refcon);
}

void Gui::removeChild(WindowReference target, ObjID child) {
	WindowData &data = findWindowData(target);
	uint index = 0;
	for (;index < data.children.size(); index++) {
		if (data.children[index].obj == child) {
			break;
		}
	}

	if (index < data.children.size())
		data.children.remove_at(index);
}

void Gui::assignObjReferences() {
	findWindowData(kSelfWindow).objRef = 0;
}

WindowReference Gui::createInventoryWindow(ObjID objRef) {
	Graphics::MacWindow *newWindow = _wm.addWindow(true, true, false);
	WindowData newData;
	GlobalSettings settings = _engine->getGlobalSettings();
	if (!_objToInvRef.contains(objRef)) {
		WindowReference newRef = kInventoryStart;
		bool taken = true;
		while (taken) {
			taken = false;
			for (auto &invWindowData : _inventoryWindows) {
				if (invWindowData.ref == newRef) {
					taken = true;
					newRef = (WindowReference)(newRef + 1);
					break;
				}
			}
		}
		_objToInvRef[objRef] = newRef;
	}
	newData.refcon = _objToInvRef[objRef];

	const Common::Point origin = inventoryWindowOrigin(
		Common::Point(settings._invLeft, settings._invTop),
		Common::Point(settings._invOffsetX, settings._invOffsetY),
		_inventoryWindows.size(), Common::Rect(_screen.w, _screen.h), _engine->isUninvited());
	newData.bounds = Common::Rect(
		origin.x,
		origin.y,
		origin.x + settings._invWidth,
		origin.y + settings._invHeight);
	newData.type = kInvWindow;
	newData.hasCloseBox = true;
	newData.visible = true;
	newData.objRef = objRef;
	newData.scrollPos = Common::Point();
	newData.updateScroll = false;
	_windowData->push_back(newData);

	BorderBounds bbs = borderBounds(newData.type);
	//newWindow->setDimensions(newData.bounds);
	//newWindow->setActive(false);
	loadBorders(newWindow, newData.type);
	newWindow->resizeInner(newData.bounds.width(), newData.bounds.height() - bbs.bottomScrollbarHeight);
	newWindow->move(newData.bounds.left - bbs.leftOffset, newData.bounds.top - bbs.topOffset);
	InventoryCallbackStruct *callbackData = new InventoryCallbackStruct{this, newData.refcon};
	newWindow->setCallback(inventoryWindowCallback, callbackData);
	//newWindow->setCloseable(true);

	_inventoryWindows.push_back(InventoryWindowData{newWindow, newData.refcon, callbackData});

	debugC(1, kMVDebugGUI, "Create new inventory window. Reference: %d", newData.refcon);
	return newData.refcon;
}

Common::Point Gui::minimumInventoryScroll(WindowReference ref) {
	const WindowData &data = getWindowData(ref);
	int minimumX = 32767;
	int minimumY = 32767;
	bool found = false;
	for (const auto &child : data.children) {
		if (child.obj == 1)
			continue;
		const Common::Point position = _engine->getObjPosition(child.obj);
		minimumX = MIN(minimumX, int(position.x));
		minimumY = MIN(minimumY, int(position.y));
		found = true;
	}
	// The inventory's logical origin includes a margin around its contents.
	return found ? Common::Point(MAX(-32768, minimumX - 8), MAX(-32768, minimumY - 8)) : Common::Point();
}

void Gui::initializeInventoryScroll(WindowReference ref) {
	findWindowData(ref).scrollPos = minimumInventoryScroll(ref);
	markRedraw();
}

void Gui::clampInventoryScroll(WindowReference ref) {
	WindowData &data = findWindowData(ref);
	const Common::Point minimum = minimumInventoryScroll(ref);
	Graphics::MacWindow *window = findWindow(ref);
	if (!window)
		return;
	const Common::Rect viewport = window->getInnerDimensions();
	int maximumX = minimum.x;
	int maximumY = minimum.y;
	for (const auto &child : data.children) {
		if (child.obj == 1)
			continue;
		const Common::Rect bounds = _engine->getObjBounds(child.obj);
		maximumX = MAX(maximumX, bounds.right + 8 - viewport.width());
		maximumY = MAX(maximumY, bounds.bottom + 8 - viewport.height());
	}
	data.scrollPos.x = CLIP<int>(data.scrollPos.x, minimum.x, MIN(32767, maximumX));
	data.scrollPos.y = CLIP<int>(data.scrollPos.y, minimum.y, MIN(32767, maximumY));
}

void Gui::loadBorders(Graphics::MacWindow *target, MVWindowType type) {
	loadBorder(target, type, false);
	loadBorder(target, type, true);
}

void Gui::loadBorder(Graphics::MacWindow *target, MVWindowType type, bool active) {
	Common::SeekableReadStream *stream;

	uint32 activeFlag = (active ? Graphics::kWindowBorderActive : 0);
	bool canHaveTitle = false;
	bool canHaveScrollbar = false;

	if (type == MacVenture::kInvWindow || type == MacVenture::kZoomDoc || type == MacVenture::kDocument) {
		canHaveScrollbar = true;
	}

	if (type == MacVenture::kInvWindow || type == MacVenture::kZoomDoc || type == MacVenture::kDocument || type == MacVenture::kNoGrowDoc || type == MacVenture::kRDoc4) {
		canHaveTitle = true;
	}

	Graphics::BorderOffsets offsets = borderOffsets(type);
	stream = _engine->getBorderFile(type, active);

	if (stream) {
		target->loadBorder(*stream, activeFlag, offsets);
	}

	if (canHaveTitle) {
		if (stream) {
			stream->seek(0);
			target->loadBorder(*stream, activeFlag | Graphics::kWindowBorderTitle, offsets);
		}
	}

	if (canHaveScrollbar) {
		if (stream) {
			stream->seek(0);
			target->loadBorder(*stream, activeFlag | Graphics::kWindowBorderScrollbar, offsets);
		}
	}

	if (canHaveTitle && canHaveScrollbar) {
		if (stream) {
			stream->seek(0);
			target->loadBorder(*stream, activeFlag | Graphics::kWindowBorderTitle | Graphics::kWindowBorderScrollbar, offsets);
		}
	}
	delete stream;
}

void Gui::loadGraphics() {
	if (_graphics)
		delete _graphics;
	_graphics = new Container(_engine->getFilePath(kGraphicPathID));
}

bool Gui::loadDiploma() {
	// Dialog
	closeDialog();
	_dialog = new Dialog(this, _resourceManager, kDialogBoxDiplomaID);
	DialogElement *quitButton = _dialog->getElement("Quit");
	DialogElement *printButton = _dialog->getElement("Print");
	if (!_dialog->isValid() || !quitButton || !printButton) {
		warning("MacVenture: Invalid diploma dialog resources");
		closeDialog();
		return false;
	}
	quitButton->setAction(kDAQuit);
	printButton->setAction(kDAPrintDiploma);

	_diplomaName.clear();
	Common::SeekableReadStream *geometry = _resourceManager->getResource(MKTAG('G', 'N', 'R', 'L'), kDiplomaGeometryID);
	if (geometry) {
		_diplomaFontId = geometry->readUint16BE();
		_diplomaFontSize = geometry->readUint16BE();
		_diplomaNameBounds.top = geometry->readUint16BE();
		_diplomaNameBounds.left = geometry->readUint16BE();
		_diplomaNameBounds.bottom = geometry->readUint16BE();
		_diplomaNameBounds.right = geometry->readUint16BE();
		delete geometry;
	}

	// Image
	if (!_diplomaImage) {
		Common::Path diplomaFilePath = _engine->getDiplomaFileName();
		_wm._fontMan->loadFonts(diplomaFilePath);
		_resourceManager->open(diplomaFilePath);
		Common::SeekableReadStream *stream = _resourceManager->getResource(MKTAG('P', 'P', 'I', 'C'), 0);
		if (stream) {
			_diplomaImage = new ImageAsset(stream);
		} else {
			// Older certificates include a one-pixel frame around the window bounds.
			const Common::Rect bounds = getWindowData(kDiplomaWindow).bounds;
			stream = Common::MacResManager::openFileOrDataFork(diplomaFilePath);
			_diplomaImage = new ImageAsset(stream, bounds.width() + 2, bounds.height() + 2);
		}
		if (!_diplomaImage->getWidth() || !_diplomaImage->getHeight()) {
			delete _diplomaImage;
			_diplomaImage = nullptr;
			closeDialog();
			GUI::MessageDialog message(_("The certificate image could not be loaded."));
			message.runModal();
			return false;
		}
	}

	// Diploma Window
	closeAllWindows();
	_diplomaWindow = _wm.addWindow(false, false, false);
	Common::Rect bounds = getWindowData(kDiplomaWindow).bounds;
	BorderBounds bbs = borderBounds(findWindowData(kDiplomaWindow).type);
	// The certificate artwork supplies its own frame, outside the name field.
	_diplomaWindow->disableBorder();
	_diplomaWindow->resizeInner(_diplomaImage->getWidth(), _diplomaImage->getHeight());
	_diplomaWindow->move(bounds.left - bbs.leftOffset, bounds.top - bbs.topOffset);
	_diplomaWindow->setActive(true);
	_diplomaWindow->setCallback(diplomaWindowCallback, this);
	resetDiplomaCaret();
	return true;
}

void Gui::clearAssets() {
	Common::HashMap<ObjID, ImageAsset*>::const_iterator it = _assets.begin();
	for (; it != _assets.end(); it++) {
		delete it->_value;
	}
	_assets.clear();

	if (_diplomaImage) {
		delete _diplomaImage;
		_diplomaImage = nullptr;
	}
}

// Keep CE command dispatch and dynamic enablement while using game menu text.
static bool applyMenuResource(Graphics::MacMenu &menu, int index, const MenuResource &resource) {
	Graphics::MacMenuItem *top = menu.getMenuItem(index);
	if (!top || !top->submenu || resource.id != 128 + index)
		return false;
	Graphics::MacMenuSubMenu *submenu = top->submenu;
	if (resource.entries.size() != (index >= kMenuFont ? 0 : submenu->items.size()))
		return false;
	for (uint i = 0; i < resource.entries.size(); ++i) {
		const MenuResourceEntry &entry = resource.entries[i];
		const Graphics::MacMenuItem *item = submenu->items[i];
		const bool separator = item->text.empty() && item->unicodeText.empty();
		if (entry.icon || entry.mark || separator != (entry.title == Common::U32String("-")))
			return false;
	}
	if (index != kMenuAbout) {
		top->text = resource.title.encode(Common::kMacRoman);
		top->unicodeText.clear();
		top->unicode = false;
	}
	for (uint i = 0; i < resource.entries.size(); ++i) {
		const MenuResourceEntry &entry = resource.entries[i];
		Graphics::MacMenuItem *item = submenu->items[i];
		// Bitmap menu fonts address their Macintosh glyphs by byte value.
		item->text = entry.title == Common::U32String("-") ? Common::String() : entry.title.encode(Common::kMacRoman);
		item->unicodeText.clear();
		item->unicode = false;
		item->style = entry.style;
		item->shortcut = entry.shortcut;
		item->shortcutPos = -1;
	}
	return true;
}

bool Gui::loadMenus() {

	if (kLoadStaticMenus) {
		// We assume that, if there are static menus, we don't need dynamic ones
		_menu->addStaticMenus(menuSubItems);
		initializeFontMenus();
		if (_engine->isDejaVu() || _engine->isShadowgate() || _engine->isUninvited() || _engine->isDejaVu2()) {
			Graphics::MacMenuSubMenu *aboutMenu = _menu->getSubmenu(nullptr, kMenuAbout);
			if (!aboutMenu)
				aboutMenu = _menu->addSubMenu(nullptr, kMenuAbout);
			const char *title = _engine->isShadowgate() ? "About Shadowgate..." : _engine->isUninvited() ? "About Uninvited..."
																			  : _engine->isDejaVu2()     ? "About Deja Vu II..."
																										 : "About Deja Vu...";
			_menu->addMenuItem(aboutMenu, title, kMenuActionAbout, 0, 0, true);
			_menu->addMenuItem(aboutMenu, "", 0, 0, 0, false);
			_menu->calcDimensions();
		}
		for (int index = kMenuAbout; index <= kMenuFontSize; ++index) {
			Common::ScopedPtr<Common::SeekableReadStream> stream(_resourceManager->getResource(MKTAG('M', 'E', 'N', 'U'), 128 + index));
			if (!stream || stream->size() < 16 || stream->size() > 65536)
				continue;
			Common::Array<byte> data;
			data.resize(stream->size());
			MenuResource resource;
			if (stream->read(data.data(), data.size()) != data.size() || !decodeMenuResource(data, resource) || !applyMenuResource(*_menu, index, resource))
				warning("MacVenture: Unsupported menu resource %u; using default commands", 128 + index);
		}
		_menu->calcDimensions();
		return true;
	}

	Common::MacResIDArray resArray;
	Common::MacResIDArray::const_iterator iter;

	if ((resArray = _resourceManager->getResIDArray(MKTAG('M', 'E', 'N', 'U'))).size() == 0)
		return false;

	if (_engine->isDejaVu())
		_menu->addMenuItem(nullptr, "Abb", kMenuActionAbout, 0, 'A', true);

	for (iter = resArray.begin(); iter != resArray.end(); ++iter) {
		_menu->loadMenuResource(_resourceManager, *iter);
	}

	return true;
}

void Gui::initializeFontMenus() {
	Graphics::MacMenuSubMenu *fonts = _menu->getSubmenu(nullptr, kMenuFont);
	if (!fonts)
		fonts = _menu->addSubMenu(nullptr, kMenuFont);
	for (uint i = 0; i < ARRAYSIZE(consoleFonts); ++i)
		_menu->addMenuItem(fonts, consoleFonts[i].name, kMenuActionFontFirst + i);
	Graphics::MacMenuSubMenu *sizes = _menu->getSubmenu(nullptr, kMenuFontSize);
	if (!sizes)
		sizes = _menu->addSubMenu(nullptr, kMenuFontSize);
	for (uint size = 9; size <= 32; ++size)
		_menu->addMenuItem(sizes, size == 9 ? "9 point" : Common::String::format("%u", size), kMenuActionSizeFirst + size - 9);
	updateFontMenuChecks();
	_menu->calcDimensions();
}

void Gui::updateFontMenuChecks() {
	const int menus[] = {kMenuFont, kMenuFontSize};
	for (int index : menus) {
		Graphics::MacMenuSubMenu *submenu = _menu->getSubmenu(nullptr, index);
		if (!submenu)
			continue;
		for (auto *item : submenu->items) {
			const int choice = item->action - (index == kMenuFont ? kMenuActionFontFirst : kMenuActionSizeFirst);
			const bool checked = index == kMenuFont ? (choice >= 0 && uint(choice) < ARRAYSIZE(consoleFonts) && consoleFonts[choice].id == _consoleFont.getId()) : choice + 9 == _consoleFont.getSize();
			_menu->setCheckMark(item, checked);
		}
	}
}

uint Gui::setConsoleFont(uint16 font, uint16 size, uint firstRow) {
	if (!_outConsoleWindow || size < 9 || size > 32)
		return firstRow;
	const Common::U32String text(_consoleHistory, Common::kUtf8);
	Common::Array<uint32> starts;
	const bool mapped = _outConsoleWindow->getSourceLineStarts(text, starts);
	const uint32 anchor = mapped ? starts[MIN<uint>(firstRow, starts.size() - 1)] : 0;
	_consoleFont = Graphics::MacFont(font, size);
	_outConsoleWindow->setTextWindowFont(&_consoleFont);
	setConsoleText(_consoleHistory);
	const uint newRow = mapped ? getConsoleRowAtCharacter(anchor) : MIN<uint>(firstRow, getConsoleRowCount());
	ConfMan.setInt("macventure_text_font", font);
	ConfMan.setInt("macventure_text_size", size);
	ConfMan.flushToDisk();
	updateFontMenuChecks();
	markRedraw();
	return newRow;
}

bool Gui::loadWindows() {
	Common::MacResIDArray resArray;
	Common::SeekableReadStream *res;
	Common::MacResIDArray::const_iterator iter;

	_windowData = new Common::List<WindowData>();

	if ((resArray = _resourceManager->getResIDArray(MKTAG('W', 'I', 'N', 'D'))).size() == 0)
		return false;

	for (iter = resArray.begin(); iter != resArray.end(); ++iter) {
		res = _resourceManager->getResource(MKTAG('W', 'I', 'N', 'D'), *iter);
		WindowData data;
		uint16 top, left, bottom, right;
		top = res->readUint16BE();
		left = res->readUint16BE();
		bottom = res->readUint16BE();
		right = res->readUint16BE();
		data.type = (MVWindowType)res->readUint16BE();
		data.objRef = 0;
		data.bounds = Common::Rect(
			left,
			top,
			right,
			bottom
		);
		data.visible = res->readUint16BE();
		data.hasCloseBox = res->readUint16BE();
		data.refcon = (WindowReference)*iter;
		res->readUint32BE(); // Skip the true id. For some reason it's reading 0
		data.titleLength = res->readByte();
		if (data.titleLength) {
			char *newTitle = new char[data.titleLength + 1];
			res->read(newTitle, data.titleLength);
			newTitle[data.titleLength] = '\0';
			data.title = Common::String(newTitle);
			delete[] newTitle;
		}
		data.scrollPos = Common::Point(0, 0);

		debugC(1, kMVDebugGUI, "Window loaded: %s", data.title.c_str());

		_windowData->push_back(data);

		delete res;
	}

	return true;
}

bool Gui::loadControls() {
	Common::MacResIDArray resArray;
	Common::SeekableReadStream *res;
	Common::MacResIDArray::const_iterator iter;

	_controlData = new Common::Array<CommandButton>();
	_exitsData = new Common::Array<CommandButton>();

	if ((resArray = _resourceManager->getResIDArray(MKTAG('C', 'N', 'T', 'L'))).size() == 0)
		return false;

	uint32 id = kControlExitBox;
	for (iter = resArray.begin(); iter != resArray.end(); ++iter) {
		res = _resourceManager->getResource(MKTAG('C', 'N', 'T', 'L'), *iter);
		ControlData data;
		uint16 top, left, bottom, right;
		top = res->readUint16BE();
		left = res->readUint16BE();
		bottom = res->readUint16BE();
		right = res->readUint16BE();
		data.scrollValue = res->readUint16BE();
		data.visible = res->readByte();
		res->readByte(); // Unused
		data.scrollMax = res->readUint16BE();
		data.scrollMin = res->readUint16BE();
		data.cdef = res->readUint16BE();
		data.refcon = (ControlAction)res->readUint32BE();
		data.type = (ControlType)id; id++;
		data.titleLength = res->readByte();
		if (data.titleLength) {
			char *title = new char[data.titleLength + 1];
			res->read(title, data.titleLength);
			title[data.titleLength] = '\0';
			data.title = Common::String(title);
			delete[] title;
		}
		data.bounds = Common::Rect(left, top, right, bottom);
		_controlData->push_back(CommandButton(data, this));
		delete res;
	}

	return true;
}

void Gui::drawWindows() {
	if (_engine->getGameState() == kGameStateWinning) {
		drawDiplomaWindow();
	} else {
		drawCommandsWindow();
		drawMainGameWindow();
		drawSelfWindow();
		drawInventories();
		drawExitsWindow();
		drawConsoleWindow();
	}

}

void Gui::drawCommandsWindow() {
	Graphics::ManagedSurface *srf = _controlsWindow->getWindowSurface();
	if (_engine->needsClickToContinue()) {
		WindowData data = getWindowData(kCommandsWindow);
		srf->fillRect(Common::Rect(0, 0, srf->w, srf->h), kColorWhite);
		getCurrentFont().drawString(
			srf,
			_engine->getCommandsPausedString(),
			0,
			(srf->h - getCurrentFont().getFontHeight()) / 2 - 1,
			data.bounds.right - data.bounds.left,
			kColorBlack,
			Graphics::kTextAlignCenter);
	} else {
		srf->clear(kColorBlack);
		Common::Array<CommandButton>::const_iterator it = _controlData->begin();
		for (; it != _controlData->end(); ++it) {
			CommandButton button = *it;
			// Resource enumeration order is not the command's identity.
			if (button.getData().refcon != kNoCommand)
				button.draw(*srf);
		}
	}
}

void Gui::resetDiplomaCaret() {
	_diplomaCaretTime = g_system->getMillis();
	_diplomaCaretVisible = true;
}

void Gui::updateDiplomaCaret() {
	if (_engine->getGameState() != kGameStateWinning || !_diplomaWindow || _diplomaNameBounds.isEmpty())
		return;

	// Thirty-two Macintosh ticks, using the engine's nominal 60 Hz timebase.
	const uint32 interval = 32 * 1000 / 60;
	const uint32 periods = (g_system->getMillis() - _diplomaCaretTime) / interval;
	if (periods) {
		_diplomaCaretTime += periods * interval;
		if (periods & 1) {
			_diplomaCaretVisible = !_diplomaCaretVisible;
			markRedraw();
		}
	}
}

Common::Rect Gui::diplomaCaretBounds() {
	if (!_diplomaWindow || _diplomaNameBounds.isEmpty())
		return Common::Rect();

	const Graphics::Font *font = _wm._fontMan->getFont(Graphics::MacFont(_diplomaFontId, _diplomaFontSize));
	const int width = font->getStringWidth(_diplomaName);
	const int x = _diplomaNameBounds.left + (_diplomaNameBounds.width() - width) / 2 + width;
	Common::Rect caret(x, _diplomaNameBounds.top, x + 1, _diplomaNameBounds.top + font->getFontHeight());
	caret.clip(_diplomaNameBounds);
	caret.clip(Common::Rect(_diplomaWindow->getWindowSurface()->w, _diplomaWindow->getWindowSurface()->h));
	return caret;
}

void Gui::drawDiplomaWindow(bool drawCaret) {
	_diplomaWindow->setDirty(true);

	_diplomaImage->blitInto(
		_diplomaWindow->getWindowSurface(),
		0,
		0,
		kBlitDirect);

	if (!_diplomaNameBounds.isEmpty()) {
		const Graphics::Font *font = _wm._fontMan->getFont(Graphics::MacFont(_diplomaFontId, _diplomaFontSize));
		font->drawString(
			_diplomaWindow->getWindowSurface(),
			_diplomaName,
			_diplomaNameBounds.left,
			_diplomaNameBounds.top,
			_diplomaNameBounds.width(),
			kColorBlack,
			Graphics::kTextAlignCenter);
		if (drawCaret && _diplomaCaretVisible)
			_diplomaWindow->getWindowSurface()->fillRect(diplomaCaretBounds(), kColorBlack);
	}

	findWindow(kDiplomaWindow)->setDirty(true);
}

void Gui::drawMainGameWindow() {
	const WindowData &data = getWindowData(kMainGameWindow);
	ObjID objRef = data.objRef;

	_mainGameWindow->setDirty(true);

	if (data.objRef > 0 && data.objRef < 2000) {
		ensureAssetLoaded(objRef);

		_assets[objRef]->blitInto(
			_mainGameWindow->getWindowSurface(),
			0,
			0,
			kBlitDirect);
	}

	drawObjectsInWindow(data, _mainGameWindow->getWindowSurface());

	if (DebugMan.isDebugChannelEnabled(kMVDebugGUI)) {
		Graphics::MacWindow *win = findWindow(data.refcon);
		Common::Rect innerDims = win->getInnerDimensions();
		innerDims.translate(-innerDims.left, -innerDims.top);
		win->getWindowSurface()->frameRect(innerDims, kColorGreen);
	}

	findWindow(kMainGameWindow)->setDirty(true);
}

void Gui::drawSelfWindow() {
	Graphics::ManagedSurface *srf = _selfWindow->getWindowSurface();
	srf->fillRect(Common::Rect(0, 0, srf->w, srf->h), kColorWhite);
	drawObjectsInWindow(getWindowData(kSelfWindow), srf);
	findWindow(kSelfWindow)->setDirty(true);
}

void Gui::drawInventories() {

	Graphics::ManagedSurface *srf;
	for (auto &invWinData: _inventoryWindows) {
		Graphics::MacWindow *win = invWinData.win;
		WindowData data = getWindowData(invWinData.ref);

		srf = win->getWindowSurface();
		srf->clear(kColorGreen);
		srf->fillRect(srf->getBounds(), kColorWhite);
		drawObjectsInWindow(data, srf);

		if (data.refcon == _lassoWinRef && _lassoBeingDrawn) {
			Common::Rect lassoRect = calculateLassoRect(win);

			Graphics::MacPlotData plotData(srf, nullptr, &_wm.getBuiltinPatterns(), kPatternCheckers2, 0, 0, {1, 1}, kColorWhite, false);
			Graphics::Primitives &primitives = _wm.getDrawPrimitives();
			primitives.drawRect(lassoRect, kColorBlack, &plotData);
		}

		if (DebugMan.isDebugChannelEnabled(kMVDebugGUI)) {
			Common::Rect innerDims = win->getInnerDimensions();
			innerDims.translate(-innerDims.left, -innerDims.top);
			srf->frameRect(innerDims, kColorGreen);
		}

		invWinData.win->setDirty(true);
	}

}

void Gui::drawExitsWindow() {
	Graphics::ManagedSurface *srf = _exitsWindow->getWindowSurface();

	Common::Array<CommandButton>::const_iterator it = _exitsData->begin();
	for (; it != _exitsData->end(); ++it) {
		CommandButton button = *it;
		button.draw(*srf);
	}

	Graphics::BorderOffsets offsets = borderOffsets(MacVenture::kRDoc4);
	offsets.dark = _exitsWindow->_active;
	_exitsWindow->setBorderOffsets(offsets);

	findWindow(kExitsWindow)->setDirty(true);
}

void Gui::drawConsoleWindow() {

}

void Gui::drawObjectsInWindow(const WindowData &targetData, Graphics::ManagedSurface *surface) {
	BorderBounds border = borderBounds(targetData.type);
	Common::Point pos;
	ObjID child;
	BlitMode mode;

	if (targetData.children.size() == 0) {
		return;
	}

	Graphics::ManagedSurface composeSurface;
	createInnerSurface(&composeSurface, surface, border);
	assert(composeSurface.w <= surface->w &&
			composeSurface.h <= surface->h);
	// Raster operations must include the existing pixels beneath each sprite.
	composeSurface.blitFrom(*surface);

	for (uint i = 0; i < targetData.children.size(); i++) {
		child = targetData.children[i].obj;
		mode = (BlitMode)targetData.children[i].mode;
		pos = _engine->getObjPosition(child);
		pos -= targetData.scrollPos;
		ensureAssetLoaded(child);

		uint flag = 0;
		bool off = !_engine->isObjVisible(child);
		if (flag || !off || !_engine->isObjClickable(child)) {
			mode = kBlitBIC;
			if (off || flag) {
				mode = kBlitXOR;
			} else if (!off && _engine->isObjSelected(child)) {
				mode = kBlitOR;
			}
		}

		_assets[child]->blitInto(
			&composeSurface,
			pos.x,
			pos.y,
			mode);

		if (_engine->isObjVisible(child)) {
			if (_engine->isObjSelected(child) ||
				(_draggedObjects.size() && child == _draggedObjects[0].id)) {

				_assets[child]->blitInto(
					&composeSurface, pos.x, pos.y, kBlitOR);
			}
		}

		if (DebugMan.isDebugChannelEnabled(kMVDebugGUI)) {
			Common::Rect testBounds = _engine->getObjBounds(child);
			testBounds.translate(-targetData.scrollPos.x, -targetData.scrollPos.y);
			surface->frameRect(testBounds, kColorGreen);
		}
	}
	Common::Point composePosition = Common::Point(0, 0);
	surface->transBlitFrom(composeSurface, composePosition, kColorGreen);
}

void Gui::drawWindowTitle(WindowReference target, Graphics::ManagedSurface *surface) {
	// TODO: Implement when MacGui supports titles in windows with custom borders.
}

void Gui::drawDraggedObjects() {
	for (uint i = 0; i < _draggedObjects.size(); i++) {
		if (_draggedObjects[i].id != 0 &&
			_engine->isObjVisible(_draggedObjects[i].id) && _draggedObjects[i].hasMoved) {
			ensureAssetLoaded(_draggedObjects[i].id);
			ImageAsset *asset = _assets[_draggedObjects[i].id];

			// In case of overflow from the right/top
			int w = asset->getWidth() + MIN((int16)0, _draggedObjects[i].pos.x);
			int h = asset->getHeight() + MIN((int16)0, _draggedObjects[i].pos.y);

			// In case of overflow from the bottom/left
			if (_draggedObjects[i].pos.x > 0 && _draggedObjects[i].pos.x + w > _engine->getDesktopWidth()) {
				w = MAX(0, _engine->getDesktopWidth() - _draggedObjects[i].pos.x);
			}
			if (_draggedObjects[i].pos.y > 0 && _draggedObjects[i].pos.y + h > _engine->getDesktopHeight()) {
				h = MAX(0, _engine->getDesktopHeight() - _draggedObjects[i].pos.y);
			}

			if (w <= 0 || h <= 0) {
				continue;
			}

			Common::Point target = _draggedObjects[i].pos;
			if (target.x < 0) {
				target.x = 0;
			}
			if (target.y < 0) {
				target.y = 0;
			}

			_draggedSurfaces[i].create(w, h, _screen.format);
			_draggedSurfaces[i].blitFrom(
				_screen,
				Common::Rect(
					target.x,
					target.y,
					target.x + _draggedSurfaces[i].w,
					target.y + _draggedSurfaces[i].h),
				Common::Point(0, 0));
			asset->blitInto(&_draggedSurfaces[i], MIN((int16)0, _draggedObjects[i].pos.x), MIN((int16)0, _draggedObjects[i].pos.y), kBlitBIC);

			g_system->copyRectToScreen(
				_draggedSurfaces[i].getBasePtr(0, 0),
				_draggedSurfaces[i].pitch,
				target.x,
				target.y,
				_draggedSurfaces[i].w,
				_draggedSurfaces[i].h
			);
		}
	}

}

void Gui::drawDialog() {
	if (_dialog) {
		_dialog->draw();
	}
}

void Gui::drawTurnCounterOverlay() {
	if (!_engine->shouldShowDejaVuTurnCounter())
		return;

	const Graphics::Font &font = getCurrentFont();
	const Common::String text = Common::String::format("Turn: %d", _engine->getDejaVuTurnCount());
	const int padding = 3;
	const int badgeWidth = font.getStringWidth(text) + padding * 2;
	const int badgeHeight = font.getFontHeight() + padding * 2;
	const int desktopWidth = _engine->getDesktopWidth();
	const int desktopHeight = _engine->getDesktopHeight();
	int x = (desktopWidth - badgeWidth) / 2;
	int y = 0;

	if (_selfWindow && _exitsWindow) {
		const Common::Rect selfBounds = _selfWindow->getDimensions();
		const Common::Rect exitsBounds = _exitsWindow->getDimensions();
		const int columnLeft = MIN(selfBounds.left, exitsBounds.left);
		const int columnRight = MAX(selfBounds.right, exitsBounds.right);
		const int gapTop = selfBounds.bottom;
		const int gapBottom = exitsBounds.top;

		x = columnLeft + (columnRight - columnLeft - badgeWidth) / 2;
		y = gapTop + (gapBottom - gapTop - badgeHeight) / 2;
	}

	x = CLIP<int>(x, 0, MAX(0, desktopWidth - badgeWidth));
	y = CLIP<int>(y, 0, MAX(0, desktopHeight - badgeHeight));

	Graphics::ManagedSurface badge;
	badge.create(badgeWidth, badgeHeight, _screen.format);
	badge.fillRect(Common::Rect(badgeWidth, badgeHeight), kColorWhite);
	badge.frameRect(Common::Rect(badgeWidth, badgeHeight), kColorBlack);
	font.drawString(&badge, text, padding, padding, badgeWidth - padding * 2, kColorBlack);

	g_system->copyRectToScreen(badge.getPixels(), badge.pitch, x, y, badgeWidth, badgeHeight);
}

void Gui::updateWindow(WindowReference winID, bool containerOpen) {
	if (winID == kNoWindow) {
		return;
	}
	if (winID == kSelfWindow || containerOpen) {
		WindowData &data = findWindowData(winID);
		if (winID == kCommandsWindow) {
			Common::Array<CommandButton>::iterator it = _controlData->begin();
			for (; it != _controlData->end(); ++it) {
				it->unselect();
			}
		}
		Common::Array<DrawableObject> &children = data.children;
		for (uint i = 0; i < children.size(); i++) {
			uint flag = 0;
			ObjID child = children[i].obj;
			BlitMode mode = kBlitDirect;
			bool off = !_engine->isObjVisible(child);
			// CHECKME: Since flag = 0, this always evaluates to false
			if (flag || !off || !_engine->isObjClickable(child)) {
				mode = kBlitBIC;
				if (off || flag) {
					mode = kBlitXOR;
				} else if (!off && _engine->isObjSelected(child)) {
					mode = kBlitOR;
				}
				children[i] = DrawableObject(child, mode);
			} else {
				children[i] = DrawableObject(child, kBlitXOR);
			}
		}
		if (winID == kMainGameWindow) {
			drawMainGameWindow();
		} else {
			Graphics::ManagedSurface *surface = findWindow(winID)->getWindowSurface();
			surface->fillRect(Common::Rect(surface->w, surface->h), kColorGray80);
		}
		if (data.type == kZoomDoc && data.updateScroll) {
			warning("Unimplemented: update scroll");
		}
	}
}

void Gui::clearDraggedObjects() {
	_draggedObjects.clear();
	_draggedSurfaces.clear();
}

void Gui::cancelInteraction() {
	_closeBoxPressedWindow = _closeBoxReleasedWindow = kNoWindow;
	_closeBoxPressedObject = 0;
	_cursor->reset();
	clearDraggedObjects();
	_lassoBeingDrawn = false;
	_lassoWinRef = kNoWindow;
	_lassoStart = _lassoEnd = Common::Point();
	markRedraw();
}

void Gui::clearExits() {
	_exitsData->clear();
}

void Gui::unselectExits() {
	Common::Array<CommandButton>::const_iterator it = _exitsData->begin();
	for (; it != _exitsData->end(); ++it) {
		CommandButton button = *it;
		button.unselect();
	}
}

void Gui::updateExit(ObjID obj) {
	if (!_engine->isObjExit(obj)) {
		return;
	}

	int ctl = -1;
	int i = 0;
	Common::Array<CommandButton>::const_iterator it = _exitsData->begin();
	for (;it != _exitsData->end(); it++) {
		if ((ObjID)it->getData().refcon == obj)
			ctl = i;
		else
			i++;
	}

	if (ctl != -1)
		_exitsData->remove_at(ctl);

	if (!_engine->isHiddenExit(obj) &&
		_engine->getParent(obj) == _engine->getParent(1)) {
		ControlData data;
		data.titleLength = 0;
		data.refcon = (ControlAction)obj; // Objects can be exits (actions)
		Common::Point pos = _engine->getObjExitPosition(obj);
		//pos.x += border.leftOffset;
		//pos.y += border.topOffset;
		data.bounds = Common::Rect(pos.x, pos.y, pos.x + kExitButtonWidth, pos.y + kExitButtonHeight);
		data.visible = true;

		_exitsData->push_back(CommandButton(data, this));
	}
}

void Gui::resetExitBackgroundPattern() {
	if (!_exitsWindow)
		return;
	_exitsWindow->setBackgroundPattern(kPatternLightGray);
}

Common::String Gui::getConsoleText() const {
	return _consoleHistory;
}

void Gui::setConsoleText(const Common::String &text) {
	_consoleHistory = text;
	_outConsoleWindow->clearText();

	_outConsoleWindow->setEditable(true);
	_outConsoleWindow->appendText(Common::U32String(text, Common::kUtf8), &_consoleFont);
	_outConsoleWindow->setEditable(false);
	_outConsoleWindow->setSelectable(true);
}

uint Gui::appendConsoleText(const Common::U32String &text, bool startBlock) {
	if (text.empty())
		return 0;
	Common::U32String document(_consoleHistory, Common::kUtf8);
	Common::Array<uint32> starts;
	ConsoleTrim trim;
	int scroll = _outConsoleWindow->getScrollPosition();
	if (document.empty()) {
		starts.push_back(0);
	} else if (!_outConsoleWindow->getSourceLineStarts(document, starts)) {
		warning("MacVenture: Console layout cannot be mapped; retaining its existing prefix");
	}
	if (!starts.empty()) {
		if (!planConsoleTrim(document, text.size(), starts, getConsoleFirstVisibleRow(), trim))
			warning("MacVenture: Console has no bounded paragraph cut; retaining its existing prefix");
	}
	if (trim.characters) {
		scroll = MAX<int>(0, scroll - _outConsoleWindow->getLineY(trim.rows));
		document = document.substr(trim.characters);
	}
	if (startBlock)
		MacVenture::appendConsoleReturn(document);
	document += text;
	setConsoleText(document.encode(Common::kUtf8));
	_outConsoleWindow->restoreScrollPosition(scroll);
	return trim.rows;
}

bool Gui::appendConsoleReturn() {
	Common::U32String document(_consoleHistory, Common::kUtf8);
	if (!MacVenture::appendConsoleReturn(document))
		return false;
	const int scroll = _outConsoleWindow->getScrollPosition();
	setConsoleText(document.encode(Common::kUtf8));
	_outConsoleWindow->restoreScrollPosition(scroll);
	return true;
}

uint32 Gui::getConsoleCharacterCount() const {
	return Common::U32String(_consoleHistory, Common::kUtf8).size();
}

uint Gui::getConsoleRowAtCharacter(uint32 character) {
	const Common::U32String document(_consoleHistory, Common::kUtf8);
	Common::Array<uint32> starts;
	if (!_outConsoleWindow->getSourceLineStarts(document, starts)) {
		warning("MacVenture: Console layout cannot be mapped to a source anchor");
		return getConsoleFirstVisibleRow();
	}
	uint row = 0;
	while (row + 1 < starts.size() && starts[row + 1] <= character)
		++row;
	return MIN<uint>(row, getConsoleRowCount());
}

uint Gui::getConsoleFirstVisibleRow() {
	const int height = _outConsoleWindow->getLineHeight(0) + _outConsoleWindow->getLineSpacing();
	return height > 0 ? MAX<int>(0, _outConsoleWindow->getScrollPosition()) / height : 0;
}

void Gui::scrollConsoleToRow(uint row) {
	const uint rows = _outConsoleWindow->getRowCount();
	_outConsoleWindow->scrollTo(rows ? _outConsoleWindow->getLineY(MIN<uint>(row, rows - 1)) : 0);
}

uint Gui::getConsoleRowCount() {
	if (_consoleHistory.empty())
		return 0;
	const uint rows = _outConsoleWindow->getRowCount();
	return rows && _consoleHistory.lastChar() == '\n' ? rows - 1 : rows;
}

uint Gui::getConsoleVisibleRows() {
	int lineHeight = _outConsoleWindow->getLineHeight(0) + _outConsoleWindow->getLineSpacing();
	if (lineHeight <= 0) {
		return 1;
	}
	return MAX(1, _outConsoleWindow->getInnerDimensions().height() / lineHeight);
}

void Gui::setWaitCursor(bool wait) {
	_wm.replaceCursor(wait ? Graphics::kMacCursorWatch : Graphics::kMacCursorArrow);
	g_system->updateScreen();
}

void Gui::showPrebuiltDialog(PrebuiltDialogs type, const Common::String &title) {
	_cursor->reset();
	clearDraggedObjects();
	_lassoBeingDrawn = false;
	_lassoWinRef = kNoWindow;
	_lassoStart = _lassoEnd = Common::Point();
	closeDialog();
	if (type == kSpeakDialog || type == kLoseGameDialog) {
		Dialog *candidate = new Dialog(this, _resourceManager, type == kSpeakDialog ? 132 : 134, title);
		if (candidate->isValid()) {
			DialogElement *yes = candidate->getElement(type == kSpeakDialog ? "OK" : "Yes");
			DialogElement *no = candidate->getElement(type == kSpeakDialog ? "Cancel" : "No");
			DialogElement *load = type == kLoseGameDialog ? candidate->getElement("Yes, I'll use a saved game.") : nullptr;
			if (yes && no && (type == kSpeakDialog || load)) {
				yes->setAction(type == kSpeakDialog ? kDASubmit : kDANewGame);
				no->setAction(type == kSpeakDialog ? kDACloseDialog : kDAQuit);
				if (load)
					load->setAction(kDALoadGame);
				candidate->setKeyboardActions(type == kSpeakDialog ? kDASubmit : kDANewGame,
											  type == kSpeakDialog ? kDACloseDialog : kDANone);
				_dialog = candidate;
				markRedraw();
				return;
			}
		}
		delete candidate;
		warning("MacVenture: Cannot load the game dialog resources");
	}
	_dialog = new Dialog(this, type, title);
	markRedraw();
}

bool Gui::isDialogOpen() {
	return _dialog != nullptr || _aboutPlaying;
}

void Gui::setTextInput(const Common::String &str) {
	_engine->setTextInput(str);
}

void Gui::cancelTextInput() {
	_engine->cancelTextInput();
}

void Gui::closeDialog() {
	delete _dialog;
	_dialog = nullptr;
	markRedraw();
}

void Gui::getTextFromUser(Common::String &title) {
	showPrebuiltDialog(kSpeakDialog, title);
}

void Gui::loadGame() {
	if (g_engine->canLoadGameStateCurrently() && !_engine->scummVMSaveLoadDialog(false) &&
		_engine->getGameState() == kGameStateLosing)
		showPrebuiltDialog(kLoseGameDialog);
}

void Gui::saveGame() {
	if (_engine->canSaveGameStateCurrently())
		_engine->scummVMSaveLoadDialog(true);
}

static bool readMacResourceText(Common::SeekableReadStream &stream, byte length, Common::String &text) {
	if (stream.size() - stream.pos() < length)
		return false;
	char buffer[256];
	if (stream.read(buffer, length) != length)
		return false;
	text = Common::U32String(Common::String(buffer, length), Common::kMacRoman).encode();
	return true;
}

Dialog *Gui::createNewGameConfirmation() {
	Common::ScopedPtr<Common::SeekableReadStream> alert(_resourceManager->getResource(MKTAG('A', 'L', 'R', 'T'), 131));
	Common::ScopedPtr<Common::SeekableReadStream> strings(_resourceManager->getResource(MKTAG('S', 'T', 'R', '#'), 128));
	if (!alert || alert->size() < 10 || !strings || strings->size() < 2 || strings->readUint16BE() < 8)
		return nullptr;
	Common::String operation;
	for (uint index = 0; index < 8; ++index) {
		if (strings->pos() >= strings->size() || !readMacResourceText(*strings, strings->readByte(), operation))
			return nullptr;
	}
	const int top = alert->readSint16BE();
	const int left = alert->readSint16BE();
	const int bottom = alert->readSint16BE();
	const int right = alert->readSint16BE();
	const int width = right - left;
	const int height = bottom - top;
	if (width <= 0 || height <= 0 || width > _screen.w || height > _screen.h)
		return nullptr;
	Common::ScopedPtr<Common::SeekableReadStream> items(_resourceManager->getResource(MKTAG('D', 'I', 'T', 'L'), alert->readUint16BE()));
	if (!items || items->size() < 2)
		return nullptr;
	const uint count = items->readUint16BE() + 1;
	if (count != 4)
		return nullptr;
	Common::ScopedPtr<Dialog> dialog(new Dialog(this,
												Common::Point((_screen.w - width) / 2, CLIP(top, 0, _screen.h - height)), width, height));
	static const DialogAction actions[] = {kDAConfirmNewSave, kDAConfirmNewCancel, kDAConfirmNewDiscard};
	for (uint index = 0; index < count; ++index) {
		if (items->size() - items->pos() < 14)
			return nullptr;
		items->skip(4);
		const int itemTop = items->readSint16BE();
		const int itemLeft = items->readSint16BE();
		const int itemBottom = items->readSint16BE();
		const int itemRight = items->readSint16BE();
		const byte type = items->readByte();
		const byte length = items->readByte();
		Common::String text;
		if (itemLeft < 0 || itemTop < 0 || itemRight <= itemLeft || itemBottom <= itemTop ||
			itemRight > width || itemBottom > height || !readMacResourceText(*items, length, text))
			return nullptr;
		if (length & 1) {
			if (items->pos() >= items->size())
				return nullptr;
			items->skip(1);
		}
		const Common::Point position(itemLeft, itemTop);
		if (index < ARRAYSIZE(actions) && type == 4) {
			dialog->addButton(text, actions[index], position, itemRight - itemLeft, itemBottom - itemTop);
		} else if (index == 3 && (type & 0x7F) == 8) {
			const uint placeholder = text.find("^0");
			if (placeholder != Common::String::npos)
				text.replace(placeholder, 2, operation);
			dialog->addText(text, position, itemRight - itemLeft, itemBottom - itemTop);
		} else {
			return nullptr;
		}
	}
	if (items->err())
		return nullptr;
	dialog->setKeyboardActions(kDAConfirmNewSave, kDAConfirmNewCancel);
	return dialog.release();
}

void Gui::newGame() {
	if (_engine->getGameState() == kGameStateLosing || _engine->getGameState() == kGameStateWinning) {
		_engine->newGame();
		return;
	}
	if (!_engine->canSaveGameStateCurrently())
		return;
	if (!_engine->hasUnsavedChanges()) {
		_engine->newGame();
		return;
	}
	closeDialog();
	_dialog = createNewGameConfirmation();
	if (!_dialog)
		warning("MacVenture: Could not load the new-game confirmation resources");
}

void Gui::deferDialogAction(DialogAction action) {
	_pendingDialogAction = action;
}

void Gui::quitGame() {
	_engine->requestQuit();
}

void Gui::createInnerSurface(Graphics::ManagedSurface *innerSurface, Graphics::ManagedSurface *outerSurface, const BorderBounds &borders) {
	innerSurface->create(
		outerSurface->w,// - borders.leftOffset - borders.rightOffset,
		outerSurface->h,// - borders.topOffset - borders.bottomOffset,
		outerSurface->format);
}

void Gui::moveDraggedObjects(Common::Point target) {
	for (auto &obj: _draggedObjects) {
		ensureAssetLoaded(obj.id);
		obj.pos = target + obj.mouseOffset;

		// TODO FInd more elegant way of making pow2
		obj.hasMoved = (obj.startPos.sqrDist(obj.pos) >= (kDragThreshold * kDragThreshold));

		debugC(4, kMVDebugGUI, "Dragged obj position: (%d, %d), mouse offset: (%d, %d), hasMoved: %d, dist: %d, threshold: %d",
			obj.pos.x, obj.pos.y,
			obj.mouseOffset.x, obj.mouseOffset.y,
			obj.hasMoved,
			obj.startPos.sqrDist(obj.pos),
			kDragThreshold * kDragThreshold
		);
	}

}

WindowReference Gui::findWindowAtPoint(Common::Point point) {
	Common::List<WindowData>::iterator it;
	Graphics::MacWindow *win = _wm.findWindowAtPoint(point);
	if (win != nullptr) {
		for (it = _windowData->begin(); it != _windowData->end(); it++) {
			if (win == findWindow(it->refcon) && it->refcon != kDiplomaWindow) { //HACK, diploma should be considered
				if (win->getDimensions().contains(point)) {
					return it->refcon;
				}
			}
		}
	}
	return kNoWindow;
}

Common::Point Gui::getGlobalScrolledSurfacePosition(WindowReference reference) {
	const WindowData &data = getWindowData(reference);
	//BorderBounds border = borderBounds(data.type);
	Graphics::MacWindow *win = findWindow(reference);
	if (!win) {
		return Common::Point(0, 0);
	}
	return Common::Point(
		win->getInnerDimensions().left - data.scrollPos.x,
		win->getInnerDimensions().top - data.scrollPos.y);
}

WindowData &Gui::findWindowData(WindowReference reference) {
	assert(_windowData);

	Common::List<WindowData>::iterator iter = _windowData->begin();
	while (iter != _windowData->end() && iter->refcon != reference) {
		iter++;
	}

	if (iter != _windowData->end())
		return *iter;

	error("GUI: Could not locate the desired window data");
}

Graphics::MacWindow *Gui::findWindow(WindowReference reference) const {
	if (reference < 0x80 && reference >= kInventoryStart) { // It's an inventory window
		for (auto &invWindowData: _inventoryWindows) {
			if (reference == invWindowData.ref)
				return invWindowData.win;
		}
	}
	switch (reference) {
	case MacVenture::kNoWindow:
		return nullptr;
	case MacVenture::kCommandsWindow:
		return _controlsWindow;
	case MacVenture::kMainGameWindow:
		return _mainGameWindow;
	case MacVenture::kOutConsoleWindow:
		return _outConsoleWindow;
	case MacVenture::kSelfWindow:
		return _selfWindow;
	case MacVenture::kExitsWindow:
		return _exitsWindow;
	case MacVenture::kDiplomaWindow:
		return _diplomaWindow;
	default:
		return nullptr;
	}
	return nullptr;
}

void Gui::ensureInventoryOpen(WindowReference reference, ObjID id) {
	assert(reference < 0x80 && reference >= kInventoryStart);
	if (reference - kInventoryStart == (int)_inventoryWindows.size()) {
		createInventoryWindow(id);
	}
}

WindowReference Gui::getObjWindow(ObjID objID) {
	switch (objID) {
	case 0xfffc: return kExitsWindow;
	case 0xfffd: return kSelfWindow;
	case 0xfffe: return kOutConsoleWindow;
	case 0xffff: return kCommandsWindow;
	default: return findObjWindow(objID);
	}
}

WindowReference Gui::findObjWindow(ObjID objID) {
	// This is a bit of a HACK, we take advantage of the consecutive nature of references
	for (uint i = kCommandsWindow; i <= kDiplomaWindow; i++) {
		const WindowData &data = getWindowData((WindowReference)i);
		if (data.objRef == objID) {
			return data.refcon;
		}
	}

	for (auto &invWindowData : _inventoryWindows) {
		const WindowData &data = getWindowData(invWindowData.ref);
		if (data.objRef == objID) {
			return data.refcon;
		}
	}

	return kNoWindow;
}

void Gui::checkSelect(const WindowData &data, Common::Point pos, const Common::Point &clickPoint, WindowReference ref, bool shiftPressed, bool isDoubleClick) {
	ObjID child = 0;
	for (Common::Array<DrawableObject>::const_iterator it = data.children.begin(); it != data.children.end(); it++) {
		if (canBeSelected(it->obj, clickPoint, ref)) {
			child = it->obj;
		}
	}
	if (child != 0 || data.refcon == kMainGameWindow) {
		if (!isDoubleClick && !shiftPressed)
			selectDraggable(child, ref, pos);
		_engine->handleObjectSelect(child, ref, shiftPressed, isDoubleClick);
		bringToFront(ref);
	}
}

bool Gui::canBeSelected(ObjID obj, const Common::Point &clickPoint, WindowReference ref) {
	return (_engine->isObjClickable(obj) &&
			isPointInsideObject(clickPoint, obj));
}

bool Gui::isPointInsideObject(Common::Point point, ObjID obj) {
	ensureAssetLoaded(obj);
	Common::Rect bounds = _engine->getObjBounds(obj);
	if (!bounds.contains(point))
		return false;
	point -= Common::Point(bounds.left, bounds.top);
	return _assets[obj]->isPointInside(point);
}

void Gui::selectDraggable(ObjID child, WindowReference origin, Common::Point click) {
	if (child && _engine->isObjClickable(child) && !_draggedObjects.size()) {
		Common::Array<ObjID> selection = _engine->getSelectedObjects();
		bool childSelected = false;
		for (ObjID selected : selection) {
			if (selected == child)
				childSelected = true;
		}
		// A new hit starts its own drag; a background miss cannot drag the
		// previous selection, which may be the room's entire scene image.
		if (!childSelected) {
			selection.clear();
			selection.push_back(child);
		}

		for (ObjID selObj : selection) {
			if (_engine->isObjDraggable(selObj)) {
				DraggedObj obj;
				obj.hasMoved = false;
				obj.id = selObj;
				obj.startWin = origin;
				Common::Point localizedClick = click - getGlobalScrolledSurfacePosition(origin);
				obj.mouseOffset = _engine->getObjPosition(selObj) - localizedClick;
				obj.pos = click + obj.mouseOffset;
				obj.startPos = obj.pos;

				_draggedObjects.push_back(obj);
				_draggedSurfaces.push_back(Graphics::ManagedSurface());
			}
		}
		_engine->getSelectedObjects().clear();
	}
}

void Gui::handleDragRelease(bool shiftPressed, bool isDoubleClick) {
	if (_draggedObjects.size()) {
		for (auto &obj : _draggedObjects) {
			if (obj.id != 0) {
				WindowReference destinationWindow = findWindowAtPoint(obj.pos - obj.mouseOffset);
				if (destinationWindow == kNoWindow) {
					return;
				}
				if (obj.hasMoved) {
					const WindowData &destinationWindowData = getWindowData(destinationWindow);
					ObjID destObject = destinationWindowData.objRef;
					// Non-object windows have script-facing identifiers, also used
					// by getObjWindow(). Preserve them for game-script drop feedback.
					switch (destinationWindow) {
					case kCommandsWindow:
						destObject = 0xffff;
						break;
					case kOutConsoleWindow:
						destObject = 0xfffe;
						break;
					case kSelfWindow:
						destObject = 0xfffd;
						break;
					case kExitsWindow:
						destObject = 0xfffc;
						break;
					default:
						break;
					}
					Common::Point dropPosition = obj.pos - obj.startPos;
					dropPosition = localizeTravelledDistance(dropPosition, obj.startWin, destinationWindow);
					debugC(3, kMVDebugGUI, "Drop the object %d at obj %d, pos (%d, %d)", obj.id, destObject, dropPosition.x, dropPosition.y);

					_engine->handleObjectDrop(obj.id, dropPosition, destObject);
				}
				if (isDoubleClick)
					_engine->handleObjectSelect(obj.id, destinationWindow, shiftPressed, isDoubleClick);
				obj.id = 0;
				obj.hasMoved = false;
			}
		}
		clearDraggedObjects();
	} else {
		WindowReference destinationWindow = findWindowAtPoint(_cursor->getPos());
		if (destinationWindow == kNoWindow) {
			return;
		}
		if (isDoubleClick) {
			WindowData &data = findWindowData((WindowReference)destinationWindow);
			Graphics::MacWindow *win = findWindow(destinationWindow);
			// Border controls must never activate the window's game object.
			if (!win->getInnerDimensions().contains(_cursor->getPos()))
				return;

			ObjID child = 0;
			Common::Point clickPoint = calculateClickPoint(_cursor->getPos() + data.scrollPos, win->getInnerDimensions());

			for (Common::Array<DrawableObject>::const_iterator it = data.children.begin(); it != data.children.end(); it++) {
				if (canBeSelected(it->obj, clickPoint, destinationWindow)) {
					child = it->obj;
				}
			}

			_engine->handleObjectSelect(child, destinationWindow, shiftPressed, isDoubleClick);
		}
	}
}

Common::Rect Gui::calculateLassoRect(Graphics::MacWindow *win) {
	Common::Point topLeft(_lassoStart);
	Common::Point bottomRight(_lassoEnd);
	if (topLeft.x > bottomRight.x)
		SWAP(topLeft.x, bottomRight.x);
	if (topLeft.y > bottomRight.y)
		SWAP(topLeft.y, bottomRight.y);

	Common::Rect lassoRect(topLeft, bottomRight);

	const Common::Rect &innerDims = win->getInnerDimensions();
	const Common::Rect &outerDims = win->getDimensions();
	lassoRect.translate(outerDims.left - innerDims.left, outerDims.top - innerDims.top);

	return lassoRect;
}

Common::Point Gui::calculateClickPoint(Common::Point clickPos, Common::Rect windowBounds) {
	return clickPos - Common::Point(windowBounds.left, windowBounds.top);
}

Common::Point Gui::localizeTravelledDistance(Common::Point point, WindowReference origin, WindowReference target) {
	if (origin != target) {
		// ori.local to global
		point += getGlobalScrolledSurfacePosition(origin);
		if (findWindow(target)) {
			// dest.globalToLocal
			point -= getGlobalScrolledSurfacePosition(target);
		}
	}
	return point;
}

void Gui::removeInventoryWindow(WindowReference ref) {
	for (auto &invWinData: _inventoryWindows) {
		if (invWinData.ref == ref) {
			invWinData.win->setCallback(nullptr, nullptr);
			delete invWinData.callbackData;
			_inventoryWindows.erase(&invWinData);
			break;
		}
	}

	Common::List<WindowData>::iterator it;
	for (it = _windowData->begin(); it != _windowData->end(); it++) {
		if (it->refcon == ref) {
			_windowData->erase(it);
			break;
		}
	}

	Common::HashMap<ObjID, WindowReference>::iterator objIt;
	for (objIt = _objToInvRef.begin(); objIt != _objToInvRef.end(); ++objIt) {
		if (objIt->_value == ref) {
			_objToInvRef.erase(objIt);
			break;
		}
	}
}


/* HANDLERS */
void Gui::handleMenuAction(MenuAction action) {
	if (action >= kMenuActionFontFirst && action <= kMenuActionFontLast) {
		_engine->changeConsoleFont(consoleFonts[action - kMenuActionFontFirst].id, _consoleFont.getSize());
		return;
	}
	if (action >= kMenuActionSizeFirst && action <= kMenuActionSizeLast) {
		_engine->changeConsoleFont(_consoleFont.getId(), action - kMenuActionSizeFirst + 9);
		return;
	}
	// Font changes remain available while the interpreter waits for a page click.
	if (_engine->needsClickToContinue())
		return;
	switch (action)	{
	case MacVenture::kMenuActionAbout:
		showAbout();
		break;
	case MacVenture::kMenuActionNew:
		newGame();
		break;
	case MacVenture::kMenuActionOpen:
		loadGame();
		break;
	case MacVenture::kMenuActionSave:
		saveGame();
		break;
	case MacVenture::kMenuActionSaveAs:
		saveGame();
		break;
	case MacVenture::kMenuActionQuit:
		_engine->requestQuit();
		break;
	case MacVenture::kMenuActionUndo:
		warning("Unimplemented MacVenture Menu Action: Undo");
		break;
	case MacVenture::kMenuActionCut:
		warning("Unimplemented MacVenture Menu Action: Cut");
		break;
	case MacVenture::kMenuActionCopy:
		if (_activeWinRef == kOutConsoleWindow && !_outConsoleWindow->getSelection().empty())
			_wm.setTextInClipboard(_outConsoleWindow->getSelection(true, true));
		break;
	case MacVenture::kMenuActionPaste:
		warning("Unimplemented MacVenture Menu Action: Paste");
		break;
	case MacVenture::kMenuActionClear:
		warning("Unimplemented MacVenture Menu Action: Clear");
		break;
	case MacVenture::kMenuActionCleanUp:
		if (_activeWinRef >= kInventoryStart && _activeWinRef < kCommandsWindow && findWindow(_activeWinRef))
			_engine->cleanUp(_activeWinRef);
		break;
	case MacVenture::kMenuActionMessUp:
		if (_activeWinRef >= kInventoryStart && _activeWinRef < kCommandsWindow && findWindow(_activeWinRef))
			_engine->messUp(_activeWinRef);
		break;
	case MacVenture::kMenuActionCommand:
		warning("Unimplemented MacVenture Menu Action: GENERIC");
		break;
	default:
		break;
	}
}

/* CALLBACKS */

bool commandsWindowCallback(Graphics::WindowClick click, Common::Event &event, void *gui) {
	Gui *g = (Gui*)gui;
	return g->processCommandEvents(click, event);
}

bool mainGameWindowCallback(Graphics::WindowClick click, Common::Event &event, void *gui) {
	Gui *g = (Gui*)gui;
	return g->processMainGameEvents(click, event);
}

bool outConsoleWindowCallback(Graphics::WindowClick click, Common::Event &event, void *gui) {
	Gui *g = (Gui*)gui;
	return g->processOutConsoleEvents(click, event);
}

bool selfWindowCallback(Graphics::WindowClick click, Common::Event &event, void *gui) {
	Gui *g = (Gui*)gui;

	return g->processSelfEvents(click, event);
}

bool exitsWindowCallback(Graphics::WindowClick click, Common::Event &event, void *gui) {
	Gui *g = (Gui*)gui;

	return g->processExitsEvents(click, event);
}

bool diplomaWindowCallback(Graphics::WindowClick click, Common::Event &event, void *gui) {
	Gui *g = (Gui*)gui;

	return g->processDiplomaEvents(click, event);
}

bool inventoryWindowCallback(Graphics::WindowClick click, Common::Event &event, void *data) {
	InventoryCallbackStruct *g = (InventoryCallbackStruct *)data;

	return g->gui->processInventoryEvents(g->ref, click, event);
}

void menuCommandsCallback(int action, Common::String &text, void *data) {
	Gui *g = (Gui *)data;

	g->handleMenuAction((MenuAction)action);
}

bool Gui::invertWindowColors(WindowReference winID) {
	Graphics::MacWindow *window = findWindow(winID);
	if (!window || !invertMonochromePixels(*window->getWindowSurface(), kColorBlack, kColorWhite))
		return false;
	window->setDirty(true);
	return true;
}

bool Gui::tryCloseWindow(WindowReference winID, bool animate) {
	if (winID == kMainGameWindow) {
		// Room transitions reuse the main viewport and its managed surfaces.
		WindowData &data = findWindowData(winID);
		data.objRef = 0;
		data.children.clear();
		return true;
	}
	//WindowData data = findWindowData(winID);
	Graphics::MacWindow *win = findWindow(winID);
	if (win) {
		const Common::Rect closingBounds = win->getInnerDimensions();
		Common::Rect objectBounds;
		const ObjID object = getWindowData(winID).objRef;
		const bool showOutline = animate && objectScreenBounds(object, objectBounds);
		if (_activeWinRef == winID)
			_activeWinRef = kNoWindow;
		_wm.removeWindow(win);
		if (winID < 0x80)
			removeInventoryWindow(winID);
		markRedraw();
		if (showOutline) {
			draw();
			const Common::Point center((closingBounds.left + closingBounds.right) / 2, (closingBounds.top + closingBounds.bottom) / 2);
			animateOutline(center, closingBounds, false);
			animateOutline(center, objectBounds, true);
			if (_closeEffects != 0xffffffffu)
				++_closeEffects;
		}
	}
	return true;
}

bool Gui::tryCloseWindowRec(WindowReference ref, bool runControl) {
	WindowData data = findWindowData(ref);
	if (runControl) {
		// A close-box gesture is a normal game command, including its tick.
		// The object queue closes descendants after the container changes.
		_engine->unselectAll();
		_engine->selectControl(kClose);
		_engine->handleObjectSelect(data.objRef, ref, false, false);
		return true;
	}
	if (data.children.size()) {
		for (auto &child: data.children) {
			if (_objToInvRef.contains(child.obj)) { // child is inv window
				if (findWindow(_objToInvRef[child.obj]) == nullptr)
					continue;
				tryCloseWindowRec(_objToInvRef[child.obj], runControl);
			}
		}
	}

	return tryCloseWindow(ref);
}

bool Gui::objectScreenBounds(ObjID object, Common::Rect &bounds) {
	const WindowReference parent = _engine->findParentWindow(object);
	Graphics::MacWindow *window = findWindow(parent);
	if (!window || !window->isVisible())
		return false;
	bounds = _engine->getObjBounds(object);
	const Common::Point position = getGlobalScrolledSurfacePosition(parent);
	bounds.translate(position.x, position.y);
	return !bounds.isEmpty();
}

void Gui::animateObject(ObjID object) {
	Common::Rect bounds;
	if (!objectScreenBounds(object, bounds))
		return;
	markRedraw();
	draw();
	animateOutline(_cursor->getPos(), bounds, true);
	if (_snapEffects != 0xffffffffu)
		++_snapEffects;
}

void Gui::animateOutline(Common::Point origin, const Common::Rect &target, bool expanding) {
	Graphics::ManagedSurface background;
	background.copyFrom(_screen);
	_lastOutlineFrames.clear();
	for (uint step = 0; step < 10; ++step) {
		_screen.copyFrom(background);
		_lastOutlineFrames.push_back(outlineFrame(origin, target, expanding, step));
		const uint first = step >= 2 ? step - 2 : 0;
		for (uint trail = first; trail <= step; ++trail) {
			const Common::Rect &r = _lastOutlineFrames[trail];
			for (int y = MAX<int>(0, r.top); y < MIN<int>(_screen.h, r.bottom); ++y) {
				for (int x = MAX<int>(0, r.left); x < MIN<int>(_screen.w, r.right); ++x) {
					if ((y == r.top || y == r.bottom - 1 || x == r.left || x == r.right - 1) && !((x + y) & 1)) {
						byte &pixel = *(byte *)_screen.getBasePtr(x, y);
						pixel = _wm.inverter(pixel);
					}
				}
			}
		}
		g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, _screen.w, _screen.h);
		g_system->updateScreen();
		if (_outlineFrames != 0xffffffffu)
			++_outlineFrames;
	}
	_screen.copyFrom(background);
	g_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, _screen.w, _screen.h);
	g_system->updateScreen();
	markRedraw();
}

void Gui::captureSaveExtras(SaveExtras &state) {
	state.font = _consoleFont.getId();
	state.fontSize = _consoleFont.getSize();
	state.consoleScroll = MAX(0, _outConsoleWindow->getScrollPosition());
	state.activeReference = findWindow(_activeWinRef) ? _activeWinRef : kNoWindow;
	state.activeObject = state.activeReference ? getWindowData(_activeWinRef).objRef : 0;
	state.windows.clear();
	for (const auto *stackWindow : _wm.getWindowStack()) {
		for (const auto &data : *_windowData) {
			Graphics::MacWindow *window = findWindow(data.refcon);
			if (!window || window != stackWindow)
				continue;
			SavedWindowState saved;
			saved.reference = data.refcon;
			saved.object = data.objRef;
			saved.bounds = window->getDimensions();
			saved.scroll = data.scrollPos;
			saved.visible = window->isVisible();
			state.windows.push_back(saved);
			break;
		}
	}
}

bool Gui::hasPendingInteraction() const {
	if (!_draggedObjects.empty() || _lassoBeingDrawn || _closeBoxPressedWindow != kNoWindow)
		return true;
	if (_windowData) {
		for (const auto &data : *_windowData) {
			const Graphics::MacWindow *window = findWindow(data.refcon);
			if (window && window->hasPendingInteraction())
				return true;
		}
	}
	return false;
}

void Gui::restoreSaveExtras(const SaveExtras &state) {
	_engine->changeConsoleFont(state.font, state.fontSize);
	for (const auto &saved : state.windows) {
		WindowReference reference = (WindowReference)saved.reference;
		if (reference < kCommandsWindow) {
			reference = getObjWindow(saved.object);
		}
		Graphics::MacWindow *window = findWindow(reference);
		if (!window)
			continue;
		WindowData &data = findWindowData(reference);
		Common::Rect bounds = saved.bounds;
		if (reference == kOutConsoleWindow && data.type == kDocument) {
			Common::Rect legacyBounds = data.bounds;
			legacyBounds.right += 2 * Graphics::kBorderWidth;
			legacyBounds.bottom += 2 * Graphics::kBorderWidth;
			// Older snapshots used the missing-border fallback for this exact default layout.
			if (bounds == legacyBounds)
				bounds = window->getDimensions();
		}
		if (window->getDimensions().width() != bounds.width() || window->getDimensions().height() != bounds.height())
			window->setDimensions(bounds);
		else
			window->move(bounds.left, bounds.top);
		window->setVisible(saved.visible);
		data.scrollPos = saved.scroll;
		if (saved.visible)
			bringToFront(reference);
	}
	WindowReference active = (WindowReference)state.activeReference;
	if (active && active < kCommandsWindow)
		active = getObjWindow(state.activeObject);
	if (active && findWindow(active))
		bringToFront(active);
	_outConsoleWindow->restoreScrollPosition(state.consoleScroll);
	markRedraw();
}

void Gui::resetWindows() {
	_closeBoxPressedWindow = _closeBoxReleasedWindow = kNoWindow;
	_closeBoxPressedObject = 0;
	_cursor->reset();
	clearDraggedObjects();
	_lassoBeingDrawn = false;
	_lassoWinRef = kNoWindow;
	_lassoStart = _lassoEnd = Common::Point();
	while (!_inventoryWindows.empty())
		tryCloseWindow(_inventoryWindows.back().ref);
	// WORKAROUND: Set main game window data's objRef
	// to zero, instead of destroying the window and its data.
	WindowData &data = findWindowData(kMainGameWindow);
	data.objRef = 0;
	Common::ScopedPtr<Common::SeekableReadStream> strings(_resourceManager->getResource(MKTAG('S', 'T', 'R', '#'), 128));
	Common::String title;
	if (strings && strings->size() >= 3 && strings->readUint16BE() > 0 &&
		readMacResourceText(*strings, strings->readByte(), title))
		setWindowTitle(kOutConsoleWindow, title);
}

void Gui::closeAllWindows() {
	resetWindows();
	_mainGameWindow->setVisible(false);
	_exitsWindow->setVisible(false);
	_outConsoleWindow->setVisible(false);
	_selfWindow->setVisible(false);
	_controlsWindow->setVisible(false);
	if (_diplomaWindow)
		_diplomaWindow->setVisible(false);
}

void Gui::highlightExitButton(ObjID objID) {
	if (!_exitsData)
		return;

	Common::Array<CommandButton>::iterator it = _exitsData->begin();
	for (; it != _exitsData->end(); ++it) {
		if (it->getData().refcon == (int)objID)
			it->select();
		else
			it->unselect();
	}
	if (objID == _engine->getParent(1)) {
		_exitsWindow->setBackgroundPattern(kPatternDarkGray);
	} else {
		_exitsWindow->setBackgroundPattern(kPatternLightGray);
	}
}

Common::Point Gui::getObjMeasures(ObjID obj) {
	ensureAssetLoaded(obj);
	// Window drawing uses mask bounds; detached objects use image bounds.
	for (const auto &data : *_windowData) {
		for (const auto &child : data.children) {
			if (child.obj == obj)
				return _assets[obj]->getBoundsSize(true);
		}
	}
	return _assets[obj]->getBoundsSize(false);
}

bool Gui::processEvent(Common::Event &event) {
	bool processed = false;
	_closeBoxReleasedWindow = kNoWindow;
	if (event.type == Common::EVENT_LBUTTONDOWN) {
		_closeBoxPressedWindow = kNoWindow;
		_closeBoxPressedObject = 0;
	} else if (event.type == Common::EVENT_LBUTTONUP) {
		const WindowReference released = findWindowAtPoint(event.mouse);
		if (_closeBoxPressedWindow != kNoWindow && released == _closeBoxPressedWindow &&
			getWindowData(released).objRef == _closeBoxPressedObject)
			_closeBoxReleasedWindow = released;
		_closeBoxPressedWindow = kNoWindow;
		_closeBoxPressedObject = 0;
	}

	if (event.type != Common::EVENT_MOUSEMOVE)
		markRedraw();

	// The certificate has a button dialog but edits its name on the image.
	if (event.type == Common::EVENT_KEYDOWN && _engine->getGameState() == kGameStateWinning && _diplomaWindow && processDiplomaKey(event))
		return true;

	if (_dialog) {
		const bool handled = _dialog->processEvent(event);
		if (_pendingDialogAction != kDANone) {
			const DialogAction decision = _pendingDialogAction;
			const Common::String input = _dialog->getUserInput();
			_pendingDialogAction = kDANone;
			closeDialog();
			markRedraw();
			draw();
			switch (decision) {
			case kDASubmit:
				setTextInput(input);
				break;
			case kDACloseDialog:
				cancelTextInput();
				break;
			case kDASaveAs:
				saveGame();
				break;
			case kDALoadGame:
				loadGame();
				break;
			case kDANewGame:
				newGame();
				break;
			case kDAQuit:
				quitGame();
				break;
			case kDAConfirmNewDiscard:
				_engine->newGame();
				break;
			case kDAConfirmNewSave:
				if (_engine->scummVMSaveLoadDialog(true))
					_engine->newGame();
				break;
			default:
				break;
			}
			markRedraw();
			return true;
		}
		if (handled ||
			Common::isMouseEvent(event) ||
			event.type == Common::EVENT_KEYDOWN ||
			event.type == Common::EVENT_KEYUP) {
			return true;
		}
	}

	if (event.type == Common::EVENT_KEYDOWN &&
		!(event.kbd.flags & (Common::KBD_CTRL | Common::KBD_ALT | Common::KBD_SHIFT | Common::KBD_META))) {
		if (event.kbd.keycode == Common::KEYCODE_F5) {
			saveGame();
			return true;
		}
		if (event.kbd.keycode == Common::KEYCODE_F7) {
			loadGame();
			return true;
		}
	}

	bool objectDrop = false;
	if (event.type == Common::EVENT_LBUTTONUP) {
		for (const auto &object : _draggedObjects) {
			if (object.id && object.hasMoved)
				objectDrop = true;
		}
	}
	processed |= _cursor->processEvent(event);

	if (event.type == Common::EVENT_MOUSEMOVE) {
		if (_draggedObjects.size() && _draggedObjects[0].id != 0) {
			moveDraggedObjects(event.mouse);
			markRedraw();
		}
		if (_lassoBeingDrawn)
			markRedraw();
		processed = true;
	} else if (event.type == Common::EVENT_LBUTTONUP) {
		clearDraggedObjects();
		// The drop owns this release; destination controls must not also
		// interpret it as a click and replace the queued game command.
		if (objectDrop)
			return true;
	}

	processed |= _wm.processEvent(event);
	return (processed);
}

bool Gui::processCommandEvents(WindowClick click, Common::Event &event) {
	if (event.type == Common::EVENT_LBUTTONUP) {
		bringToFront(kOutConsoleWindow);

		if (_engine->needsClickToContinue()) {
			_engine->selectControl(kClickToContinue);
			return true;
		}
		BorderBounds bbs = borderBounds(findWindowData(kCommandsWindow).type);
		Common::Point position(
			event.mouse.x - bbs.leftOffset,
			event.mouse.y - bbs.topOffset
		);

		CommandButton data;
		if (!_controlData)
			return false;
		bool flag = false;
		Common::Array<CommandButton>::iterator it = _controlData->begin();
		for (; it != _controlData->end(); ++it) {
			if (it->isInsideBounds(position)) {
				it->select();
				data = *it;
				flag = true;
			} else {
				it->unselect();
			}
		}
		if (flag)
			_engine->selectControl(data.getData().refcon);
		_engine->refreshReady();
		_engine->preparedToRun();
	}
	return false;
}

bool MacVenture::Gui::processMainGameEvents(WindowClick click, Common::Event &event) {
	if (event.type == Common::EVENT_LBUTTONUP) {
		bringToFront(kMainGameWindow);
	}

	if (_engine->needsClickToContinue())
		return true;

	return false;
}

bool MacVenture::Gui::processOutConsoleEvents(WindowClick click, Common::Event &event) {
	if (event.type == Common::EVENT_LBUTTONUP) {
		bringToFront(kOutConsoleWindow);
		if (click == kBorderResizeButton) {
			_outConsoleWindow->setDimensions(_outConsoleWindow->getDimensions());
		}
	}

	if (_engine->needsClickToContinue())
		return true;

	if (click == kBorderScrollUp && event.type == Common::EVENT_LBUTTONDOWN) {
		_consoleText->scrollUp();
		return true;
	}
	if (click == kBorderScrollDown && event.type == Common::EVENT_LBUTTONDOWN) {
		_consoleText->scrollDown();
		return true;
	}

	return getWindowData(kOutConsoleWindow).visible;
}

bool MacVenture::Gui::processSelfEvents(WindowClick click, Common::Event &event) {
	if (_engine->needsClickToContinue())
		return true;

	if (event.type == Common::EVENT_LBUTTONUP)
		bringToFront(kSelfWindow);
	return true;
}

bool MacVenture::Gui::processExitsEvents(WindowClick click, Common::Event &event) {
	if (event.type == Common::EVENT_LBUTTONUP) {
		bringToFront(kExitsWindow);

		if (_engine->needsClickToContinue()) {
			return true;
		}

		BorderBounds bbs = borderBounds(findWindowData(kExitsWindow).type);
		Common::Point position(
			event.mouse.x - bbs.leftOffset,
			event.mouse.y - bbs.topOffset);

		CommandButton button;
		if (!_exitsData)
			return false;

		Common::Array<CommandButton>::iterator it = _exitsData->begin();
		for (; it != _exitsData->end(); ++it) {
			if (it->isInsideBounds(position)) {
				it->select();
				button = *it;
				_engine->handleObjectSelect(button.getData().refcon, kExitsWindow, false, false);
				return true;
			} else {
				it->unselect();
			}
		}

	}
	return getWindowData(kExitsWindow).visible;
}

bool MacVenture::Gui::processDiplomaEvents(WindowClick click, Common::Event &event) {
	if (event.type == Common::EVENT_LBUTTONUP) {
		bringToFront(kDiplomaWindow);
	}

	if (_engine->needsClickToContinue())
		return true;

	return getWindowData(kDiplomaWindow).visible;
}

void Gui::printDiploma() {
	if (!_diplomaWindow)
		return;

	Graphics::ManagedSurface diploma;
	// The editable field's insertion caret is never part of the certificate.
	drawDiplomaWindow(false);
	diploma.copyFrom(*_diplomaWindow->getWindowSurface());
	Common::MemoryWriteStreamDynamic pdf(DisposeAfterUse::YES);
	if (!writeCertificatePDF(pdf, diploma, kColorBlack, kColorWhite)) {
		GUI::MessageDialog dialog(_("The certificate image could not be exported."));
		dialog.runModal();
		markRedraw();
		return;
	}

	Common::SaveFileManager *manager = g_system->getSavefileManager();
	Common::String filename;
	for (uint index = 0; index < 100000; ++index) {
		Common::String candidate = Common::String::format("%s-certificate-%05u.pdf", ConfMan.getActiveDomainName().c_str(), index);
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
	if (saved) {
		GUI::MessageDialog dialog(Common::U32String::format(_("Certificate saved as %s in the save folder."), filename.c_str()));
		dialog.runModal();
	} else {
		GUI::MessageDialog dialog(_("Could not save the certificate PDF. Check that the save folder is writable."));
		dialog.runModal();
	}

	markRedraw();
}

bool Gui::processDiplomaKey(Common::Event &event) {
	if (_diplomaNameBounds.isEmpty() || (event.kbd.flags & (Common::KBD_CTRL | Common::KBD_ALT | Common::KBD_META)))
		return false;

	if (event.kbd.keycode == Common::KEYCODE_BACKSPACE) {
		if (_diplomaName.empty())
			return false;
		_diplomaName.deleteLastChar();
		resetDiplomaCaret();
		return true;
	}

	if (event.kbd.ascii < 0x20 || event.kbd.ascii == 0x7f)
		return false;

	const Common::U32String character(uint32(event.kbd.ascii));
	const Common::String encoded = character.encode(Common::kMacRoman);
	if (encoded.size() != 1 || Common::U32String(encoded, Common::kMacRoman) != character)
		return true;

	const Graphics::Font *font = _wm._fontMan->getFont(Graphics::MacFont(_diplomaFontId, _diplomaFontSize));
	Common::String candidate = _diplomaName + encoded;
	if (font->getStringWidth(candidate) > _diplomaNameBounds.width())
		return true;

	_diplomaName = candidate;
	resetDiplomaCaret();
	return true;
}

bool Gui::processInventoryEvents(WindowReference ref, WindowClick click, Common::Event &event) {
	if (click == kBorderCloseButton) {
		if (event.type == Common::EVENT_LBUTTONDOWN) {
			_closeBoxPressedWindow = ref;
			_closeBoxPressedObject = getWindowData(ref).objRef;
		} else if (event.type == Common::EVENT_LBUTTONUP && _closeBoxReleasedWindow == ref) {
			tryCloseWindowRec(ref, true);
			return true;
		}
		return true;
	}

	if (_engine->needsClickToContinue())
		return true;

	if (click == kBorderResizeButton)
		return true;

	if (event.type == Common::EVENT_LBUTTONDOWN) {
		bringToFront(ref);

		WindowData &data = findWindowData((WindowReference)ref);

		if (click == kBorderInner && !_draggedObjects.size()) {
			if (!(g_system->getEventManager()->getModifierState() & Common::KBD_SHIFT)) {
				_engine->unselectAll();
				_engine->getSelectedObjects().clear();
			}

			_lassoStart = event.mouse;
			_lassoEnd = _lassoStart;
			_lassoBeingDrawn = !_lassoBeingDrawn;
			_lassoWinRef = ref;
		} else {
			_lassoBeingDrawn = false;
			_lassoStart = _lassoEnd = {0, 0};
			_lassoWinRef = WindowReference(0);
		}

		if (click == kBorderScrollUp) {
			data.scrollPos.y = MAX(-32768, data.scrollPos.y - kScrollAmount);
		}
		if (click == kBorderScrollDown) {
			data.scrollPos.y = MIN(32767, data.scrollPos.y + kScrollAmount);
		}
		if (click == kBorderScrollLeft) {
			data.scrollPos.x = MAX(-32768, data.scrollPos.x - kScrollAmount);
		}
		if (click == kBorderScrollRight) {
			data.scrollPos.x = MIN(32767, data.scrollPos.x + kScrollAmount);
		}
		if (click == kBorderScrollUp || click == kBorderScrollDown || click == kBorderScrollLeft || click == kBorderScrollRight) {
			clampInventoryScroll(ref);
			markRedraw();
		}
	} else if (event.type == Common::EVENT_MOUSEMOVE) {
		if (_lassoBeingDrawn)
			_lassoEnd = event.mouse;
	} else if (event.type == Common::EVENT_LBUTTONUP) {
		if (_lassoBeingDrawn && !_draggedObjects.size()) {
			WindowData &data = findWindowData((WindowReference)ref);

			Common::Rect lassoArea = calculateLassoRect(findWindow(ref));
			lassoArea.translate(data.scrollPos.x, data.scrollPos.y);

			Common::Array<ObjID> &selectedObjects = _engine->getSelectedObjects();
			bool selectSelfWindow = true;

			for (auto &obj : data.children) {
				ObjID id = obj.obj;
				Common::Rect bounds = _engine->getObjBounds(id);
				if (lassoArea.intersects(bounds) || lassoArea.contains(bounds)) {
					_engine->selectObject(id);
					selectedObjects.push_back(id);
					selectSelfWindow = false;
				}
			}

			if (selectSelfWindow) {
				_engine->handleObjectSelect(1, kSelfWindow, false, false);
			}
		}

		_lassoBeingDrawn = false;
		_lassoStart = _lassoEnd = {0, 0};
	}
	return true;
}

bool Gui::isContentPoint(Common::Point point) {
	const WindowReference ref = findWindowAtPoint(point);
	// Commands, console selection and exit controls belong to their window
	// handlers and must not seed an object double-click gesture.
	const bool objectWindow = ref == kMainGameWindow || ref == kSelfWindow ||
							  (ref >= kInventoryStart && ref < kCommandsWindow);
	return objectWindow && findWindow(ref)->getInnerDimensions().contains(point);
}

uint64 Gui::contentTarget(Common::Point point) {
	const WindowReference ref = findWindowAtPoint(point);
	if (ref == kNoWindow)
		return 0;
	const WindowData &data = getWindowData(ref);
	const Common::Point click = calculateClickPoint(point + data.scrollPos, findWindow(ref)->getInnerDimensions());
	ObjID target = data.objRef;
	for (const auto &child : data.children) {
		if (canBeSelected(child.obj, click, ref))
			target = child.obj;
	}
	return (uint64(ref) << 32) | target;
}

void Gui::select(Common::Point cursorPosition, bool shiftPressed, bool isDoubleClick) {
	WindowReference ref = findWindowAtPoint(cursorPosition);
	if (ref == kNoWindow) {
		return;
	}
	if (_engine->needsClickToContinue())
		return;

	Graphics::MacWindow *win = findWindow(ref);

	Common::Rect innerDims = win->getInnerDimensions();
	if (!innerDims.contains(cursorPosition))
		return;

	WindowData &data = findWindowData((WindowReference)ref);

	Common::Point clickPoint = calculateClickPoint(cursorPosition + data.scrollPos, win->getInnerDimensions());
	checkSelect(data, cursorPosition, clickPoint, (WindowReference)ref, shiftPressed, isDoubleClick);
}

void Gui::handleSingleClick() {
	debugC(2, kMVDebugGUI, "Registered Single Click");
	// HACK THERE HAS TO BE A MORE ELEGANT WAY
	if (_dialog) {
		return;
	}
	handleDragRelease(false, false);
}

void Gui::handleDoubleClick() {
	debugC(2, kMVDebugGUI, "Registered Double Click");
	if (_dialog) {
		return;
	}
	handleDragRelease(false, true);
}

void Gui::ensureAssetLoaded(ObjID obj) {
	if (!_assets.contains(obj)) {
		_assets[obj] = new ImageAsset(obj, _graphics);
	}
}


} // End of namespace MacVenture
