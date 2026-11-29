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

#include "agi/agi.h"
#include "agi/graphics.h"
#include "agi/inv.h"
#include "agi/text.h"
#include "agi/keyboard.h"
#include "agi/systemui.h"

namespace Agi {

InventoryMgr::InventoryMgr(AgiEngine *agi, GfxMgr *gfx, TextMgr *text, SystemUI *systemUI) {
	_vm = agi;
	_gfx = gfx;
	_text = text;
	_systemUI = systemUI;

	_activeItemNr = -1;
}

InventoryMgr::~InventoryMgr() {
}

void InventoryMgr::getPlayerInventory() {
	AgiGame game = _vm->_game;
	int16 selectedInventoryItem = _vm->getVar(VM_VAR_SELECTED_INVENTORY_ITEM);
	const bool st10 = _vm->isKQ2AtariST10();
	int16 curRow = st10 ? 7 : 2;
	int16 curColumn = st10 ? 0 : 1;

	_array.clear();
	_activeItemNr = 0;

	for (uint16 objectNr = 0; objectNr < game.numObjects; objectNr++) {
		if (_vm->objectGetLocation(objectNr) == (_vm->getVersion() < 0x2000 ? EGO_OWNED_V1 : EGO_OWNED)) {
			// item is in the possession of ego, so add it to our internal list
			if (objectNr == selectedInventoryItem) {
				// it's the currently selected inventory item, remember that
				_activeItemNr = _array.size();
			}

			InventoryEntry inventoryEntry;

			inventoryEntry.objectNr = objectNr;
			inventoryEntry.name = _vm->objectName(objectNr);
			inventoryEntry.row = curRow;
			inventoryEntry.column = curColumn;
			if (st10) {
				// Original inventory has fixed columns0/20, without right alignment.
			} else if (!_vm->isLanguageRTL()) {
				if (inventoryEntry.column > 1) {
					// right side, adjust column accordingly
					inventoryEntry.column -= Common::strnlen(inventoryEntry.name, FONT_COLUMN_CHARACTERS);
				}
			} else {
				// mirror the sides
				if (inventoryEntry.column == 1) {
					// right side, adjust column accordingly
					inventoryEntry.column = FONT_COLUMN_CHARACTERS - 1 - Common::strnlen(inventoryEntry.name, FONT_COLUMN_CHARACTERS);
				} else {
					// left side, adjust column accordingly
					inventoryEntry.column = 1;
				}
			}
			_array.push_back(inventoryEntry);

			// go to next position
			if (curColumn == (st10 ? 0 : 1)) {
				// current position is left side, go to right side
				curColumn = st10 ? 20 : 39;
			} else {
				// current position is right side, so go to left side again and new row
				curColumn = st10 ? 0 : 1;
				curRow++;
			}
		}
	}

	_empty = _array.empty();
	if (_empty) {
		// empty inventory
		InventoryEntry inventoryEntry;

		inventoryEntry.objectNr = 0;
		inventoryEntry.name = _systemUI->getInventoryTextNothing();
		inventoryEntry.row = st10 ? 7 : 2;
		inventoryEntry.column = st10 ? 16 : 19 - (strlen(inventoryEntry.name) / 2);
		_array.push_back(inventoryEntry);
	}
}

void InventoryMgr::drawAll() {
	int16 inventoryCount = _array.size();
	if (_vm->isKQ2AtariST10()) {
		_text->charAttrib_Set(9, 0);
		_text->charPos_Set(0, 12);
		_text->displayText(Common::String::format("Your score is %u", _vm->getVar(VM_VAR_SCORE)).c_str());
		_text->charPos_Set(1, 10);
		_text->displayText(Common::String::format("out of a possible %u", _vm->getVar(VM_VAR_MAX_SCORE)).c_str());
		_text->charPos_Set(5, 11);
		_text->displayText("You are carrying:");
#ifdef USE_TTS
		_vm->sayText(Common::String::format("Your score is %u out of a possible %u. You are carrying:",
											_vm->getVar(VM_VAR_SCORE), _vm->getVar(VM_VAR_MAX_SCORE))
						 .c_str(),
					 Common::TextToSpeechManager::INTERRUPT, false);
#endif
		for (int16 item = 0; item < inventoryCount; ++item)
			drawItem(item);
		return;
	}

	_text->charPos_Set(0, 11);
	_text->displayText(_systemUI->getInventoryTextYouAreCarrying());
#ifdef USE_TTS
	_vm->sayText(_systemUI->getInventoryTextYouAreCarrying(), Common::TextToSpeechManager::INTERRUPT, false);
#endif

	for (int16 inventoryNr = 0; inventoryNr < inventoryCount; inventoryNr++) {
		drawItem(inventoryNr);
	}
}

void InventoryMgr::drawItem(int16 itemNr) {
	if (_vm->isKQ2AtariST10()) {
		if (_array[itemNr].row >= 24)
			return; // Safe clipping of overfull synthetic inventories.
		_text->charAttrib_Set(9, 0);
#ifdef USE_TTS
		_vm->sayText(_array[itemNr].name, Common::TextToSpeechManager::QUEUE, false);
#endif
	} else if (itemNr == _activeItemNr) {
		_text->charAttrib_Set(15, 0);

#ifdef USE_TTS
		if (_vm->_queueNextText) {
			_vm->sayText(_array[itemNr].name, Common::TextToSpeechManager::QUEUE, false);
			_vm->_queueNextText = false;
		} else {
			_vm->sayText(_array[itemNr].name, Common::TextToSpeechManager::INTERRUPT, false);
		}
#endif
	} else {
		_text->charAttrib_Set(0, 15);

#ifdef USE_TTS
		if (_activeItemNr == -1) {
			_vm->sayText(_array[itemNr].name, Common::TextToSpeechManager::QUEUE, false);
		}
#endif
	}

	_text->charPos_Set(_array[itemNr].row, _array[itemNr].column);
	// original interpreter used printf here
	// this doesn't really make sense, because for length calculation it's using strlen without printf
	// which means right-aligned inventory items on the right side would not be displayed properly
	// in case printf-formatting was actually used
	// I have to assume that no game uses this, because behavior in original interpreter would have been buggy.
	_text->displayText(_array[itemNr].name);
}

void InventoryMgr::show() {
	bool selectItems = false;

	// figure out current inventory of the player
	getPlayerInventory();

	const bool st10 = _vm->isKQ2AtariST10();
	if (!st10 && _vm->getFlag(VM_FLAG_STATUS_SELECTS_ITEMS)) {
		selectItems = true;
	} else {
		_activeItemNr = -1; // so that none is shown as active
	}

#ifdef USE_TTS
	_vm->_queueNextText = true;
#endif
	drawAll();

	_text->charAttrib_Set(st10 ? 9 : 0, st10 ? 0 : 15);
	if (selectItems) {
		_text->charPos_Set(24, 2);
		_text->displayText(_systemUI->getInventoryTextSelectItems());
#ifdef USE_TTS
		_vm->sayText(_systemUI->getInventoryTextSelectItems());
#endif
	} else {
		_text->charPos_Set(24, 4);
		_text->displayText(st10 ? "Press TAB to return to the game" : _systemUI->getInventoryTextReturnToGame());
#ifdef USE_TTS
		_vm->sayText(st10 ? "Press TAB to return to the game" : _systemUI->getInventoryTextReturnToGame());
#endif
	}

	if (selectItems || st10) {
		_vm->cycleInnerLoopActive(CYCLE_INNERLOOP_INVENTORY);

		do {
			_vm->processAGIEvents();
		} while (_vm->cycleInnerLoopIsActive() && !(_vm->shouldQuit() || _vm->_restartGame));

		if (st10) {
			// Original status only displays inventory; it does not select an item.
		} else if (_activeItemNr >= 0) {
			// pass selected object number
			_vm->setVar(VM_VAR_SELECTED_INVENTORY_ITEM, _array[_activeItemNr].objectNr);
		} else {
			// nothing was selected
			_vm->setVar(VM_VAR_SELECTED_INVENTORY_ITEM, 0xff);
		}
#ifdef USE_TTS
		_vm->stopTextToSpeech();
#endif

	} else {
		// no selection is supposed to be possible, just wait for key and exit
		_vm->waitAnyKey();
	}
}

void InventoryMgr::keyPress(uint16 newKey) {
	if (_vm->isKQ2AtariST10()) {
		if (newKey == 9)
			_vm->cycleInnerLoopInactive();
		return;
	}
	switch (newKey) {
	case AGI_KEY_ENTER: {
		_vm->cycleInnerLoopInactive(); // exit show-loop
		break;
	}

	case AGI_KEY_ESCAPE: {
		_vm->cycleInnerLoopInactive(); // exit show-loop
		_activeItemNr = -1; // no item selected
		break;
	}

	case AGI_KEY_UP:
		changeActiveItem(-2);
		break;
	case AGI_KEY_DOWN:
		changeActiveItem(+2);
		break;
	case AGI_KEY_LEFT:
		if (!_vm->isLanguageRTL())
			changeActiveItem(-1);
		else
			changeActiveItem(+1);
		break;
	case AGI_KEY_RIGHT:
		if (!_vm->isLanguageRTL())
			changeActiveItem(+1);
		else
			changeActiveItem(-1);
		break;

	default:
		break;
	}
}

Common::JSONValue *InventoryMgr::testCLIState() const {
	Common::JSONObject state;
	Common::JSONArray entries;
	for (const InventoryEntry &item : _array) {
		Common::JSONObject entry;
		entry["object"] = new Common::JSONValue((long long)item.objectNr);
		entry["name"] = new Common::JSONValue(Common::String(item.name));
		entry["row"] = new Common::JSONValue((long long)item.row);
		entry["column"] = new Common::JSONValue((long long)item.column);
		entries.push_back(new Common::JSONValue(entry));
	}
	state["entries"] = new Common::JSONValue(entries);
	state["owned_count"] = new Common::JSONValue((long long)(_empty ? 0 : _array.size()));
	state["score"] = new Common::JSONValue((long long)_vm->getVar(VM_VAR_SCORE));
	state["maximum"] = new Common::JSONValue((long long)_vm->getVar(VM_VAR_MAX_SCORE));
	state["foreground"] = new Common::JSONValue((long long)_text->_textAttrib.combinedForeground);
	state["background"] = new Common::JSONValue((long long)_text->_textAttrib.combinedBackground);
	return new Common::JSONValue(state);
}

void InventoryMgr::changeActiveItem(int16 direction) {
	int16 orgItemNr = _activeItemNr;

	_activeItemNr += direction;

	if ((_activeItemNr >= 0) && (_activeItemNr < (int16)_array.size())) {
		// within bounds
		drawItem(orgItemNr);
		drawItem(_activeItemNr);
	} else {
		// out of bounds, revert change
		_activeItemNr = orgItemNr;
	}
}

} // End of namespace Agi
