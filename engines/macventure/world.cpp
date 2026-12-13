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

#include "macventure/world.h"
#include "macventure/macventure.h"
#include "macventure/wordops.h"

#include "common/file.h"
#include "common/ptr.h"
#include "common/memstream.h"

namespace MacVenture {

World::World(MacVentureEngine *engine, Common::MacResManager *resMan) {
	_resourceManager = resMan;
	_engine = engine;
	_saveGame = nullptr;
	_gameText = nullptr;

	startNewGame();

	_objectConstants = new Container(_engine->getFilePath(kObjectPathID), _engine->isAmiga());
	calculateObjectRelations();

	_gameText = new Container(_engine->getFilePath(kTextPathID), _engine->isAmiga());
}


World::~World()	{

	if (_saveGame)
		delete _saveGame;

	if (_objectConstants)
		delete _objectConstants;

	if (_gameText)
		delete _gameText;
}

void World::startNewGame() {
	if (_saveGame)
		delete _saveGame;

	if ((_startGameFileName = _engine->getStartGameFileName()).empty())
		error("WORLD: Could not load initial game configuration");

	Common::File saveGameFile;
	if (!saveGameFile.open(_startGameFileName))
		error("WORLD: Could not load initial game configuration");

	debugC(2, kMVDebugMain, "Loading save game state from %s", _startGameFileName.toString().c_str());
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("world.start_new_game", "file=%s", _startGameFileName.toString().c_str());
#endif
	Common::SeekableReadStream *saveGameRes = Common::MacResManager::openFileOrDataFork(_startGameFileName);

	if (_engine->isAmiga()) {
		const GlobalSettings &settings = _engine->getGlobalSettings();
		const uint32 required = (uint32(settings._numObjects) * settings._numGroups + settings._numGlobals) * 2;
		const uint32 objectBytes = uint32(settings._numObjects) * settings._numGroups * 2;
		if (saveGameRes && saveGameRes->size() >= objectBytes && !(saveGameRes->size() & 1) &&
			saveGameRes->size() < required && required - saveGameRes->size() <= 64) {
			byte *data = static_cast<byte *>(calloc(required, 1));
			if (!data)
				error("Amiga MacVenture: Could not allocate initial world");
			saveGameRes->read(data, saveGameRes->size());
			delete saveGameRes;
			saveGameRes = new Common::MemoryReadStream(data, required, DisposeAfterUse::YES);
		}
	}
	_saveGame = new SaveGame(_engine, saveGameRes);
	if (!_saveGame->isValid())
		error("WORLD: Invalid initial game configuration");

	calculateObjectRelations();

	delete saveGameRes;
	saveGameFile.close();
}

uint32 World::getObjAttr(ObjID objID, uint32 attrID) {
	uint res;
	const GlobalSettings &settings = _engine->getGlobalSettings();
	if (objID >= settings._numObjects || attrID >= settings._attrIndices.size())
		error("WORLD: Invalid object attribute");
	uint32 index = settings._attrIndices[attrID];
	if (!(index & 0x80)) { // It's not a constant
		res = _saveGame->getAttr(objID, index);
	} else {
		index &= 0x7F;
		if (_engine->isAmiga() && objID >= _objectConstants->getItemCount())
			return 0;
		Common::ScopedPtr<Common::SeekableReadStream> objStream(_objectConstants->getItem(objID));
		if (objStream->size() == 0) {
			return 0;
		}
		if (uint64(index) * 2 + 2 > uint64(objStream->size())) {
			if (_engine->isAmiga())
				return 0;
			error("WORLD: Truncated constant attribute");
		}
		// Look for the right attribute inside the object
		objStream->skip(index * 2);
		res = objStream->readByte() << 8;
		res |= objStream->readByte();
	}
	res &= _engine->getGlobalSettings()._attrMasks[attrID];
	res >>= _engine->getGlobalSettings()._attrShifts[attrID];
	if (res & 0x8000)
		res = -((int)((res ^ 0xffff) + 1));
	debugC(5, kMVDebugMain, "Attribute %x from object %x is %x", attrID, objID, res);
	return res;
}

void World::setObjAttr(ObjID objID, uint32 attrID, Attribute value) {
	Attribute oldLogical = getObjAttr(objID, attrID);
	const uint32 idx = _engine->getGlobalSettings()._attrIndices[attrID];
	if (idx & 0x80) {
		if (_engine->isAmiga()) {
			// A constant store still has the low-attribute observer boundary.
			if (attrID < kAttrOtherDoor)
				_engine->enqueueObject(kUpdateObject, objID);
			return;
		}
		error("WORLD: Cannot write a constant attribute");
	}
	if (_engine->isAmiga() && attrID == kAttrParentObject && !isValidParentChange(objID, value)) {
		warning("MacVenture: Rejected cyclic or invalid parent change");
		return;
	}

	if (attrID == kAttrParentObject)
		setParent(objID, value);

	if (attrID < kAttrOtherDoor)
		_engine->enqueueObject(kUpdateObject, objID);

	value <<= _engine->getGlobalSettings()._attrShifts[attrID];
	value &= _engine->getGlobalSettings()._attrMasks[attrID];
	Attribute oldVal = _saveGame->getAttr(objID, idx);
	oldVal &= ~_engine->getGlobalSettings()._attrMasks[attrID];
	_saveGame->setAttr(idx, objID, (value | oldVal));
	_engine->gameChanged();
	_engine->checkDejaVuAchievementObjectChange(objID, attrID, oldLogical, getObjAttr(objID, attrID));
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("world.attr.set", "obj=%u attr=%u old=%u new=%u stored=0x%04x", objID, attrID, oldLogical, getObjAttr(objID, attrID), (uint)(value | oldVal));
#endif
}

bool MacVenture::World::isObjActive(ObjID obj) {
	ObjID destObj = _engine->getDestObject();
	Common::Point p = _engine->getDeltaPoint();
	ControlAction selectedControl = _engine->getExecutingControl();
	const bool windowTarget = selectedControl == kMoveObject &&
							  ((destObj >= 0xfffc && destObj <= 0xffff) ||
							   (_engine->isAmiga() && _engine->isDejaVu2() && (destObj == 0xfffb || destObj == 0xfff7)));
	if (!getAncestor(obj)) {
		return false; // If our ancestor is the garbage (obj 0), we're inactive
	}
	if (_engine->getInvolvedObjects(selectedControl) >= 2 && destObj > 0 && !windowTarget && !getAncestor(destObj)) {
		return false;
	}
	if (selectedControl != kMoveObject) {
		return true; // We only need one
	}
	// Handle move object
	if (!isObjDraggable(obj)) {
		return false; // We can't move it
	}
	if (getObjAttr(1, kAttrParentObject) != destObj) {
		return true; // if the target is not the player's parent, we can go
	}
	if (_engine->isAmiga() && _engine->isDejaVu2())
		return _engine->isAmigaMovePositionAllowed(obj, p);
	return translatedRectIntersects(_engine->getObjBounds(obj), p, Common::Rect(kScreenWidth, kScreenHeight));
}

ObjID World::getAncestor(ObjID objID) {
	ObjID root = getObjAttr(1, kAttrParentObject);
	while (objID != 0 && objID != 1 && objID != root) {
		objID = getObjAttr(objID, kAttrParentObject);
	}
	return objID;
}

Common::Array<ObjID> World::getFamily(ObjID objID, bool recursive) {
	Common::Array<ObjID> res;
	res.push_back(objID);
	res.push_back(getChildren(objID, recursive));
	return res;
}

Common::Array<ObjID> World::getChildren(ObjID objID, bool recursive) {
	Common::Array<ObjID> res;
	const bool breadthFirst = !recursive && _engine->usesBreadthFirstChildren();
	ObjID child = _relations[objID * 2];
	while (child) {
		res.push_back(child);
		if (!recursive && !breadthFirst)
			res.push_back(getChildren(child, false));
		child = _relations[child * 2 + 1];
	}
	if (breadthFirst) {
		// Append each generation after the preceding one; true selects direct children.
		for (uint i = 0; i < res.size(); ++i)
			res.push_back(getChildren(res[i], true));
	}
	return res;
}

Attribute World::getGlobal(uint32 attrID) {
	if (attrID >= _saveGame->getGlobals().size())
		error("WORLD: Invalid global index");
	return _saveGame->getGlobals()[attrID];
}

void World::setGlobal(uint32 attrID, Attribute value) {
#ifdef MACVENTURE_TRACE_BUILD
	Attribute oldValue = getGlobal(attrID);
#endif
	value = _engine->clampGlobalValue(attrID, value);
	_saveGame->setGlobal(attrID, value);
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("world.global.set", "global=%u old=%u new=%u", attrID, oldValue, getGlobal(attrID));
#endif
}

void World::updateObj(ObjID objID) {
	if (_engine->isAmiga() && (_engine->isDejaVu2() || _engine->isShadowgate())) {
		_engine->forceAmigaMainUpdate(objID);
		return;
	}
	WindowReference win;
	if (getObjAttr(1, kAttrParentObject) == objID) {
		win = kMainGameWindow;
	} else {
		win = _engine->getObjWindow(objID);
	}
	if (win) {
		_engine->focusObjectWindow(objID);
		_engine->runObjQueue();
		_engine->updateWindow(win);
	}
}

void World::captureChildren(ObjID objID) {
	Common::Array<ObjID> captured;
	Common::Array<ObjID> children = getChildren(getObjAttr(objID, 0), true);

	for (auto &child: children) {
		if (objID < child && _engine->getOverlapPercent(child, objID) >= 40) {
			if (_engine->isAmiga())
				setObjAttr(child, 0, objID);
			else
				captured.push_back(child);
		}
	}
	while (captured.size()) {
		ObjID popped = captured.back();
		captured.pop_back();
		setObjAttr(popped, 0, objID);
	}
}

void World::releaseChildren(ObjID objID) {
	Common::Array<ObjID> children = getChildren(objID, 1);
	ObjID parent = getObjAttr(objID, 0);
	for (auto &child: children)
		setObjAttr(child, 0, parent);
}

Common::String World::getText(ObjID objID, ObjID source, ObjID target) {
	if (objID & 0x8000) {
#ifdef MACVENTURE_TRACE_BUILD
		_engine->traceRuntime("world.text.get", "text=%u source=%u target=%u userInput=1", objID, source, target);
#endif
		return _engine->getUserInput();
	}
	TextAsset text = TextAsset(_engine, objID, source, target, _gameText, _engine->isOldText(), _engine->getDecodingHuffman());

	Common::String decoded = *text.decode();
#ifdef MACVENTURE_TRACE_BUILD
	_engine->traceRuntime("world.text.get", "text=%u source=%u target=%u decoded=\"%s\"", objID, source, target, decoded.c_str());
#endif
	return decoded;
}


bool World::isObjDraggable(ObjID objID) {
	return (getObjAttr(objID, kAttrInvisible) == 0 &&
			getObjAttr(objID, kAttrUnclickable) == 0 &&
			getObjAttr(objID, kAttrUndraggable) == 0);
}

void World::calculateObjectRelations() {
	_relations.clear();
	ObjID val, next;
	uint32 numObjs = _engine->getGlobalSettings()._numObjects;
	const AttributeGroup &parents = *_saveGame->getGroup(0);
	for (uint i = 0; i < numObjs * 2; i++) {
		_relations.push_back(0);
	}
	for (uint i = numObjs - 1; i > 0; i--) {
		val = parents[i];
		next = _relations[val * 2];
		if (next) {
			_relations[i * 2 + 1] = next;
		}
		_relations[val * 2] = i;
	}
}

bool World::isValidParentChange(ObjID child, ObjID newParent) const {
	const uint count = _relations.size() / 2;
	if (child >= count || newParent >= count)
		return false;
	if (!child)
		return !newParent;
	ObjID current = newParent;
	for (uint visited = 0; visited < count; ++visited) {
		if (current == child)
			return false;
		if (!current)
			return true;
		current = _saveGame->getAttr(current, kAttrParentObject);
		if (current >= count)
			return false;
	}
	return false;
}

void World::setParent(ObjID child, ObjID newParent) {
	if (child >= _relations.size() / 2 || newParent >= _relations.size() / 2)
		error("WORLD: Invalid parent index");
	ObjID old = _saveGame->getAttr(child, kAttrParentObject);
	if (newParent == child)
		return;

	ObjID oldNdx = old * 2;
	old = _relations[oldNdx];
	while (old != child) {
		oldNdx = (old * 2) + 1;
		old = _relations[oldNdx];
	}
	_relations[oldNdx] = _relations[(old * 2) + 1];
	oldNdx = newParent * 2;
	old = _relations[oldNdx];
	while (old && old <= child) {
		oldNdx = (old * 2) + 1;
		old = _relations[oldNdx];
	}
	_relations[child * 2 + 1] = old;
	_relations[oldNdx] = child;
}

void World::loadGameFrom(SaveGame *snapshot) {
	assert(snapshot && snapshot->isValid());
	delete _saveGame;
	_saveGame = snapshot;
	_engine->setConsoleText(_saveGame->getText());
	calculateObjectRelations();
}

void World::saveGameInto(Common::OutSaveFile *file) {
	_saveGame->saveInto(_engine, file);
}

// SaveGame
SaveGame::SaveGame(MacVentureEngine *engine, Common::SeekableReadStream *res) : _valid(false) {
	const GlobalSettings &settings = engine->getGlobalSettings();
	const uint64 words = uint64(settings._numGroups) * settings._numObjects + settings._numGlobals;
	if (!res || !settings._numGroups || settings._numObjects < 2 || res->pos() < 0 ||
		res->size() < res->pos() || words * 2 > uint64(res->size() - res->pos()))
		return;
	loadGroups(engine, res);
	loadGlobals(engine, res);
	const AttributeGroup &parents = _groups[0];
	Common::Array<byte> visited;
	visited.resize(parents.size());
	for (uint i = 0; i < visited.size(); ++i) {
		visited[i] = 0;
		if (parents[i] >= parents.size())
			return;
	}
	if (parents[0] != 0)
		return;
	visited[0] = 2;
	for (uint i = 1; i < parents.size(); ++i) {
		uint current = i;
		while (!visited[current]) {
			visited[current] = 1;
			current = parents[current];
		}
		if (visited[current] == 1)
			return;
		current = i;
		while (visited[current] == 1) {
			visited[current] = 2;
			current = parents[current];
		}
	}
	// Original initial-state files may end directly after the world words.
	if (res->pos() == res->size()) {
		_valid = !res->err();
		return;
	}
	for (uint32 i = 0; i <= 1024 * 1024 && res->pos() < res->size(); ++i) {
		const byte value = res->readByte();
		if (!value) {
			_valid = !res->err();
			return;
		}
		_text += char(value);
	}
}

SaveGame::~SaveGame() {
}


Attribute SaveGame::getAttr(ObjID objID, uint32 attrID) {
	if (attrID >= _groups.size() || objID >= _groups[attrID].size())
		error("WORLD: Invalid saved attribute");
	return _groups[attrID][objID];
}

void SaveGame::setAttr(uint32 attrID, ObjID objID, Attribute value) {
	if (attrID >= _groups.size() || objID >= _groups[attrID].size())
		error("WORLD: Invalid saved attribute");
	_groups[attrID][objID] = value;
}

const Common::Array<AttributeGroup> &MacVenture::SaveGame::getGroups() {
	return _groups;
}

const AttributeGroup *SaveGame::getGroup(uint32 groupID) {
	assert(groupID < _groups.size());
	return &(_groups[groupID]);
}

void SaveGame::setGlobal(uint32 attrID, Attribute value) {
	if (attrID >= _globals.size())
		error("WORLD: Invalid global index");
	_globals[attrID] = value;
}

const Common::Array<uint16> &SaveGame::getGlobals() {
	return _globals;
}

const Common::String &SaveGame::getText() {
	return _text;
}

void SaveGame::saveInto(MacVentureEngine *engine, Common::OutSaveFile *file) {
	// Save attibutes
	Common::Array<AttributeGroup>::const_iterator itg;
	for (itg = _groups.begin(); itg != _groups.end(); itg++) {
		Common::Array<Attribute>::const_iterator ita;
		for (ita = itg->begin(); ita != itg->end(); ita++) {
			file->writeUint16BE((*ita));
		}
	}
	// Save globals
	Common::Array<uint16>::const_iterator global;
	for (global = _globals.begin(); global != _globals.end(); global++) {
		file->writeUint16BE((*global));
	}
	// Save text
	_text = engine->getConsoleText();
	file->writeString(_text);
	file->writeByte(0);
}

void SaveGame::loadGroups(MacVentureEngine *engine, Common::SeekableReadStream *res) {
	GlobalSettings settings = engine->getGlobalSettings();
	for (int i = 0; i < settings._numGroups; ++i) {
		AttributeGroup g;
		for (int j = 0; j < settings._numObjects; ++j) {
			g.push_back(res->readUint16BE());
		}

		_groups.push_back(g);
	}
}

void SaveGame::loadGlobals(MacVentureEngine *engine, Common::SeekableReadStream *res) {
	GlobalSettings settings = engine->getGlobalSettings();
	for (int i = 0; i < settings._numGlobals; ++i) {
		_globals.push_back(res->readUint16BE());
	}
}



} // End of namespace MacVenture
