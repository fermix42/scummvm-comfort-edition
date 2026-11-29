/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "sci/graphics/macgui.h"

#include "common/system.h"
#include "engines/ce_test_cli.h"
#include "graphics/paletteman.h"
#include "graphics/macgui/macwindowmanager.h"
#include "graphics/primitives.h"
#include "sci/sci.h"
#include "sci/event.h"
#include "sci/graphics/helpers.h"
#include "sci/graphics/menu.h"
#include "sci/graphics/screen.h"
#include "sci/graphics/drivers/gfxdriver.h"

namespace Sci {

bool MacSci0Gui::applies() {
	const SciGameId game = g_sci->getGameId();
	return g_sci->getPlatform() == Common::kPlatformMacintosh &&
		   (game == GID_HOYLE1 || game == GID_HOYLE2 || game == GID_SQ3);
}

MacSci0Gui *getMacSci0Gui() {
	return g_sci && g_sci->_gfxScreen ? g_sci->_gfxScreen->gfxDriver()->macGui() : nullptr;
}

MacSci0Gui::MacSci0Gui(const Graphics::PixelFormat &format, bool monochrome)
	: _wm(nullptr), _window(nullptr), _menu(nullptr), _monochrome(monochrome), _trackingWindow(false), _command(0) {
	using namespace Graphics;
	memset(_palette, 0, sizeof(_palette));
	if (format.isCLUT8())
		g_system->getPaletteManager()->grabPalette(_palette, 0, 256);
	_presentation.create(kWidth, kHeight, format);
	_wm = new MacWindowManager(kWMModeNoDesktop | kWMModeNoCursorOverride | kWMModalMenuMode |
								   kWMModeForceMacBorder | kWMModeForceMacFonts | kWMModeNoSystemRedraw,
							   nullptr, Common::EN_ANY, format);
	_wm->setScreen(&_presentation);
	_wm->setEngine(g_sci);
	_window = _wm->addWindow(false, false, false);
	_window->setBorderType(0);
	_window->setInnerDimensions(Common::Rect(16, 40, 496, 340));
	_window->setTitle("Sierra");
	_window->setCloseable(false); // SCI handles Close/Quit, never destroy the game surface.
	_wm->setActiveWindow(_window->getId());
	_menu = _wm->addMenu();
	_menu->setCommandsCallback(&menuCallback, this);
	setPalette(nullptr, 0, 0);
}

MacSci0Gui::~MacSci0Gui() {
	_menu->closeMenu();
	delete _wm;
}

void MacSci0Gui::setPalette(const byte *colors, uint start, uint count) {
	if (colors && start < 16) {
		count = MIN<uint>(count, 16 - start);
		memcpy(_palette + 3 * start, colors, 3 * count);
	}
	// Reserve UI colors outside the game's 16-entry palette, including distinct
	// transparency keys required by the shared Macintosh border compositor.
	static const byte ui[] = {0, 0, 0, 128, 128, 128, 136, 136, 136, 238, 238, 238,
							  255, 255, 255, 0, 255, 0, 0, 254, 0};
	memcpy(_palette + 48, ui, sizeof(ui));
	if (_monochrome)
		for (uint i = 17; i < 20; ++i)
			memset(_palette + 3 * i, 255, 3);
	_wm->passPalette(_palette, 23);
	// Explicit UI indices avoid matching the transparent border keys to game colors.
	_wm->_colorBlack = _presentation.format.isCLUT8() ? 16 : _presentation.format.RGBToColor(0, 0, 0);
	_wm->_colorWhite = _presentation.format.isCLUT8() ? 20 : _presentation.format.RGBToColor(255, 255, 255);
	_wm->_colorGreen = _presentation.format.isCLUT8() ? 21 : 0;
	_wm->_colorGreen2 = _presentation.format.isCLUT8() ? 22 : 0;
	if (_presentation.format.isCLUT8())
		g_system->getPaletteManager()->setPalette(_palette, 0, 23);
}

Common::Point MacSci0Gui::contentOrigin() const {
	return Common::Point(_window->getInnerDimensions().left, _window->getInnerDimensions().top);
}

Common::Point MacSci0Gui::mouseToContent(Common::Point pos) const {
	pos -= contentOrigin();
	pos.x = CLIP<int>(pos.x, 0, 479);
	pos.y = CLIP<int>(pos.y, 0, 299);
	return pos;
}

void MacSci0Gui::copyRect(const byte *pixels, int pitch, int x, int y, int w, int h) {
	if (w <= 0 || h <= 0)
		return;
	assert(x >= 0 && y >= 0 && x + w <= 480 && y + h <= 300);
	_window->getWindowSurface()->copyRectToSurface(pixels, pitch, x, y, w, h);
	_window->setContentDirty(true);
	draw();
}

void MacSci0Gui::draw() {
	_presentation.clear(_wm->_colorWhite);
	_window->draw(&_presentation, true);
	if (!_status.empty()) {
		const Common::Point origin = contentOrigin();
		const Common::Rect status(origin.x, origin.y, origin.x + 480, origin.y + 15);
		_presentation.fillRect(status, _wm->_colorWhite);
		const Graphics::Font *font = _wm->_fontMan->getFont(Graphics::MacFont(Graphics::kMacFontSystem, 12));
		font->drawString(&_presentation, _status, status.left, status.top, status.width(), _wm->_colorBlack);
	}
	auto drawDecoration = [&](const Decoration &decoration) {
		if (!decoration.decorate)
			return;
		Common::Rect rect = decoration.rect;
		const Common::Point origin = contentOrigin();
		rect.translate(origin.x, origin.y);
		if (!Common::Rect(kWidth, kHeight).contains(rect))
			return;
		// Preserve VM content and hit rectangles; replace the generic border.
		_presentation.frameRect(rect, _wm->_colorWhite);
		Graphics::MacPlotData plot(&_presentation, nullptr, &_wm->getPatterns(), Graphics::kPatternSolid, 0, 0, Common::Point(1, 1), _wm->_colorWhite);
		_wm->getDrawPrimitives().drawRoundRect(rect, decoration.button ? 5 : 7, _wm->_colorBlack, false, &plot);
		if (decoration.button && decoration.selected) {
			rect.grow(3);
			_wm->getDrawPrimitives().drawRoundRect(rect, 8, _wm->_colorBlack, false, &plot);
		}
		if (!decoration.button && !decoration.title.empty()) {
			Common::Rect title = rect;
			title.bottom = title.top + 15;
			title.grow(-1);
			_presentation.fillRect(title, _wm->_colorBlack);
			const Graphics::Font *font = _wm->_fontMan->getFont(Graphics::MacFont(Graphics::kMacFontSystem, 12));
			if (font->getStringWidth(decoration.title) > title.width())
				font = _wm->_fontMan->getFont(Graphics::MacFont(Graphics::kMacFontSystem, 9));
			font->drawString(&_presentation, decoration.title, title.left, title.top, title.width(), _wm->_colorWhite, Graphics::kTextAlignCenter);
		}
	};
	// SCI has already composited script windows into the game surface. Apply
	// each window's native decorations in stacking order, retaining foreground
	// content over background decorations, including script-drawn/user windows.
	// Otherwise an inventory frame/button is painted over its item description.
	for (uint i = 0; i < _decorations.size(); ++i) {
		const Decoration &window = _decorations[i];
		if (window.button)
			continue;
		drawDecoration(window);
		for (const auto &control : _decorations)
			if (control.button && control.port == window.port)
				drawDecoration(control);
		for (uint j = i + 1; j < _decorations.size(); ++j) {
			const Decoration &above = _decorations[j];
			if (above.button || !above.opaque)
				continue;
			Common::Rect rect = above.rect;
			rect.clip(Common::Rect(480, 300));
			if (rect.isEmpty())
				continue;
			const Graphics::ManagedSurface *content = _window->getWindowSurface();
			const Common::Point origin = contentOrigin();
			_presentation.copyRectToSurface(content->getBasePtr(rect.left, rect.top), content->pitch,
											rect.left + origin.x, rect.top + origin.y, rect.width(), rect.height());
		}
	}
	_menu->draw(&_presentation, true);
	g_system->copyRectToScreen(_presentation.getPixels(), _presentation.pitch, 0, 0, kWidth, kHeight);
}

void MacSci0Gui::syncMenus(const GfxMenu &menus) {
	Common::String signature;
	for (auto menu : menus.getMenus())
		signature += Common::String::format("%u:%s\n", menu->id, menu->text.c_str());
	for (auto item : menus.getTestCLIItems())
		signature += Common::String::format("%u:%u:%u:%u:%u:%u:%s\n", item->menuId, item->id,
											item->keyPress, item->keyModifier, item->enabled, item->separatorLine, item->text.c_str());
	if (signature == _menuSignature)
		return;
	if (_menu->hasAllFocus()) {
		_needMenuSync = true;
		return;
	}
	_menuSignature = signature;
	_needMenuSync = false;
	// Rebuild only when the VM changes the menu model, never during tracking.
	_menu->closeMenu();
	_wm->removeMenu();
	_menu = _wm->addMenu();
	_menu->setCommandsCallback(&menuCallback, this);
	_editMenu = 0;
	for (auto menu : menus.getMenus()) {
		Common::String title = menu->text;
		title.trim();
		if (title.contains('\x01'))
			title = _wm->_fontMan->hasBuiltInFonts() ? "\xa9" : "\xf0";
		_menu->addMenuItem(nullptr, title);
		if (title.equalsIgnoreCase("Edit"))
			_editMenu = menu->id;
		Graphics::MacMenuSubMenu *sub = _menu->addSubMenu(nullptr);
		for (auto item : menus.getTestCLIItems()) {
			if (item->menuId != menu->id)
				continue;
			Common::String text = item->text;
			text.trim();
			if (item->separatorLine)
				text.clear();
			// Printable Control accelerators in SCI's script model are the
			// Macintosh Command accelerators. Retain their command IDs.
			const char shortcut = item->keyModifier == kSciKeyModCtrl && item->keyPress >= 32 && item->keyPress < 127 ? item->keyPress : 0;
			_menu->addMenuItem(sub, text, (item->menuId << 8) | item->id, 0, shortcut,
							   item->enabled && !item->separatorLine && !text.equalsIgnoreCase("Close"));
		}
	}
	_menu->calcDimensions();
	setEditState(_editPort, _editText, _editSelection, _editPaste, _editUndo);
	draw();
}

void MacSci0Gui::menuCallback(int command, Common::String &text, void *data) {
	MacSci0Gui *gui = static_cast<MacSci0Gui *>(data);
	if ((command >> 8) == gui->_editMenu)
		gui->_editCommand = text;
	else
		gui->_command = command;
}

void MacSci0Gui::setEditState(uint16 port, bool text, bool selection, bool paste, bool undo) {
	_editPort = port;
	if (!port)
		_selectingText = false;
	_editText = text;
	_editSelection = selection;
	_editPaste = paste;
	_editUndo = undo;
	const bool modal = hasModalWindow();
	for (int i = 0; i < _menu->numberOfMenus(); ++i)
		_menu->getMenuItem(i)->enabled = !modal || (port && i == _editMenu - 1);
	if (!_editMenu || _editMenu > _menu->numberOfMenus())
		return;
	Graphics::MacMenuItem *menu = _menu->getMenuItem(_editMenu - 1);
	if (!menu->submenu)
		return;
	for (auto item : menu->submenu->items) {
		if (item->text.equalsIgnoreCase("Undo"))
			item->enabled = port && undo;
		else if (item->text.equalsIgnoreCase("Paste"))
			item->enabled = port && paste;
		else if (item->text.equalsIgnoreCase("Select All"))
			item->enabled = port && text;
		else if (!item->text.empty())
			item->enabled = port && selection;
	}
}

bool MacSci0Gui::hasModalWindow() const {
	for (const auto &decoration : _decorations)
		if (!decoration.button && decoration.port >= PORTS_FIRSTSCRIPTWINDOWID)
			return true;
	return false;
}

Common::String MacSci0Gui::takeEditCommand() {
	Common::String command = _editCommand;
	_editCommand.clear();
	return command;
}

void MacSci0Gui::setEditText(const Common::String &text) {
	if (CETestCLI::active())
		_editTextValue = text.substr(0, 256);
}

static Common::Rect macDialogRect(const Common::Rect &rect) {
	return Common::Rect(rect.left * 3 / 2, rect.top * 3 / 2, rect.right * 3 / 2, rect.bottom * 3 / 2);
}

void MacSci0Gui::setEditBounds(const Common::Rect &rect) {
	_editBounds = macDialogRect(rect);
}

void MacSci0Gui::setDialog(uint16 id, const Common::Rect &rect, const Common::String &title, bool decorate, bool opaque) {
	removeDialog(id);
	_decorations.push_back(Decoration{id, macDialogRect(rect), title, false, false, decorate, opaque});
	setEditState(_editPort, _editText, _editSelection, _editPaste, _editUndo);
	draw();
}

void MacSci0Gui::setButton(uint16 port, const Common::Rect &rect, bool selected) {
	const Common::Rect physical = macDialogRect(rect);
	for (auto &decoration : _decorations) {
		if (decoration.button && decoration.port == port && decoration.rect == physical) {
			decoration.selected = selected;
			draw();
			return;
		}
	}
	if (_decorations.size() < 256)
		_decorations.push_back(Decoration{port, physical, Common::String(), true, selected, true, false});
	draw();
}

void MacSci0Gui::removeDialog(uint16 id) {
	if (_editPort == id)
		setEditState(0, false, false, _editPaste, false);
	for (uint i = _decorations.size(); i > 0; --i)
		if (_decorations[i - 1].port == id)
			_decorations.remove_at(i - 1);
	setEditState(_editPort, _editText, _editSelection, _editPaste, _editUndo);
}

void MacSci0Gui::clearDialogs() {
	// Keep the permanent picture window as the base decoration layer. It is
	// not a modal script window, and survives SCI restore/restart with its port.
	for (uint i = _decorations.size(); i > 0; --i)
		if (_decorations[i - 1].button || _decorations[i - 1].port >= PORTS_FIRSTSCRIPTWINDOWID)
			_decorations.remove_at(i - 1);
	setEditState(0, false, false, _editPaste, false);
	_editCommand.clear();
}

uint16 MacSci0Gui::takeCommand() {
	const uint16 command = _command;
	_command = 0;
	return command;
}

bool MacSci0Gui::processEvent(Common::Event &event) {
	if (_editPort && (event.type == Common::EVENT_MOUSEMOVE || event.type == Common::EVENT_LBUTTONDOWN || event.type == Common::EVENT_LBUTTONUP)) {
		const Common::Point point = mouseToContent(event.mouse);
		if ((event.type == Common::EVENT_LBUTTONDOWN && _editBounds.contains(point)) || _selectingText) {
			_editMouseOffset = (point.x - _editBounds.left) * 2 / 3;
			_editCommand = event.type == Common::EVENT_LBUTTONDOWN ? "caret-position" : "selection-position";
			_selectingText = event.type != Common::EVENT_LBUTTONUP;
			return true;
		}
	}
	if (keyboardMenu(event)) {
		draw();
		return true;
	}
	// MacMenu implements tracking, shortcuts and disabled-item handling.
	if (_menu->processEvent(event)) {
		if (_needMenuSync && !_menu->hasAllFocus() && g_sci->_gfxMenu)
			syncMenus(*g_sci->_gfxMenu);
		draw();
		return true;
	}
	if (event.type == Common::EVENT_KEYDOWN && (event.kbd.flags & Common::KBD_META))
		return true; // Disabled Macintosh commands must not become typed text.
	if (event.type == Common::EVENT_MOUSEMOVE || event.type == Common::EVENT_LBUTTONDOWN || event.type == Common::EVENT_LBUTTONUP) {
		if (_trackingWindow || !_window->getInnerDimensions().contains(event.mouse)) {
			for (const auto &decoration : _decorations)
				if (!decoration.button && decoration.port >= PORTS_FIRSTSCRIPTWINDOWID)
					return true;
			if (event.type == Common::EVENT_LBUTTONDOWN)
				_trackingWindow = true;
			Common::Event local = event;
			_window->processEvent(local);
			const Common::Rect outer = _window->getDimensions();
			_window->move(CLIP<int>(outer.left, 0, kWidth - outer.width()),
						  CLIP<int>(outer.top, 20, kHeight - outer.height()));
			if (event.type == Common::EVENT_LBUTTONUP)
				_trackingWindow = false;
			draw();
			return true;
		}
	}
	return false;
}

bool MacSci0Gui::keyboardMenu(Common::Event &event) {
	if (event.type != Common::EVENT_KEYDOWN || !_menu->numberOfMenus())
		return false;
	const Common::KeyCode key = event.kbd.keycode;
	if (key == Common::KEYCODE_ESCAPE) {
		if (_menu->hasAllFocus()) {
			_menu->closeMenu();
			_keyboardMenu = _keyboardItem = -1;
			return true;
		}
		for (const auto &decoration : _decorations)
			if (!decoration.button && decoration.port >= PORTS_FIRSTSCRIPTWINDOWID)
				return false;
		_keyboardMenu = 0;
		_keyboardItem = -1;
		_menu->mouseClick((_menu->getMenuItem(0)->bbox.left + _menu->getMenuItem(0)->bbox.right) / 2, 8);
	} else if (!_menu->hasAllFocus()) {
		return false;
	} else if (key == Common::KEYCODE_LEFT || key == Common::KEYCODE_RIGHT) {
		_keyboardMenu = (_keyboardMenu + (key == Common::KEYCODE_RIGHT ? 1 : _menu->numberOfMenus() - 1)) % _menu->numberOfMenus();
		_keyboardItem = -1;
	} else if (key != Common::KEYCODE_UP && key != Common::KEYCODE_DOWN && key != Common::KEYCODE_RETURN) {
		return false;
	}
	if (_keyboardMenu < 0)
		_keyboardMenu = 0;
	Graphics::MacMenuItem *menu = _menu->getMenuItem(_keyboardMenu);
	Common::Event move;
	move.type = Common::EVENT_MOUSEMOVE;
	move.mouse = Common::Point((menu->bbox.left + menu->bbox.right) / 2, 8);
	_menu->processEvent(move);
	if (!menu->submenu || menu->submenu->items.empty())
		return true;
	const int count = menu->submenu->items.size();
	if (key != Common::KEYCODE_RETURN || _keyboardItem < 0) {
		for (int i = 0; i < count; ++i) {
			_keyboardItem = (_keyboardItem + (key == Common::KEYCODE_UP ? count - 1 : 1)) % count;
			const auto item = menu->submenu->items[_keyboardItem];
			if (item->enabled && !item->text.empty())
				break;
		}
	}
	move.mouse.y = menu->submenu->bbox.top + 1 + _keyboardItem * _menu->getDropdownItemHeight() + _menu->getDropdownItemHeight() / 2;
	_menu->processEvent(move);
	if (key == Common::KEYCODE_RETURN) {
		move.type = Common::EVENT_LBUTTONUP;
		_menu->processEvent(move);
		_keyboardMenu = _keyboardItem = -1;
	}
	return true;
}

Common::JSONValue *MacSci0Gui::testCLIState() const {
	Common::JSONObject state;
	const Common::Point origin = contentOrigin();
	state["content_x"] = new Common::JSONValue((long long)origin.x);
	state["content_y"] = new Common::JSONValue((long long)origin.y);
	state["width"] = new Common::JSONValue((long long)kWidth);
	state["height"] = new Common::JSONValue((long long)kHeight);
	state["menu_item_height"] = new Common::JSONValue((long long)_menu->getDropdownItemHeight());
	Common::JSONArray menus;
	for (int i = 0; i < _menu->numberOfMenus(); ++i) {
		const Graphics::MacMenuItem *item = _menu->getMenuItem(i);
		Common::JSONObject entry;
		entry["title"] = new Common::JSONValue(item->text);
		entry["enabled"] = new Common::JSONValue(item->enabled);
		entry["left"] = new Common::JSONValue((long long)item->bbox.left);
		entry["right"] = new Common::JSONValue((long long)item->bbox.right);
		Common::JSONArray children;
		if (item->submenu) {
			for (auto child : item->submenu->items) {
				Common::JSONObject childState;
				childState["text"] = new Common::JSONValue(child->text);
				childState["enabled"] = new Common::JSONValue(child->enabled);
				childState["command"] = new Common::JSONValue((long long)child->action);
				childState["shortcut"] = new Common::JSONValue((long long)child->shortcut);
				children.push_back(new Common::JSONValue(childState));
			}
		}
		entry["items"] = new Common::JSONValue(children);
		menus.push_back(new Common::JSONValue(entry));
	}
	state["menus"] = new Common::JSONValue(menus);
	state["edit_active"] = new Common::JSONValue(_editPort != 0);
	state["edit_text"] = new Common::JSONValue(_editPort ? _editTextValue : Common::String());
	state["edit_left"] = new Common::JSONValue((long long)_editBounds.left);
	state["edit_top"] = new Common::JSONValue((long long)_editBounds.top);
	state["edit_right"] = new Common::JSONValue((long long)_editBounds.right);
	state["edit_bottom"] = new Common::JSONValue((long long)_editBounds.bottom);
	state["edit_selection"] = new Common::JSONValue(_editSelection);
	state["edit_can_undo"] = new Common::JSONValue(_editUndo);
	return new Common::JSONValue(state);
}

} // namespace Sci
