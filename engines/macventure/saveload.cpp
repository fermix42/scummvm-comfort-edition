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

#include "macventure/macventure.h"

#include "common/error.h"
#include "common/ptr.h"
#include "common/random.h"
#include "macventure/saveformat.h"
#include "common/savefile.h"
#include "common/translation.h"
#include "engines/ce_achievements.h"
#include "engines/savestate.h"
#include "gui/saveload.h"
#include "gui/message.h"
#include "graphics/thumbnail.h"

namespace MacVenture {

Common::Error MacVentureEngine::loadGameState(int slot) {
	Common::Error res = Common::kReadingFailed;
	if (slot < 0 || slot > 999 || !_world || !_gui || _gui->isDialogOpen() || _gui->hasPendingInteraction())
		return res;
	if (slot != getAutosaveSlot() && canSaveGameStateCurrently())
		saveAutosaveIfEnabled();

	Common::InSaveFile *saveFile = _saveFileMan->openForLoading(getSaveStateName(slot));

	if (!saveFile)
		return res;

	Common::ScopedPtr<Common::InSaveFile> ownedFile(saveFile);
	int64 extendedOffset = -1;
	if (saveFile->size() >= 10) {
		saveFile->seek(-4, SEEK_END);
		const uint32 offset = saveFile->readUint32LE();
		if (offset && int64(offset) <= saveFile->size() - 10) {
			saveFile->seek(offset);
			char identifier[6];
			if (saveFile->read(identifier, sizeof(identifier)) == sizeof(identifier) && !memcmp(identifier, "SVMCR", 6))
				extendedOffset = offset;
		}
		saveFile->seek(0);
	}
	Common::ScopedPtr<SaveGame> snapshot(new SaveGame(this, saveFile));
	SaveExtras extras;
	if (!snapshot->isValid() || !readSaveExtras(*saveFile, extras) ||
		(extendedOffset >= 0 && saveFile->pos() != extendedOffset) ||
		(isAmiga() ? (!extras.present || extras.platform != 1) : extras.platform != 0))
		return res;
	const ObjID room = snapshot->getAttr(1, 0);
	for (const auto &window : extras.windows) {
		if (window.object >= _globalSettings->_numObjects || (window.reference < kCommandsWindow && !window.object) ||
			(window.reference == kMainGameWindow && window.object != room))
			return res;
		if (window.reference < kCommandsWindow) {
			if (window.object == room)
				return res;
			const uint index = _globalSettings->_attrIndices[kAttrContainerOpen];
			ObjID current = window.object;
			while (current && current != room) {
				if (!(index & 0x80) && !(snapshot->getAttr(current, index) & _globalSettings->_attrMasks[kAttrContainerOpen]))
					return res;
				current = snapshot->getAttr(current, 0);
			}
			if (current != room)
				return res;
		}
	}
	if (isAmiga())
		_eventMan->purgeGameplayEvents();
	_world->loadGameFrom(snapshot.release());
	reset();
	setInitialFlags(kGameStatePlaying);
	markConsoleTextRestored();
	// The native load caller opens the restored room after clearing dirty state.
	_gameChanged = false;
	_world->setObjAttr(_world->getObjAttr(1, kAttrParentObject), kAttrContainerOpen, true);
	if (extras.present) {
		runObjQueue();
		openObject(_world->getObjAttr(1, kAttrParentObject));
		for (const auto &window : extras.windows) {
			if (window.reference < kCommandsWindow && getObjWindow(window.object) == kNoWindow)
				openObject(window.object);
		}
		_gui->restoreSaveExtras(extras);
		Common::StackLock randomLock(_randomMutex);
		_randomKind = extras.randomKind;
		if (_randomKind == 0)
			_rnd->setSeed(extras.randomSeed);
		else if (_randomKind == 2)
			_amigaRandom.setSeed(extras.randomSeed);
		else
			_macRandom.setSeed(extras.randomSeed);
		_userInput = extras.input;
		_pendingWindowFocus = kNoWindow;
	}

	ExtendedSavegameHeader header;
	if (MetaEngine::readSavegameHeader(saveFile, &header))
		setTotalPlayTime(header.playtime);

	// Set description as window name for console window
	if (header.description.size()) {
		_gui->setWindowTitle(kOutConsoleWindow, header.description);
	}

	res = Common::kNoError;

	ownedFile.reset();
	Common::CEAchievements().loadPopupStateForSave(getSaveStateName(slot));
	Common::CEAchievements().recordSaveLoaded(getSaveStateName(slot), slot);
	if (!isAmiga())
		_gameChanged = false;
	else
		_eventMan->purgeGameplayEvents();
	return res;
}

Common::Error MacVentureEngine::saveGameState(int slot, const Common::String &desc, bool isAutosave) {
	// Reserve slot 0 for automatic saves, including callers outside the chooser.
	if (slot < 0 || slot > 999 || (isAutosave ? slot != getAutosaveSlot() : slot == getAutosaveSlot()))
		return Common::kWritingFailed;
	if (!canSaveGameStateCurrently())
		return Common::kWritingFailed;

	SaveExtras extras;
	extras.present = true;
	extras.randomSeed = getRandomSeed();
	extras.randomKind = getRandomKind();
	extras.input = _userInput;
	_gui->captureSaveExtras(extras);
	if (!validSaveExtras(extras))
		return Common::kWritingFailed;

	Common::String saveFileName = getSaveStateName(slot);
	Common::OutSaveFile *saveFile = getSaveFileManager()->openForSaving(saveFileName);

	if (!saveFile)
		return Common::kWritingFailed;

	_world->saveGameInto(saveFile);
	if (!writeSaveExtras(*saveFile, extras)) {
		delete saveFile;
		return Common::kWritingFailed;
	}
	getMetaEngine()->appendExtendedSave(saveFile, getTotalPlayTime(), desc, isAutosave);

	saveFile->finalize();
	const bool failed = saveFile->err();
	if (failed)
		warning("Could not save '%s' correctly.", saveFileName.c_str());

	delete saveFile;
	if (failed)
		return Common::kWritingFailed;
	Common::CEAchievements().savePopupStateForSave(saveFileName);
	Common::CEAchievements().recordSaveCreated(saveFileName, slot, desc);
	if (!isAutosave)
		_gameChanged = false;
	return Common::kNoError;
}

bool MacVentureEngine::scummVMSaveLoadDialog(bool isSave) {
	return runSaveLoadDialog(isSave) == kSaveLoadSucceeded;
}

SaveLoadDialogResult MacVentureEngine::runSaveLoadDialog(bool isSave) {
	if (!isSave) {
		// do loading
		GUI::SaveLoadChooser dialog = GUI::SaveLoadChooser(false);
		int slot = dialog.runModalWithCurrentTarget();

		if (slot < 0)
			return kSaveLoadCanceled;

		return loadGameState(slot).getCode() == Common::kNoError ? kSaveLoadSucceeded : kSaveLoadFailed;
	}

	while (true) {
		GUI::SaveLoadChooser dialog = GUI::SaveLoadChooser(true);
		const int slot = dialog.runModalWithCurrentTarget();
		if (slot < 0)
			return kSaveLoadCanceled;
		Common::String desc = dialog.getResultString();
		if (desc.empty())
			desc = dialog.createDefaultSaveDescription(slot);
		if (saveGameState(slot, desc).getCode() == Common::kNoError)
			return kSaveLoadSucceeded;
		if (!isAmiga() || shouldQuit())
			return kSaveLoadFailed;
		GUI::MessageDialog failure(_("Could not save the game. Choose Retry to select a destination again."), _("Retry"), _("Cancel"));
		if (failure.runModal() != GUI::kMessageOK || shouldQuit())
			return kSaveLoadFailed;
	}
}

bool MacVentureEngine::canLoadGameStateCurrently(Common::U32String *msg) {
	return _world && _gui && !_gui->isDialogOpen() && !_gui->hasPendingInteraction() && !_waitingForSound && _gameState != kGameStateWinning;
}

bool MacVentureEngine::canSaveGameStateCurrently(Common::U32String *msg) {
	// Snapshots preserve coherent state, not suspended execution or queued work.
	return _world && _gui && _scriptEngine && isGameRunning() &&
		   !_halted && !_haltedAtEnd && !_haltedInSelection && !_textEntryPending &&
		   !_clickToContinue && !_cmdReady && _currentSelection.empty() &&
		   _objQueue.empty() && _textQueue.empty() && _soundQueue.empty() &&
		   !_consolePendingCharacters &&
		   !_gui->isDialogOpen() && !_gui->hasPendingInteraction() && _gui->getConsoleTextSize() <= 1024 * 1024 &&
		   _selectedControl == kNoCommand && !_waitingForSound && !isSoundPlaying() &&
		   !_scriptEngine->hasPendingExecution();
}

} // End of namespace MacVenture
