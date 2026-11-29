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
#include "agi/sprite.h"
#include "agi/graphics.h"
#include "agi/text.h"

namespace Agi {

SpritesMgr::SpritesMgr(AgiEngine *agi, GfxMgr *gfx) {
	_vm = agi;
	_gfx = gfx;
}

SpritesMgr::~SpritesMgr() {
	_spriteRegularList.clear();
	_spriteStaticList.clear();
}

static bool sortSpriteHelper(const Sprite &entry1, const Sprite &entry2) {
	if (entry1.sortOrder == entry2.sortOrder) {
		// If sort-order is the same, we sort according to given order
		// which makes this sort stable.
		return entry1.givenOrderNr < entry2.givenOrderNr;
	}
	return entry1.sortOrder < entry2.sortOrder;
}

void SpritesMgr::sortSpriteList(SpriteList &spriteList) {
	Common::sort(spriteList.begin(), spriteList.end(), sortSpriteHelper);
}

void SpritesMgr::buildRegularSpriteList() {
	ScreenObjEntry *screenObj = nullptr;
	uint16 givenOrderNr = 0;

	freeList(_spriteRegularList);
	for (uint i = 0; i < _vm->objectListSize(); ++i) {
		screenObj = _vm->objectListEntry(i);
		const uint16 mask = _vm->usesST10ObjectOrder() ? (fUpdate | fDrawn) : (fAnimated | fUpdate | fDrawn);
		if ((screenObj->flags & mask) == mask) {
			buildSpriteListAdd(givenOrderNr, screenObj, _spriteRegularList);
			givenOrderNr++;
		}
	}

	// Now sort this list
	sortSpriteList(_spriteRegularList);
	//	warning("buildRegular: %d", _spriteRegularList.size());
}

void SpritesMgr::buildStaticSpriteList() {
	ScreenObjEntry *screenObj = nullptr;
	uint16 givenOrderNr = 0;

	freeList(_spriteStaticList);
	for (uint i = 0; i < _vm->objectListSize(); ++i) {
		screenObj = _vm->objectListEntry(i);
		const uint16 mask = _vm->usesST10ObjectOrder() ? (fUpdate | fDrawn) : (fAnimated | fUpdate | fDrawn);
		const uint16 required = _vm->usesST10ObjectOrder() ? fDrawn : (fAnimated | fDrawn);
		if ((screenObj->flags & mask) == required) { // DIFFERENCE IN HERE!
			buildSpriteListAdd(givenOrderNr, screenObj, _spriteStaticList);
			givenOrderNr++;
		}
	}

	// Now sort this list
	sortSpriteList(_spriteStaticList);
}

void SpritesMgr::buildAllSpriteLists() {
	buildStaticSpriteList();
	buildRegularSpriteList();
}

void SpritesMgr::buildSpriteListAdd(uint16 givenOrderNr, ScreenObjEntry *screenObj, SpriteList &spriteList) {
	Sprite spriteEntry;

	// Check, if screen object points to currently loaded view, if not don't add it
	if (!(_vm->_game.dirView[screenObj->currentViewNr].flags & RES_LOADED))
		return;

	if (_vm->isKQ2AtariST10()) {
		// Original signed-word geometry can escape the logical planes. A
		// retained sprite needs a complete, safe background rectangle; unlike
		// direct add.to.pic drawing, partial rectangles are not registered.
		const int x = screenObj->xPos, y = screenObj->yPos;
		const int width = screenObj->xSize, height = screenObj->ySize;
		if (width <= 0 || height <= 0 || x < 0 || x + width > SCRIPT_WIDTH ||
			y >= SCRIPT_HEIGHT || y - height + 1 < 0)
			return;
	}

	spriteEntry.givenOrderNr = givenOrderNr;
//	warning("sprite add objNr %d", screenObjPtr->objectNr);
	if (screenObj->flags & fFixedPriority) {
		spriteEntry.sortOrder = _gfx->priorityToY(screenObj->priority);
//		warning(" - priorityToY (fixed) %d -> %d", screenObj->priority, spriteEntry.sortOrder);
	} else {
		spriteEntry.sortOrder = screenObj->yPos;
//		warning(" - Ypos %d -> %d", screenObjPtr->yPos, spriteEntry.sortOrder);
	}
	if (_vm->isKQ2AtariST10()) {
		// Original $14a8 compares signed words. Bias their representation
		// for the shared unsigned comparator, including priority 0's Y=-12.
		spriteEntry.sortOrder ^= 0x8000;
	}

	spriteEntry.screenObjPtr = screenObj;
	spriteEntry.xPos = screenObj->xPos;
	spriteEntry.yPos = (screenObj->yPos) - (screenObj->ySize) + 1;
	spriteEntry.xSize = screenObj->xSize;
	spriteEntry.ySize = screenObj->ySize;

	// Checking, if xPos/yPos/right/bottom are valid and do not go outside of playscreen (visual screen)
	// Original AGI did not do this (but it then resulted in memory corruption)
	if (spriteEntry.xPos < 0) {
		warning("buildSpriteListAdd(): ignoring screen obj %d, b/c xPos (%d) < 0", screenObj->objectNr, spriteEntry.xPos);
		return;
	}
	if (spriteEntry.yPos < 0) {
		warning("buildSpriteListAdd(): ignoring screen obj %d, b/c yPos (%d) < 0", screenObj->objectNr, spriteEntry.yPos);
		return;
	}
	int16 xRight = spriteEntry.xPos + spriteEntry.xSize;
	if (xRight > (_vm->isKQ2AtariST10() ? SCRIPT_WIDTH : SCRIPT_HEIGHT)) {
		warning("buildSpriteListAdd(): ignoring screen obj %d, b/c rightPos (%d) > %d", screenObj->objectNr, xRight, SCRIPT_WIDTH);
		return;
	}
	int16 yBottom = spriteEntry.yPos + spriteEntry.ySize;
	if (yBottom > SCRIPT_HEIGHT) {
		warning("buildSpriteListAdd(): ignoring screen obj %d, b/c bottomPos (%d) > %d", screenObj->objectNr, yBottom, SCRIPT_HEIGHT);
		return;
	}

//	warning("list-add: %d, %d, original yPos: %d, ySize: %d", spriteEntry.xPos, spriteEntry.yPos, screenObj->yPos, screenObj->ySize);
	if (_vm->isKQ2AtariST10()) {
		// Original $7404 backs up complete eight-logical-pixel groups.
		spriteEntry.xPos &= ~7;
		spriteEntry.xSize = ((xRight + 7) & ~7) - spriteEntry.xPos;
	}

	spriteEntry.backgroundBuffer = (uint8 *)malloc(spriteEntry.xSize * spriteEntry.ySize * 2); // for visual + priority data
	assert(spriteEntry.backgroundBuffer);
	spriteList.push_back(spriteEntry);
}

void SpritesMgr::freeList(SpriteList &spriteList) {
	SpriteList::iterator iter;
	for (iter = spriteList.reverse_begin(); iter != spriteList.end(); iter--) {
		Sprite &sprite = *iter;

		free(sprite.backgroundBuffer);
	}
	spriteList.clear();
}

void SpritesMgr::freeRegularSprites() {
	freeList(_spriteRegularList);
}

void SpritesMgr::freeStaticSprites() {
	freeList(_spriteStaticList);
}

void SpritesMgr::freeAllSprites() {
	freeList(_spriteRegularList);
	freeList(_spriteStaticList);
}

void SpritesMgr::eraseSprites(SpriteList &spriteList) {
	SpriteList::iterator iter;
//	warning("eraseSprites - count %d", spriteList.size());
	for (iter = spriteList.reverse_begin(); iter != spriteList.end(); iter--) {
		Sprite &sprite = *iter;
		_gfx->block_restore(sprite.xPos, sprite.yPos, sprite.xSize, sprite.ySize, sprite.backgroundBuffer);
	}

	freeList(spriteList);
}

/**
 * Erase updating sprites.
 * This function follows the list of all updating sprites and restores
 * the visible and priority data of their background buffers back to
 * the AGI screen.
 *
 * @see erase_nonupd_sprites()
 * @see erase_both()
 */
void SpritesMgr::eraseRegularSprites() {
	eraseSprites(_spriteRegularList);
}

void SpritesMgr::eraseStaticSprites() {
	eraseSprites(_spriteStaticList);
}

void SpritesMgr::eraseSprites() {
	eraseSprites(_spriteRegularList);
	eraseSprites(_spriteStaticList);
}

/**
 * Draw all sprites in the given list.
 */
void SpritesMgr::drawSprites(SpriteList &spriteList) {
	for (auto &sprite : spriteList) {
		_gfx->block_save(sprite.xPos, sprite.yPos, sprite.xSize, sprite.ySize, sprite.backgroundBuffer);
		if (_vm->isKQ2AtariST10()) {
			// Original aliases share the last backup owned by the object. Keep
			// independent host allocations, but preserve that visible behavior.
			for (auto &alias : spriteList) {
				if (&alias == &sprite)
					break;
				if (alias.screenObjPtr == sprite.screenObjPtr && alias.xSize == sprite.xSize && alias.ySize == sprite.ySize)
					memcpy(alias.backgroundBuffer, sprite.backgroundBuffer, sprite.xSize * sprite.ySize * 2);
			}
		}
		drawCel(sprite.screenObjPtr);
	}
}

/**
 * Blit updating sprites.
 * This function follows the list of all updating sprites and blits
 * them on the AGI screen.
 *
 * @see blit_nonupd_sprites()
 * @see blit_both()
 */
void SpritesMgr::drawRegularSpriteList() {
	debugC(7, kDebugLevelSprites, "drawRegularSpriteList()");
	drawSprites(_spriteRegularList);
}

void SpritesMgr::drawStaticSpriteList() {
	//debugC(7, kDebugLevelSprites, "drawRegularSpriteList()");
	drawSprites(_spriteStaticList);
}

void SpritesMgr::drawAllSpriteLists() {
	drawSprites(_spriteStaticList);
	drawSprites(_spriteRegularList);
}

void SpritesMgr::drawCel(ScreenObjEntry *screenObj) {
	int16 curX = screenObj->xPos;
	int16 baseX = screenObj->xPos;
	int16 curY = screenObj->yPos;
	AgiViewCel *celPtr = screenObj->celData;
	byte *celDataPtr = celPtr->rawBitmap;
	uint8 remainingCelHeight = celPtr->height;
	uint8 celWidth = celPtr->width;
	byte celClearKey = celPtr->clearKey;
	byte viewPriority = screenObj->priority;
	byte screenPriority = 0;
	byte curColor = 0;
	byte isViewHidden = true;

	// Adjust vertical position, given yPos is lower left, but we need upper left
	curY = curY - celPtr->height + 1;

	while (remainingCelHeight) {
		for (int16 loopX = 0; loopX < celWidth; loopX++) {
			curColor = *celDataPtr++;

			// Direct add.to.pic can bypass sprite-list rectangle validation.
			// Test widened coordinates, not the wrapped int16 cursor. Advance
			// through every source pixel even when its destination is clipped.
			const int pixelX = int(baseX) + loopX;
			const int pixelY = int(screenObj->yPos) - remainingCelHeight + 1;
			const bool onScreen = !_vm->isKQ2AtariST10() ||
								  (pixelX >= 0 && pixelX < SCRIPT_WIDTH && pixelY >= 0 && pixelY < SCRIPT_HEIGHT);
			if (curColor != celClearKey && onScreen) {
				screenPriority = _gfx->getPriority(curX, curY);
				if (screenPriority <= 2) {
					// control data found
					if (_gfx->checkControlPixel(curX, curY, viewPriority)) {
						// ST 1.0 $765c replaces the control byte after its
						// downward depth lookup succeeds. Later AGI preserves it.
						const byte mask = _vm->isKQ2AtariST10() ? GFX_SCREEN_MASK_ALL : GFX_SCREEN_MASK_VISUAL;
						_gfx->putPixel(curX, curY, mask, curColor, viewPriority);
						isViewHidden = false;
					}
				} else if (screenPriority <= viewPriority) {
					_gfx->putPixel(curX, curY, GFX_SCREEN_MASK_ALL, curColor, viewPriority);
					isViewHidden = false;
				}
			}
			curX++;
		}

		// go to next vertical position
		remainingCelHeight--;
		curX = baseX;
		curY++;
	}

	if (screenObj->objectNr == 0) { // if ego, update if ego is visible at the moment
		_vm->setFlag(VM_FLAG_EGO_INVISIBLE, isViewHidden);
	}
}


void SpritesMgr::showSprite(ScreenObjEntry *screenObj) {
	int16 x = 0;
	int16 y = 0;
	int16 width = 0;
	int16 height = 0;

	int16 view_height_prev = 0;
	int16 view_width_prev = 0;

	int16 y2 = 0;
	int16 height1 = 0;
	int16 height2 = 0;

	int16 x2 = 0;
	int16 width1 = 0;
	int16 width2 = 0;

	if (!_vm->_game.pictureShown)
		return;

	view_height_prev = screenObj->ySize_prev;
	view_width_prev  = screenObj->xSize_prev;

	screenObj->ySize_prev = screenObj->ySize;
	screenObj->xSize_prev = screenObj->xSize;

	if (screenObj->yPos < screenObj->yPos_prev) {
		y = screenObj->yPos_prev;
		y2 = screenObj->yPos;

		height1 = view_height_prev;
		height2 = screenObj->ySize;
	} else {
		y = screenObj->yPos;
		y2 = screenObj->yPos_prev;

		height1 = screenObj->ySize;
		height2 = view_height_prev;
	}

	if ((y2 - height2) > (y - height1)) {
		height = height1;
	} else {
		height = y - y2 + height2;
	}

	if (screenObj->xPos > screenObj->xPos_prev) {
		x = screenObj->xPos_prev;
		x2 = screenObj->xPos;
		width1 = view_width_prev;
		width2 = screenObj->xSize;
	} else {
		x = screenObj->xPos;
		x2 = screenObj->xPos_prev;
		width1 = screenObj->xSize;
		width2 = view_width_prev;
	}

	if ((x2 + width2) < (x + width1)) {
		width = width1;
	} else {
		width = width2 + x2 - x;
	}

	if ((x + width) > 161) {
		width = 161 - x;
	}

	if (1 < (height - y)) {
		height = y + 1;
	}

	// render this block
	int16 upperY = y - height + 1;
	_gfx->render_Block(x, upperY, width, height);
}

void SpritesMgr::showSprites(SpriteList &spriteList) {
	ScreenObjEntry *screenObjPtr;

	for (auto &sprite : spriteList) {
		screenObjPtr = sprite.screenObjPtr;

		showSprite(screenObjPtr);

		if (!_vm->isKQ2AtariST10() && screenObjPtr->stepTimeCount == screenObjPtr->stepTime) {
			if ((screenObjPtr->xPos == screenObjPtr->xPos_prev) && (screenObjPtr->yPos == screenObjPtr->yPos_prev)) {
				screenObjPtr->flags |= fDidntMove;
			} else {
				screenObjPtr->xPos_prev = screenObjPtr->xPos;
				screenObjPtr->yPos_prev = screenObjPtr->yPos;
				screenObjPtr->flags &= ~fDidntMove;
			}
		}
	}
	_vm->_system->updateScreen();
	//_vm->_system->delayMillis(20);
}

void SpritesMgr::showRegularSpriteList() {
	debugC(7, kDebugLevelSprites, "showRegularSpriteList()");
	showSprites(_spriteRegularList);
}

void SpritesMgr::showStaticSpriteList() {
	debugC(7, kDebugLevelSprites, "showStaticSpriteList()");
	showSprites(_spriteStaticList);
}

void SpritesMgr::showAllSpriteLists() {
	showSprites(_spriteStaticList);
	showSprites(_spriteRegularList);
}

/**
 * Show object and description
 * This function shows an object from the player's inventory, displaying
 * a message box with the object description.
 * @param n  Number of the object to show
 */
bool SpritesMgr::beginST10ObjectPreview(int16 viewNr, ST10ObjectPreview &preview) {
	if (!_vm->isKQ2AtariST10())
		return false;
	preview.hadView = (_vm->_game.dirView[viewNr].flags & RES_LOADED) != 0;
	if (_vm->loadResource(RESOURCETYPE_VIEW, viewNr) != errOK)
		return false;
	preview.viewNr = viewNr;
	// Preserve all native planes, including safe clipping of non-authored
	// oversized previews. Original authored previews fit the30x50 panel.
	preview.background.resize(SCRIPT_WIDTH * SCRIPT_HEIGHT * 2);
	_gfx->block_save(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT, preview.background.data());
	ScreenObjEntry object = {};
	object.objectNr = -1;
	object.flags = fFixedPriority;
	object.priority = 15;
	object.xPos = 64;
	object.yPos = 167;
	_vm->setView(&object, viewNr);

	// Original $6460 builds an opaque black cel with transparent key1.
	// Use the qualified blitter for its control-priority behavior as well.
	byte black[30 * 50] = {};
	AgiViewCel panelCel = {};
	panelCel.width = 30;
	panelCel.height = 50;
	panelCel.clearKey = 1;
	panelCel.rawBitmap = black;
	ScreenObjEntry panel = object;
	panel.celData = &panelCel;
	panel.xSize = 30;
	panel.ySize = 50;
	drawCel(&panel);
	object.xPos = 64 + (30 - object.xSize) / 2;
	object.yPos = 167 - (50 - object.ySize) / 2;
	preview.x = object.xPos;
	preview.y = object.yPos;
	preview.width = object.xSize;
	preview.height = object.ySize;
	drawCel(&object);
	_gfx->render_Block(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT);
	return true;
}

void SpritesMgr::endST10ObjectPreview(ST10ObjectPreview &preview) {
	if (preview.viewNr < 0)
		return;
	// Original $6628..$663c clears only a view brought in for this preview.
	if (!preview.hadView)
		_vm->unloadResource(RESOURCETYPE_VIEW, preview.viewNr);
	// Native unloading rebuilds actor sprites. Restore the captured planes
	// afterwards so that resource cleanup cannot repaint the saved scene.
	_gfx->block_restore(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT, preview.background.data());
	_gfx->render_Block(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT);
	preview.viewNr = -1;
}

void SpritesMgr::showObject(int16 viewNr) {
	if (_vm->isKQ2AtariST10()) {
		ST10ObjectPreview preview;
		if (!beginST10ObjectPreview(viewNr, preview))
			return;
		const bool noSaveLoad = _vm->_noSaveLoadAllowed;
		_vm->_noSaveLoadAllowed = true;
		const char *description = (const char *)_vm->_game.views[viewNr].description;
		_vm->testCLIRecordSystemPrint(description ? description : "");
		_vm->_text->showObjectDescriptionST10(description ? description : "");
		endST10ObjectPreview(preview);
		_vm->_noSaveLoadAllowed = noSaveLoad;
		return;
	}
	ScreenObjEntry screenObj;
	uint8 *backgroundBuffer = nullptr;

	_vm->loadResource(RESOURCETYPE_VIEW, viewNr);
	_vm->setView(&screenObj, viewNr);

	screenObj.ySize_prev = screenObj.celData->height;
	screenObj.xSize_prev = screenObj.celData->width;
	screenObj.xPos_prev = ((SCRIPT_WIDTH - 1) - screenObj.xSize) / 2;
	screenObj.xPos = screenObj.xPos_prev;
	screenObj.yPos_prev = SCRIPT_HEIGHT - 1;
	screenObj.yPos = screenObj.yPos_prev;
	screenObj.priority = 15;
	screenObj.flags = fFixedPriority; // Original AGI did "| fFixedPriority" on uninitialized memory
	screenObj.objectNr = 255; // ???

	backgroundBuffer = (uint8 *)malloc(screenObj.xSize * screenObj.ySize * 2); // for visual + priority data

	_gfx->block_save(screenObj.xPos, (screenObj.yPos - screenObj.ySize + 1), screenObj.xSize, screenObj.ySize, backgroundBuffer);
	drawCel(&screenObj);
	showSprite(&screenObj);

	_vm->_text->messageBox((char *)_vm->_game.views[viewNr].description);

	_gfx->block_restore(screenObj.xPos, (screenObj.yPos - screenObj.ySize + 1), screenObj.xSize, screenObj.ySize, backgroundBuffer);
	showSprite(&screenObj);

	free(backgroundBuffer);
}

/**
 * Add view to picture.
 * This function is used to implement the add.to.pic AGI command. It
 * copies the specified cel from a view resource on the current picture.
 * This cel is not a sprite, it can't be moved or removed.
 * @param view  number of view resource
 * @param loop  number of loop in the specified view resource
 * @param cel   number of cel in the specified loop
 * @param x     x coordinate to place the view
 * @param y     y coordinate to place the view
 * @param pri   priority to use
 * @param mar   if < 4, create a margin around the base of the cel
 */
void SpritesMgr::addToPic(int16 viewNr, int16 loopNr, int16 celNr, int16 xPos, int16 yPos, int16 priority, int16 border) {
	debugC(3, kDebugLevelSprites, "addToPic(view=%d, loop=%d, cel=%d, x=%d, y=%d, pri=%d, border=%d)", viewNr, loopNr, celNr, xPos, yPos, priority, border);

	_vm->recordImageStackCall(ADD_VIEW, viewNr, loopNr, celNr, xPos, yPos, priority, border);

	ScreenObjEntry *screenObj = &_vm->_game.addToPicView;
	screenObj->objectNr = -1; // addToPic-view

	_vm->setView(screenObj, viewNr);
	_vm->setLoop(screenObj, loopNr);
	_vm->setCel(screenObj, celNr);

	screenObj->xSize_prev = screenObj->xSize;
	screenObj->ySize_prev = screenObj->ySize;
	screenObj->xPos_prev = xPos;
	screenObj->xPos = xPos;
	screenObj->yPos_prev = yPos;
	screenObj->yPos = yPos;
	if (_vm->isKQ2AtariST10()) {
		// Original $10b8/$27c8 places the temporary sprite with its requested
		// priority and ordinary horizon/object/control checks. Existing static
		// control boxes can therefore relocate a later add.to.pic call.
		screenObj->flags = priority ? fFixedPriority : 0;
		screenObj->priority = priority;
		_vm->fixPosition(screenObj);
	} else {
		screenObj->flags = fIgnoreObjects | fIgnoreHorizon | fFixedPriority;
		screenObj->priority = 15;
		_vm->fixPosition(screenObj);
		if (priority == 0) {
			screenObj->flags = fIgnoreHorizon;
		}
		screenObj->priority = priority;
	}

	eraseSprites();

	// bugs related to this code: required by Gold Rush (see Sarien bug #587558)
	if (screenObj->priority == 0) {
		screenObj->priority = _gfx->priorityFromY(screenObj->yPos);
	}
	drawCel(screenObj);

	if (border <= 3) {
		// Create priority-box
		addToPicDrawPriorityBox(screenObj, border);
	}
	buildAllSpriteLists();
	drawAllSpriteLists();
	showSprite(screenObj);
}

// bugs previously related to this:
// Sarien bug #247)
void SpritesMgr::addToPicDrawPriorityBox(ScreenObjEntry *screenObj, int16 border) {
	int16 priorityFromY = _gfx->priorityFromY(screenObj->yPos);
	int16 priorityHeight = 0;
	int16 curY = 0;
	int16 curX = 0;
	int16 height = 0;
	int16 width = 0;
	int16 offsetX = 0;

	// Figure out the height of the box
	curY = screenObj->yPos;
	do {
		priorityHeight++;
		if (curY <= 0)
			break;
		curY--;
	} while (_gfx->priorityFromY(curY) == priorityFromY);

	// box height may not be larger than the actual view
	if (screenObj->ySize < priorityHeight)
		priorityHeight = screenObj->ySize;

	// now actually draw lower horizontal line
	curY = screenObj->yPos;
	curX = screenObj->xPos;

	width = screenObj->xSize;
	while (width) {
		_gfx->putPixel(curX, curY, GFX_SCREEN_MASK_PRIORITY, 0, border);
		curX++;
		width--;
	}

	if (priorityHeight > 1) {
		// Actual rectangle is needed
		curY = screenObj->yPos;
		curX = screenObj->xPos;
		offsetX = screenObj->xSize - 1;

		height = priorityHeight - 1;
		while (height) {
			curY--;
			height--;
			_gfx->putPixel(curX, curY, GFX_SCREEN_MASK_PRIORITY, 0, border); // left line
			_gfx->putPixel(curX + offsetX, curY, GFX_SCREEN_MASK_PRIORITY, 0, border); // right line
		}

		// and finally the upper horizontal line
		width = screenObj->xSize - 2;
		curX++;
		while (width > 0) {
			_gfx->putPixel(curX, curY, GFX_SCREEN_MASK_PRIORITY, 0, border);
			curX++;
			width--;
		}
	}
}

} // End of namespace Agi
