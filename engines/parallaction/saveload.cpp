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

#include "common/savefile.h"
#include "common/config-manager.h"
#include "common/textconsole.h"
#include "common/translation.h"
#include "common/crc.h"
#include "common/memstream.h"
#include "common/serializer.h"

#include "gui/saveload.h"
#include "gui/message.h"

#include "parallaction/parallaction.h"
#include "parallaction/saveload.h"
#include "parallaction/sound.h"
#include "parallaction/exec.h"
#include "parallaction/input.h"
#include "parallaction/walk.h"
#include "engines/ce_test_cli.h"

/* Nippon Safes savefiles are called 'nippon.000' to 'nippon.099'.
 *
 * A special savefile named 'nippon.999' holds information on whether the user completed one or more parts of the game.
 */

#define NUM_SAVESLOTS		100
#define SPECIAL_SAVESLOT	999

namespace Parallaction {

Common::String SaveLoad::genSaveFileName(uint slot) {
	assert(slot < NUM_SAVESLOTS || slot == SPECIAL_SAVESLOT);

	char s[20];
	Common::sprintf_s(s, "%s.%.3u", _saveFilePrefix.c_str(), slot);

	return Common::String(s);
}

Common::InSaveFile *SaveLoad::getInSaveFile(uint slot) {
	Common::String name = genSaveFileName(slot);
	return _saveFileMan->openForLoading(name);
}

Common::OutSaveFile *SaveLoad::getOutSaveFile(uint slot) {
	Common::String name = genSaveFileName(slot);
	return _saveFileMan->openForSaving(name);
}

void SaveLoad_ns::doLoadGame(uint16 slot) {
	_vm->cleanupGame();

	Common::InSaveFile *f = getInSaveFile(slot);
	if (!f) return;

	Common::String s, character, location;

	// scrap the line with the savefile name
	f->readLine();

	character = f->readLine();
	location = f->readLine();

	s = f->readLine();
	_vm->_location._startPosition.x = atoi(s.c_str());

	s = f->readLine();
	_vm->_location._startPosition.y = atoi(s.c_str());

	s = f->readLine();
	_vm->_score = atoi(s.c_str());

	s = f->readLine();
	g_globalFlags = atoi(s.c_str());

	s = f->readLine();
	_vm->_numLocations = atoi(s.c_str());

	uint16 _si;
	for (_si = 0; _si < _vm->_numLocations; _si++) {
		s = f->readLine();
		Common::strlcpy(_vm->_locationNames[_si], s.c_str(), 32);

		s = f->readLine();
		_vm->_localFlags[_si] = atoi(s.c_str());
	}

	_vm->cleanInventory(false);
	ItemName name;
	uint32 value;

	for (_si = 0; _si < 30; _si++) {
		s = f->readLine();
		value = atoi(s.c_str());

		s = f->readLine();
		name = atoi(s.c_str());

		_vm->addInventoryItem(name, value);
	}

	delete f;

	// force reload of character to solve inventory
	// bugs, but it's a good maneuver anyway
	Common::strcpy_s(_vm->_characterName1, "null");

	char tmp[PATH_LEN];
	Common::sprintf_s(tmp, "%s.%s" , location.c_str(), character.c_str());
	_vm->scheduleLocationSwitch(tmp);
}

void SaveLoad_ns::doSaveGame(uint16 slot, const char* name) {
	Common::OutSaveFile *f = getOutSaveFile(slot);
	if (f == nullptr) {
		Common::U32String buf = Common::U32String::format(_("Can't save game in slot %i\n\n"), slot);
		GUI::MessageDialog dialog(buf);
		dialog.runModal();
		return;
	}

	char s[200];
	memset(s, 0, sizeof(s));

	if (!name || name[0] == '\0') {
		Common::sprintf_s(s, "default_%i", slot);
	} else {
		strncpy(s, name, 199);
	}

	f->writeString(s);
	f->writeString("\n");

	Common::sprintf_s(s, "%s\n", _vm->_char.getFullName());
	f->writeString(s);

	Common::sprintf_s(s, "%s\n", g_saveData1);
	f->writeString(s);
	Common::sprintf_s(s, "%d\n", _vm->_char._ani->getX());
	f->writeString(s);
	Common::sprintf_s(s, "%d\n", _vm->_char._ani->getY());
	f->writeString(s);
	Common::sprintf_s(s, "%d\n", _vm->_score);
	f->writeString(s);
	Common::sprintf_s(s, "%u\n", g_globalFlags);
	f->writeString(s);

	Common::sprintf_s(s, "%d\n", _vm->_numLocations);
	f->writeString(s);
	for (uint16 _si = 0; _si < _vm->_numLocations; _si++) {
		Common::sprintf_s(s, "%s\n%u\n", _vm->_locationNames[_si], _vm->_localFlags[_si]);
		f->writeString(s);
	}

	const InventoryItem *item;
	for (uint16 _si = 0; _si < 30; _si++) {
		item = _vm->getInventoryItem(_si);
		Common::sprintf_s(s, "%u\n%d\n", item->_id, item->_index);
		f->writeString(s);
	}

	delete f;
}

int SaveLoad::selectSaveFile(Common::String &selectedName, bool saveMode) {
	GUI::SaveLoadChooser slc(saveMode);

	selectedName.clear();

	int idx = slc.runModalWithCurrentTarget();
	if (idx >= 0) {
		selectedName = slc.getResultString();
	}

	return idx;
}

bool SaveLoad::loadGame() {
	Common::String null;
	int _di = selectSaveFile(null, false);
	if (_di == -1) {
		return false;
	}

	doLoadGame(_di);

	GUI::TimedMessageDialog dialog(_("Loading game..."), 1500);
	dialog.runModal();

	return true;
}

bool SaveLoad::saveGame() {
	Common::String saveName;
	int slot = selectSaveFile(saveName, true);
	if (slot == -1) {
		return false;
	}

	doSaveGame(slot, saveName.c_str());

	GUI::TimedMessageDialog dialog(_("Saving game..."), 1500);
	dialog.runModal();

	return true;
}

bool SaveLoad_ns::saveGame() {
	// NOTE: shouldn't this check be done before, so that the
	// user can't even select 'save'?
	if (!scumm_stricmp(_vm->_location._name, "caveau")) {
		return false;
	}

	return SaveLoad::saveGame();
}

void SaveLoad_ns::setPartComplete(const char *part) {
	Common::String s;
	bool alreadyPresent = false;

	Common::InSaveFile *inFile = getInSaveFile(SPECIAL_SAVESLOT);
	if (inFile) {
		s = inFile->readLine();
		delete inFile;

		if (s.contains(part)) {
			alreadyPresent = true;
		}
	}

	if (!alreadyPresent) {
		Common::OutSaveFile *outFile = getOutSaveFile(SPECIAL_SAVESLOT);
		outFile->writeString(s);
		outFile->writeString(part);
		outFile->finalize();
		delete outFile;
	}
}

void SaveLoad_ns::getGamePartProgress(bool *complete, int size) {
	assert(complete && size >= 3);

	Common::InSaveFile *inFile = getInSaveFile(SPECIAL_SAVESLOT);
	Common::String s = inFile->readLine();
	delete inFile;

	complete[0] = s.contains("dino");
	complete[1] = s.contains("donna");
	complete[2] = s.contains("dough");
}

static bool askRenameOldSavefiles() {
	GUI::MessageDialog dialog0(
		_("ScummVM found that you have old saved games for Nippon Safes that should be renamed.\n"
		"The old names are no longer supported, so you will not be able to load your games if you don't convert them.\n\n"
		"Press OK to convert them now, otherwise you will be asked next time.\n"), _("OK"), _("Cancel"));

	return (dialog0.runModal() == GUI::kMessageOK);
}

void SaveLoad_ns::renameOldSavefiles() {
	Common::StringArray oldFilenames = _saveFileMan->listSavefiles("game.*");
	uint numOldSaves = oldFilenames.size();

	bool rename = false;
	uint success = 0, id;
	Common::String oldName, newName;
	for (uint i = 0; i < oldFilenames.size(); ++i) {
		oldName = oldFilenames[i];
		int e = sscanf(oldName.c_str(), "game.%u", &id);
		if (e != 1) {
			// this wasn't a savefile, so adjust numOldSaves accordingly
			--numOldSaves;
			continue;
		}

		if (!rename) {
			rename = askRenameOldSavefiles();
		}
		if (!rename) {
			// return immediately if the user doesn't want to rename the files
			return;
		}

		newName = genSaveFileName(id);
		if (_saveFileMan->renameSavefile(oldName, newName)) {
			success++;
		} else {
			warning("Error %i (%s) occurred while renaming %s to %s", _saveFileMan->getError().getCode(),
				_saveFileMan->getErrorDesc().c_str(), oldName.c_str(), newName.c_str());
		}
	}

	if (numOldSaves == 0) {
		// there were no old savefiles: nothing to notify
		return;
	}

	Common::U32String msg;
	if (success == numOldSaves) {
		msg = _("ScummVM successfully converted all your saved games.");
	} else {
		msg = _("ScummVM printed some warnings in your console window and can't guarantee all your files have been converted.\n\n"
			"Please report to the team.");
	}

	GUI::MessageDialog dialog1(msg);
	dialog1.runModal();
}

// BRA has no previously implemented ScummVM snapshot format. Version one keeps
// resource names, not pointers; scene resources are reloaded without executing
// their entry commands. The checksum and bounded decoder run before any state
// is changed. Automatic writes use the same state gate at frame boundaries.
struct SaveLoad_br::State {
	struct Object {
		Common::String name;
		uint32 flags = 0;
		int16 x = 0, y = 0, z = 0, frame = 0;
		Common::Rect rect;
		bool animation = false;
	};
	struct ScriptState {
		Common::String name;
		uint32 ip = 0, loopStart = 0, status = 0;
		uint16 loopCounter = 0;
		Common::Array<int16> locals;
	};
	uint16 platform = 0, part = 0, modCounter = 0, numLocations = 0;
	uint32 globalFlags = 0, randomSeed = 0;
	uint32 features = 0;
	Common::String location, character, follower;
	char locationNames[NUM_LOCATIONS][32] = {};
	uint32 localFlags[NUM_LOCATIONS] = {};
	uint32 zoneFlags[NUM_LOCATIONS][NUM_ZONES] = {};
	int32 counters[32] = {};
	Common::Array<InventoryItem> inventories[3];
	Common::Array<Object> objects;
	Common::Array<ScriptState> scripts;
	int16 scrollX = 0, scrollY = 0, zeta[3] = {};
	byte palette[768] = {};
	uint16 paletteTimers[6] = {};
	int16 ferrcycleMode = 0;
	uint16 width = 0, height = 0;
	Common::Array<byte> background, mask, path;

