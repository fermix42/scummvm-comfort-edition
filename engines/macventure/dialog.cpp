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

#include "common/system.h"

#include "macventure/dialog.h"

#include "common/formats/json.h"
#include "common/ptr.h"
#include "graphics/macgui/mactext.h"
#include "macventure/gui.h"

namespace MacVenture {

static bool hasDialogBytes(Common::SeekableReadStream &stream, uint32 count) {
	return stream.pos() >= 0 && uint64(stream.pos()) + count <= uint64(stream.size());
}

Dialog::Dialog(Gui *gui, Common::MacResManager *resourceManager, uint16 resID, const Common::String &substitution) : _gui(gui), _valid(false) {
	Common::ScopedPtr<Common::SeekableReadStream> resource(resourceManager->getResource(MKTAG('D', 'L', 'O', 'G'), resID));
	const bool alert = !resource;
	if (alert)
		resource.reset(resourceManager->getResource(MKTAG('A', 'L', 'R', 'T'), resID));
	if (!resource || !hasDialogBytes(*resource, alert ? 12 : 21))
		return;
	const int16 top = resource->readSint16BE();
	const int16 left = resource->readSint16BE();
	const int16 bottom = resource->readSint16BE();
	const int16 right = resource->readSint16BE();
	if (right <= left || bottom <= top || int(right) - left > 4096 || int(bottom) - top > 4096)
		return;
	_bounds = Common::Rect(left, top, right, bottom);
	_bounds.translate((int(gui->getDesktopWidth()) - kScreenWidth) / 2, 0);
	if (!alert)
		resource->skip(10);
	const uint16 itemList = resource->readUint16BE();
	resource.reset(resourceManager->getResource(MKTAG('D', 'I', 'T', 'L'), itemList));
	if (!resource || !hasDialogBytes(*resource, 2))
		return;
	const uint32 count = uint32(resource->readUint16BE()) + 1;
	if (count > 64)
		return;
	for (uint32 item = 0; item < count; ++item) {
		if (!hasDialogBytes(*resource, 14))
			return;
		resource->skip(4);
		const int16 itemTop = resource->readSint16BE();
		const int16 itemLeft = resource->readSint16BE();
		const int16 itemBottom = resource->readSint16BE();
		const int16 itemRight = resource->readSint16BE();
		const byte type = resource->readByte() & 0x7F;
		const byte length = resource->readByte();
		if (!hasDialogBytes(*resource, length + (length & 1)) || itemRight < itemLeft || itemBottom < itemTop)
			return;
		if (itemLeft < 0 || itemTop < 0 || itemRight > _bounds.width() || itemBottom > _bounds.height())
			return;
		Common::String text;
		for (uint i = 0; i < length; ++i)
			text += char(resource->readByte());
		if (length & 1)
			resource->skip(1);
		const uint placeholder = text.find("^0");
		if (placeholder != Common::String::npos)
			text.replace(placeholder, 2, substitution);
		const Common::Point position(itemLeft, itemTop);
		const uint width = itemRight - itemLeft;
		const uint height = itemBottom - itemTop;
		switch (type) {
		case 4:
			addButton(text, kDANone, position, width, height);
			break;
		case 8:
			addText(text, position, width, height);
			break;
		case 16:
			addTextInput(position, width, height);
			break;
		default:
			break;
		}
	}
	_valid = true;
}

Dialog::Dialog(Gui *gui, Common::Point pos, uint width, uint height) :
	_gui(gui), _bounds(Common::Rect(pos.x, pos.y, pos.x + width, pos.y + height)) {}

Dialog::Dialog(Gui *gui, PrebuiltDialogs prebuilt, const Common::String &title) {
	_gui = gui;
	const PrebuiltDialog &dialog = g_prebuiltDialogs[prebuilt];
	calculateBoundsFromPrebuilt(dialog.bounds);
	for (int i = 0; dialog.elements[i].type != kDEEnd; i++) {
		addPrebuiltElement(dialog.elements[i], title);
	}
	if (prebuilt == kSpeakDialog)
		setKeyboardActions(kDASubmit, kDACloseDialog);
}

Dialog::~Dialog() {
	for (Common::Array<DialogElement*>::iterator it = _elements.begin(); it != _elements.end(); it++) {
		delete *it;
	}
}

void Dialog::handleDialogAction(DialogElement *trigger, DialogAction action) {
	switch(action) {
	case kDACloseDialog:
	case kDASubmit:
		_gui->deferDialogAction(action);
		break;
	case kDASaveAs:
	case kDALoadGame:
	case kDANewGame:
	case kDAQuit:
		_gui->deferDialogAction(action);
		break;
	case kDAPrintDiploma:
		_gui->printDiploma();
		break;
	case kDAConfirmNewSave:
	case kDAConfirmNewDiscard:
	case kDAConfirmNewCancel:
		_gui->deferDialogAction(action);
		break;
	default:
		break;
	}
}

Graphics::MacWindowManager *Dialog::getMacWindowManager() const {
	return _gui->getMacWindowManager();
}

const Graphics::Font &Dialog::getFont() {
	return _gui->getCurrentFont();
}

bool Dialog::processEvent(Common::Event event) {
	if (event.type == Common::EVENT_KEYDOWN) {
		DialogAction action = kDANone;
		if (event.kbd.keycode == Common::KEYCODE_RETURN)
			action = _defaultAction;
		else if (event.kbd.keycode == Common::KEYCODE_ESCAPE)
			action = _cancelAction;
		if (action != kDANone) {
			handleDialogAction(nullptr, action);
			return true;
		}
	}
	for (Common::Array<DialogElement*>::iterator it = _elements.begin(); it != _elements.end(); it++) {
		if ((*it)->processEvent(this, event)) {
			return true;
		}
	}
	return false;
}

void Dialog::setKeyboardActions(DialogAction defaultAction, DialogAction cancelAction) {
	_defaultAction = defaultAction;
	_cancelAction = cancelAction;
}

Common::JSONValue *Dialog::diagnosticState() {
	using namespace Common;
	JSONObject state;
	state["x"] = new JSONValue((long long)_bounds.left);
	state["y"] = new JSONValue((long long)_bounds.top);
	state["width"] = new JSONValue((long long)_bounds.width());
	state["height"] = new JSONValue((long long)_bounds.height());
	state["default_action"] = new JSONValue((long long)_defaultAction);
	state["cancel_action"] = new JSONValue((long long)_cancelAction);
	JSONArray elements;
	for (auto *element : _elements) {
		if (elements.size() == 64)
			break;
		const Rect &bounds = element->getBounds();
		JSONObject item;
		item["action"] = new JSONValue((long long)element->getAction());
		item["text"] = new JSONValue(U32String(element->getText(), Common::kMacRoman).substr(0, 256).encode());
		item["x"] = new JSONValue((long long)(_bounds.left + bounds.left));
		item["y"] = new JSONValue((long long)(_bounds.top + bounds.top));
		item["width"] = new JSONValue((long long)bounds.width());
		item["height"] = new JSONValue((long long)bounds.height());
		elements.push_back(new JSONValue(item));
	}
	state["elements"] = new JSONValue(elements);
	state["elements_truncated"] = new JSONValue(_elements.size() > 64);
	return new JSONValue(state);
}

void Dialog::addButton(Common::String title, MacVenture::DialogAction action, Common::Point position, uint width, uint height) {
	_elements.push_back(new DialogButton(this, title, action, position, width, height));
}

void Dialog::addText(Common::String content, Common::Point position, int width, int height, Graphics::TextAlign alignment) {
	_elements.push_back(new DialogPlainText(this, content, position, width, height));
}

void Dialog::addTextInput(Common::Point position, int width, int height, Graphics::TextAlign alignment) {
	_elements.push_back(new DialogTextInput(this, _gui, position, width, height, alignment));
}

void Dialog::draw() {
	Graphics::ManagedSurface compose;
	// Compose the surface
	compose.create(_bounds.width(), _bounds.height());
	Common::Rect base(0, 0, _bounds.width(), _bounds.height());
	compose.fillRect(base, kColorWhite);
	compose.frameRect(base, kColorBlack);
	for (Common::Array<DialogElement*>::iterator it = _elements.begin(); it != _elements.end(); it++) {
		(*it)->draw(this, compose);
		if (_defaultAction != kDANone && (*it)->getAction() == _defaultAction) {
			Common::Rect outline = (*it)->getBounds();
			outline.grow(3);
			compose.frameRect(outline, kColorBlack);
		}
	}

	g_system->copyRectToScreen(compose.getPixels(), compose.pitch,
		_bounds.left, _bounds.top, _bounds.width(), _bounds.height());
	}

void Dialog::localize(Common::Point &point) {
	point.x -= _bounds.left;
	point.y -= _bounds.top;
}

void Dialog::setUserInput(Common::String content) {
	_userInput = content;
}

DialogElement *Dialog::getElement(Common::String elementID) {
	for (auto &el : _elements) {
		if (el->getText() == elementID) {
			return el;
		}
	}
	return nullptr;
}

void Dialog::addPrebuiltElement(const MacVenture::PrebuiltDialogElement &element, const Common::String &title) {
	Common::Point position(element.left, element.top);
	switch(element.type) {
	case kDEButton:
		addButton(element.title, element.action, position, element.width, element.height);
		break;
	case kDEPlainText:
		if (title.size())
			addText(title, position, element.width, element.height);
		else
			addText(element.title, position, element.width, element.height);
		break;
	case kDETextInput:
		addTextInput(position, element.width, element.height);
		break;
	default:
		break;
	}
}

// Dialog Element

DialogElement::DialogElement(Dialog *dialog, Common::String title, DialogAction action, Common::Point position, uint width, uint height, Graphics::TextAlign alignment) :
	_text(title), _action(action) {
	if (width == 0) {
		width = dialog->getFont().getStringWidth(title);
	}
	if (height == 0) {
		height = dialog->getFont().getFontHeight();
	}
	_bounds = Common::Rect(position.x, position.y, position.x + width, position.y + height);

	Graphics::MacWindowManager *wm = dialog->getMacWindowManager();
	_macText = new Graphics::MacText(Common::U32String(_text, Common::kMacRoman), wm, &dialog->getFont(), kColorBlack, kColorWhite, width, alignment);
}

bool DialogElement::processEvent(MacVenture::Dialog *dialog, Common::Event event) {
	return doProcessEvent(dialog, event);
}

DialogElement::~DialogElement() {
	delete _macText;
}

void DialogElement::draw(MacVenture::Dialog *dialog, Graphics::ManagedSurface &target) {
	doDraw(dialog, target);
}

const Common::String &DialogElement::getText() {
	return doGetText();
}

const Common::String &DialogElement::doGetText() {
	return _text;
}

// CONCRETE DIALOG ELEMENTS

DialogButton::DialogButton(Dialog *dialog, Common::String title, DialogAction action, Common::Point position, uint width, uint height):
	DialogElement(dialog, title, action, position, width, height, Graphics::kTextAlignCenter),
	_pressed(false), _mouseOverPressed(false) {}

bool DialogButton::doProcessEvent(MacVenture::Dialog *dialog, Common::Event event) {
	Common::Point mouse = event.mouse;
	dialog->localize(mouse);

	if (event.type == Common::EVENT_LBUTTONDOWN) {
		if (_bounds.contains(mouse)) {
			_pressed = true;
			_mouseOverPressed = true;
			return true;
		}
	} else if (event.type == Common::EVENT_MOUSEMOVE) {
		if (_pressed) {
			_mouseOverPressed = _bounds.contains(mouse);
		}
	} else if (event.type == Common::EVENT_LBUTTONUP) {
		if (_pressed) {
			_pressed = false;
			if (_bounds.contains(mouse)) {
				debugC(2, kMVDebugGUI, "Click! Button: %s", _text.c_str());
				dialog->handleDialogAction(this, _action);
			}
			return true;
		}
 	}
 	return false;
}

void DialogButton::doDraw(MacVenture::Dialog *dialog, Graphics::ManagedSurface &target) {
	bool invert = _pressed && _mouseOverPressed;

	target.fillRect(_bounds, invert ? kColorBlack : kColorWhite);
	target.frameRect(_bounds, kColorBlack);
	// Draw title
	dialog->getFont().drawString(
		&target, _text, _bounds.left, _bounds.top, _bounds.width(), invert ? kColorWhite : kColorBlack, Graphics::kTextAlignCenter);
}

DialogPlainText::DialogPlainText(Dialog *dialog, Common::String content, Common::Point position, int width, int height, Graphics::TextAlign alignment) :
	DialogElement(dialog, content, kDANone, position, width, height, alignment) { }

DialogPlainText::~DialogPlainText() {}

bool DialogPlainText::doProcessEvent(MacVenture::Dialog *dialog, Common::Event event) {
	return false;
}

void DialogPlainText::doDraw(MacVenture::Dialog *dialog, Graphics::ManagedSurface &target) {
	// Draw contents
	_macText->drawToPoint(&target, Common::Point(_bounds.left, _bounds.top));
}

DialogTextInput::DialogTextInput(Dialog *dialog, Gui *, Common::Point position, uint width, uint height, Graphics::TextAlign alignment) : DialogElement(dialog, "", kDANone, position, width, height, alignment),
																																		  _inputFont(Graphics::kMacFontSystem, 12), _selecting(false) {
	delete _macText;
	// DITL edit-text bounds describe the text viewport, not its frame.
	_macText = new Graphics::MacText(nullptr, _bounds.left, _bounds.top,
									 _bounds.width(), _bounds.height(), dialog->getMacWindowManager(), Common::U32String(),
									 &_inputFont, kColorBlack, kColorWhite, _bounds.width(), alignment);
	_macText->setAutoSelect(false);
	_macText->setEditable(true);
	_macText->setActive(true);
}

DialogTextInput::~DialogTextInput() {
	delete _macText;
	_macText = nullptr;
}

bool DialogTextInput::doProcessEvent(Dialog *dialog, Common::Event event) {
	if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_RETURN) {
		dialog->handleDialogAction(this, kDASubmit);
		return true;
	}
	if (Common::isMouseEvent(event)) {
		dialog->localize(event.mouse);
		if (event.type == Common::EVENT_LBUTTONDOWN) {
			if (!_bounds.contains(event.mouse))
				return false;
			_selecting = true;
		} else if (!_selecting && !_bounds.contains(event.mouse)) {
			return false;
		}
	}
	const bool handled = _macText->processEvent(event);
	if (event.type == Common::EVENT_LBUTTONUP)
		_selecting = false;
	if (handled) {
		_text = _macText->getPlainText().encode(Common::kMacRoman);
		dialog->setUserInput(_text);
	}
	return handled;
}

void DialogTextInput::doDraw(Dialog *, Graphics::ManagedSurface &target) {
	Common::Rect frame(_bounds);
	frame.grow(3);
	target.fillRect(frame, kColorWhite);
	target.frameRect(frame, kColorBlack);
	_macText->draw(&target, true);
}

void Dialog::calculateBoundsFromPrebuilt(const PrebuiltDialogBounds &bounds) {
	_bounds = Common::Rect(
		bounds.left,
		bounds.top,
		bounds.right,
		bounds.bottom);
}

} // End of namespace MacVenture