	static bool syncString(Common::Serializer &s, Common::String &value) {
		uint16 size = value.size();
		s.syncAsUint16LE(size);
		if (size > 99)
			return false;
		if (s.isLoading()) {
			value.clear();
			for (uint i = 0; i < size; ++i) {
				byte c = 0;
				s.syncAsByte(c);
				if (!c)
					return false;
				value += c;
			}
		} else {
			for (uint i = 0; i < size; ++i) {
				byte c = value[i];
				s.syncAsByte(c);
			}
		}
		return true;
	}

	static bool syncBuffer(Common::Serializer &s, Common::Array<byte> &buffer, uint32 maximum) {
		uint32 size = buffer.size();
		s.syncAsUint32LE(size);
		if (size > maximum)
			return false;
		if (s.isLoading())
			buffer.resize(size);
		if (size)
			s.syncBytes(buffer.data(), size);
		return true;
	}

	bool sync(Common::Serializer &s) {
		s.syncAsUint16LE(platform);
		s.syncAsUint16LE(part);
		s.syncAsUint16LE(modCounter);
		s.syncAsUint16LE(numLocations);
		s.syncAsUint32LE(features);
		if (part < 1 || part > 4 || numLocations >= NUM_LOCATIONS ||
			!syncString(s, location) || !syncString(s, character) || !syncString(s, follower))
			return false;
		s.syncAsUint32LE(globalFlags);
		s.syncAsUint32LE(randomSeed);
		for (uint i = 0; i < NUM_LOCATIONS; ++i) {
			s.syncBytes((byte *)locationNames[i], 32);
			if (locationNames[i][31])
				return false;
			if ((i < numLocations) != (locationNames[i][0] != '\0'))
				return false;
			s.syncAsUint32LE(localFlags[i]);
			for (uint j = 0; j < NUM_ZONES; ++j)
				s.syncAsUint32LE(zoneFlags[i][j]);
		}
		for (uint i = 0; i < 32; ++i)
			s.syncAsSint32LE(counters[i]);
		for (uint i = 0; i < 3; ++i) {
			uint16 count = inventories[i].size();
			s.syncAsUint16LE(count);
			if (count > 48)
				return false;
			inventories[i].resize(count);
			for (uint j = 0; j < count; ++j) {
				s.syncAsUint32LE(inventories[i][j]._id);
				s.syncAsUint16LE(inventories[i][j]._index);
			}
		}
		uint16 count = objects.size();
		s.syncAsUint16LE(count);
		if (count > 500)
			return false;
		objects.resize(count);
		for (uint i = 0; i < count; ++i) {
			Object &o = objects[i];
			if (!syncString(s, o.name))
				return false;
			s.syncAsUint32LE(o.flags);
			s.syncAsSint16LE(o.x);
			s.syncAsSint16LE(o.y);
			s.syncAsSint16LE(o.z);
			s.syncAsSint16LE(o.frame);
			s.syncAsSint16LE(o.rect.left);
			s.syncAsSint16LE(o.rect.top);
			s.syncAsSint16LE(o.rect.right);
			s.syncAsSint16LE(o.rect.bottom);
			s.syncAsByte(o.animation);
		}
		count = scripts.size();
		s.syncAsUint16LE(count);
		if (count > 200)
			return false;
		scripts.resize(count);
		for (uint i = 0; i < count; ++i) {
			ScriptState &p = scripts[i];
			if (!syncString(s, p.name))
				return false;
			s.syncAsUint32LE(p.ip);
			s.syncAsUint32LE(p.loopStart);
			s.syncAsUint32LE(p.status);
			s.syncAsUint16LE(p.loopCounter);
			uint16 locals = p.locals.size();
			s.syncAsUint16LE(locals);
			if (locals > 100 || p.status > kProgramDone)
				return false;
			p.locals.resize(locals);
			for (uint j = 0; j < locals; ++j)
				s.syncAsSint16LE(p.locals[j]);
		}
		s.syncAsSint16LE(scrollX);
		s.syncAsSint16LE(scrollY);
		for (uint i = 0; i < 3; ++i)
			s.syncAsSint16LE(zeta[i]);
		s.syncAsSint16LE(ferrcycleMode);
		s.syncBytes(palette, sizeof(palette));
		for (uint i = 0; i < 6; ++i)
			s.syncAsUint16LE(paletteTimers[i]);
		s.syncAsUint16LE(width);
		s.syncAsUint16LE(height);
		if (!width || width > 2048 || !height || height > 2048)
			return false;
		return syncBuffer(s, background, width * height) && background.size() == uint32(width) * height &&
			   syncBuffer(s, mask, width * height) && syncBuffer(s, path, width * height);
	}
};

SaveLoad_br::~SaveLoad_br() {
	delete _restore;
}

Common::String Parallaction_br::getSaveStateName(int slot) const {
	return getMetaEngine()->getSavegameFile(slot, _targetName.c_str());
}

Common::JSONValue *Parallaction_br::testCLICommand(Common::JSONValue &request) {
	if (!CETestCLI::active())
		return CETestCLI::unsupported();
	if (CETestCLI::stringField(request, "cmd") != "input" || CETestCLI::stringField(request, "kind") != "logical" ||
		CETestCLI::stringField(request, "action") != "save_policy_probe")
		return Engine::testCLICommand(request);
	const int slot = CETestCLI::intField(request, "slot");
	if (slot != -1 && slot != 0 && slot != 1 && slot != 99 && slot != 100 && slot != 999)
		return CETestCLI::error("invalid_probe_slot");
	const Common::String operation = CETestCLI::stringField(request, "operation");
	Common::Error result;
	if (operation == "load")
		result = loadGameState(slot);
	else if (operation == "manual" || operation == "automatic")
		result = saveGameState(slot, "CE save policy probe", operation == "automatic");
	else
		return CETestCLI::error("invalid_probe_operation");
	return result.getCode() == Common::kNoError ? CETestCLI::ok() : CETestCLI::error("save_policy_rejected");
}

Common::JSONValue *Parallaction_br::testCLIState() {
	if (!CETestCLI::active())
		return CETestCLI::unsupported();
	using namespace Common;
	JSONObject state;
	state["ok"] = new JSONValue(true);
	state["part"] = new JSONValue((long long)_part);
	state["location"] = new JSONValue(_location._name);
	state["character"] = new JSONValue(_char.getName());
	state["x"] = new JSONValue((long long)_char._ani->getX());
	state["y"] = new JSONValue((long long)_char._ani->getY());
	state["input_mode"] = new JSONValue((long long)_input->_inputMode);
	state["global_flags"] = new JSONValue((long long)g_globalFlags);
	state["can_save"] = new JSONValue(canSaveGameStateCurrently());
	state["can_load"] = new JSONValue(canLoadGameStateCurrently());
	state["autosave_slot"] = new JSONValue((long long)getAutosaveSlot());
	JSONArray items;
	if (_inventory) {
		for (int i = 0; i < _inventory->getNumItems(); ++i) {
			JSONObject item;
			item["id"] = new JSONValue((long long)_inventory->getItem(i)->_id);
			item["index"] = new JSONValue((long long)_inventory->getItem(i)->_index);
			items.push_back(new JSONValue(item));
		}
	}
	state["inventory"] = new JSONValue(items);
	return new JSONValue(state);
}

bool Parallaction_br::canSaveGameStateCurrently(Common::U32String *msg) {
	return _savingEnabled && _part >= 1 && _char._ani->gfxobj &&
		   (_input->_inputMode == Input::kInputModeGame || _input->_inputMode == Input::kInputModeMenu) &&
		   !(g_engineFlags & (kEngineWalking | kEngineChangeLocation | kEngineBlockInput | kEnginePauseJobs | kEngineReturn)) &&
		   !_activeZone && !_activeZone2 && !_commentZone && !_cmdExec->isBusy() && !_input->hasDelayedAction() &&
		   !_subtitle[0] && !_subtitle[1] && !_walker->isWalking() && !_gfx->isScrolling();
}

bool Parallaction_br::canLoadGameStateCurrently(Common::U32String *msg) {
	return _input && (_input->_inputMode == Input::kInputModeGame || _input->_inputMode == Input::kInputModeMenu) &&
		   !static_cast<SaveLoad_br *>(_saveLoad)->isRestoring() && !_cmdExec->isBusy();
}

Common::Error Parallaction_br::saveGameState(int slot, const Common::String &desc, bool isAutosave) {
	if (slot < 0 || slot > 99 || (isAutosave ? slot != 0 : slot == 0) ||
		(isAutosave ? !canSaveAutosaveCurrently() : !canSaveGameStateCurrently()))
		return Common::kWritingFailed;
	return Engine::saveGameState(slot, desc, isAutosave);
}

bool Parallaction_br::canSaveAutosaveCurrently() {
	return _atSavePoint && _input->_inputMode == Input::kInputModeGame && !isPaused() && canSaveGameStateCurrently();
}

Common::Error Parallaction_br::loadGameState(int slot) {
	if (slot < 0 || slot > 99 || !canLoadGameStateCurrently())
		return Common::kReadingFailed;
	return Engine::loadGameState(slot);
}

Common::Error Parallaction_br::saveGameStream(Common::WriteStream *stream, bool isAutosave) {
	if (isAutosave ? !canSaveAutosaveCurrently() : !canSaveGameStateCurrently())
		return Common::kWritingFailed;
	return static_cast<SaveLoad_br *>(_saveLoad)->save(stream);
}

Common::Error Parallaction_br::loadGameStream(Common::SeekableReadStream *stream) {
	if (!canLoadGameStateCurrently())
		return Common::kReadingFailed;
	return static_cast<SaveLoad_br *>(_saveLoad)->load(stream);
}

Common::Error SaveLoad_br::save(Common::WriteStream *stream) {
	State state;
	state.platform = _vm->getPlatform();
	state.features = _vm->getFeatures();
	state.part = _vm->_part;
	state.location = _vm->_location._name;
	state.character = _vm->_char.getName();
	state.follower = _vm->_followerName;
	state.numLocations = _vm->_numLocations;
	state.globalFlags = g_globalFlags;
	state.randomSeed = _vm->_rnd.getSeed();
	state.modCounter = _vm->_programExec->getModCounter();
	memcpy(state.locationNames, _vm->_locationNames, sizeof(state.locationNames));
	memcpy(state.localFlags, _vm->_localFlags, sizeof(state.localFlags));
	memcpy(state.zoneFlags, _vm->_zoneFlags, sizeof(state.zoneFlags));
	memcpy(state.counters, _vm->_counters, sizeof(state.counters));
	Inventory *inventories[] = {_vm->_dinoInventory, _vm->_donnaInventory, _vm->_dougInventory};
	for (uint i = 0; i < 3; ++i) {
		for (int j = 0; j < inventories[i]->getNumItems(); ++j)
			state.inventories[i].push_back(*inventories[i]->getItem(j));
	}
	for (const auto &z : _vm->_location._zones) {
		State::Object o;
		o.name = z->_name;
		o.flags = z->_flags;
		o.frame = z->u._gfxobj ? z->u._gfxobj->frame : 0;
		z->getRect(o.rect);
		state.objects.push_back(o);
	}
	for (const auto &a : _vm->_location._animations) {
		State::Object o;
		o.name = a == _vm->_char._ani ? "@character" : a->_name;
		o.flags = a->_flags;
		o.animation = true;
		o.x = a->getX();
		o.y = a->getY();
		o.z = a->getZ();
		o.frame = a->getF();
		state.objects.push_back(o);
	}
	for (const auto &p : _vm->_location._programs) {
		State::ScriptState script;
		script.name = p->_anim->_name;
		script.ip = p->_ip;
		script.loopStart = p->_loopStart;
		script.status = p->_status;
		script.loopCounter = p->_loopCounter;
		for (uint i = 0; i < p->_numLocals; ++i)
			script.locals.push_back(p->_locals[i].getValue());
		state.scripts.push_back(script);
	}
	Common::Point scroll;
	_vm->_gfx->getScrollPos(scroll);
	state.scrollX = scroll.x;
	state.scrollY = scroll.y;
	state.zeta[0] = _vm->_location._zeta0;
	state.zeta[1] = _vm->_location._zeta1;
	state.zeta[2] = _vm->_location._zeta2;
	state.ferrcycleMode = _vm->_ferrcycleMode;
	for (uint i = 0; i < 256; ++i) {
		int r, g, b;
		_vm->_gfx->_palette.getEntry(i, r, g, b);
		state.palette[3 * i] = r;
		state.palette[3 * i + 1] = g;
		state.palette[3 * i + 2] = b;
	}
	BackgroundInfo *bg = _vm->_gfx->_backgroundInfo;
	for (uint i = 0; i < 6; ++i)
		state.paletteTimers[i] = bg->ranges[i]._timer;
	state.width = bg->bg.w;
	state.height = bg->bg.h;
	state.background.resize(state.width * state.height);
	for (uint y = 0; y < state.height; ++y)
		memcpy(state.background.data() + y * state.width, bg->bg.getBasePtr(0, y), state.width);
	if (bg->_mask) {
		state.mask.resize(bg->_mask->size);
		memcpy(state.mask.data(), bg->_mask->data, bg->_mask->size);
	}
	if (bg->_path) {
		state.path.resize(bg->_path->size);
		memcpy(state.path.data(), bg->_path->data, bg->_path->size);
	}
	Common::MemoryWriteStreamDynamic payload(DisposeAfterUse::YES);
	Common::Serializer serializer(nullptr, &payload);
	if (!state.sync(serializer))
		return Common::kWritingFailed;
	Common::CRC32 crc;
	stream->writeUint32BE(MKTAG('B', 'R', 'C', 'E'));
	stream->writeUint16LE(1);
	stream->writeUint32LE(payload.size());
	stream->writeUint32LE(crc.crcFast(payload.getData(), payload.size()));
	stream->write(payload.getData(), payload.size());
	return stream->err() ? Common::kWritingFailed : Common::kNoError;
}

Common::Error SaveLoad_br::load(Common::SeekableReadStream *stream) {
	if (stream->readUint32BE() != MKTAG('B', 'R', 'C', 'E') || stream->readUint16LE() != 1)
		return Common::kReadingFailed;
	uint32 size = stream->readUint32LE();
	uint32 checksum = stream->readUint32LE();
	if (!size || size > 8 * 1024 * 1024 || size > stream->size() - stream->pos())
		return Common::kReadingFailed;
	Common::Array<byte> payload;
	payload.resize(size);
	if (stream->read(payload.data(), size) != size)
		return Common::kReadingFailed;
	Common::CRC32 crc;
	if (crc.crcFast(payload.data(), size) != checksum)
		return Common::kReadingFailed;
	Common::MemoryReadStream input(payload.data(), size);
	Common::Serializer serializer(&input, nullptr);
	Common::ScopedPtr<State> state(new State);
	if (!state->sync(serializer) || input.err() || input.eos() || input.pos() != size ||
		state->platform != _vm->getPlatform() || state->features != _vm->getFeatures() || state->location.empty() ||
		(state->character != "dino" && state->character != "donna" && state->character != "doug"))
		return Common::kReadingFailed;
	for (uint i = 0; i < state->location.size(); ++i) {
		char c = state->location[i];
		if (!Common::isAlnum(c) && c != '_' && c != '-')
			return Common::kReadingFailed;
	}
	_restore = state.release();
	_vm->_nextPart = _restore->part;
	_vm->scheduleLocationSwitch(_restore->location.c_str());
	return Common::kNoError;
}

void SaveLoad_br::restorePersistentState() {
	State &s = *_restore;
	_vm->_numLocations = s.numLocations;
	memcpy(_vm->_locationNames, s.locationNames, sizeof(s.locationNames));
	memcpy(_vm->_localFlags, s.localFlags, sizeof(s.localFlags));
	memcpy(_vm->_zoneFlags, s.zoneFlags, sizeof(s.zoneFlags));
	memcpy(_vm->_counters, s.counters, sizeof(s.counters));
	g_globalFlags = s.globalFlags;
	Inventory *inventories[] = {_vm->_dinoInventory, _vm->_donnaInventory, _vm->_dougInventory};
	for (uint i = 0; i < 3; ++i) {
		inventories[i]->clear(false);
		for (const auto &item : s.inventories[i])
			inventories[i]->addItem(item._index, item._id);
	}
}

void SaveLoad_br::finishRestore() {
	State &s = *_restore;
	_vm->changeCharacter(s.character.c_str());
	for (const auto &o : s.objects) {
		if (o.animation) {
			AnimationPtr a = o.name == "@character" ? _vm->_char._ani : _vm->_location.findAnimation(o.name.c_str());
			if (a) {
				a->_flags = o.flags;
				a->forceXYZF(o.x, o.y, o.z, o.frame);
			}
		} else {
			ZonePtr z = _vm->_location.findZone(o.name.c_str());
			if (z) {
				z->setRect(o.rect.left, o.rect.top, o.rect.right, o.rect.bottom);
				_vm->showZone(z, !(o.flags & kFlagsRemove));
				z->_flags = o.flags;
				if (z->u._gfxobj)
					z->u._gfxobj->frame = o.frame;
			}
		}
	}
	for (const auto &saved : s.scripts) {
		for (const auto &p : _vm->_location._programs) {
			if (saved.name != p->_anim->_name)
				continue;
			if (saved.ip <= p->_instructions.size() && saved.loopStart <= p->_instructions.size() && saved.locals.size() == p->_numLocals) {
				p->_ip = saved.ip;
				p->_loopStart = saved.loopStart;
				p->_loopCounter = saved.loopCounter;
				p->_status = saved.status;
				for (uint i = 0; i < p->_numLocals; ++i)
					p->_locals[i].setValue(saved.locals[i]);
			}
		}
	}
	BackgroundInfo *bg = _vm->_gfx->_backgroundInfo;
	for (uint i = 0; i < 6; ++i)
		bg->ranges[i]._timer = s.paletteTimers[i];
	if (bg->bg.w == s.width && bg->bg.h == s.height) {
		for (uint y = 0; y < s.height; ++y)
			memcpy(bg->bg.getBasePtr(0, y), s.background.data() + y * s.width, s.width);
	}
	if (bg->_mask && bg->_mask->size == s.mask.size())
		memcpy(bg->_mask->data, s.mask.data(), s.mask.size());
	if (bg->_path && bg->_path->size == s.path.size())
		memcpy(bg->_path->data, s.path.data(), s.path.size());
	for (uint i = 0; i < 256; ++i)
		_vm->_gfx->_palette.setEntry(i, s.palette[3 * i], s.palette[3 * i + 1], s.palette[3 * i + 2]);
	_vm->_gfx->setPalette(_vm->_gfx->_palette);
	_vm->_gfx->stopScrolling();
	_vm->_gfx->setScrollPosX(s.scrollX);
	_vm->_gfx->setScrollPosY(s.scrollY);
	_vm->_location._zeta0 = s.zeta[0];
	_vm->_location._zeta1 = s.zeta[1];
	_vm->_location._zeta2 = s.zeta[2];
	_vm->_ferrcycleMode = s.ferrcycleMode;
	_vm->setFollower(s.follower);
	delete _vm->_programExec;
	_vm->_programExec = new ProgramExec_br(_vm);
	_vm->_programExec->setModCounter(s.modCounter);
	_vm->_rnd.setSeed(s.randomSeed);
	_vm->_activeZone.reset();
	_vm->_activeZone2.reset();
	_vm->_zoneTrap.reset();
	_vm->_commentZone.reset();
	delete _vm->_cmdExec;
	_vm->_cmdExec = new CommandExec_br(_vm);
	delete _vm->_walker;
	_vm->_walker = new PathWalker_BR(_vm);
	g_engineFlags = 0;
	_vm->_savingEnabled = true;
	delete _restore;
	_restore = nullptr;
}

bool SaveLoad_br::saveGame() {
	if (!_vm->canSaveGameStateCurrently()) {
		GUI::MessageDialog dialog(_("Saving game is currently unavailable"));
		dialog.runModal();
		return false;
	}
	Common::String name;
	int slot = selectSaveFile(name, true);
	if (slot < 0)
		return false;
	Common::Error result = _vm->saveGameState(slot, name, false);
	if (result.getCode() != Common::kNoError) {
		GUI::MessageDialog dialog(_("Failed to save game"));
		dialog.runModal();
		return false;
	}
	return true;
}

bool SaveLoad_br::loadGame() {
	Common::String name;
	int slot = selectSaveFile(name, false);
	if (slot < 0)
		return false;
	Common::Error result = _vm->loadGameState(slot);
	if (result.getCode() != Common::kNoError) {
		GUI::MessageDialog dialog(_("Failed to load game"));
		dialog.runModal();
		return false;
	}
	return true;
}

void SaveLoad_br::doLoadGame(uint16 slot) {
	_vm->loadGameState(slot);
}

void SaveLoad_br::doSaveGame(uint16 slot, const char *name) {
	_vm->saveGameState(slot, name, false);
}

void SaveLoad_br::getGamePartProgress(bool *complete, int size) {
	assert(complete && size >= 3);

	// TODO: implement progress loading

	complete[0] = true;
	complete[1] = true;
	complete[2] = true;
}

void SaveLoad_br::setPartComplete(const char *part) {
	// TODO: implement progress saving
}

} // namespace Parallaction
