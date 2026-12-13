/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "scumm/he/treasurehunt.h"

#include "common/config-manager.h"
#include "common/crc.h"
#include "common/events.h"
#include "common/formats/json.h"
#include "common/memstream.h"
#include "common/savefile.h"
#include "common/system.h"
#include "common/translation.h"
#include "engines/ce_achievements.h"
#include "engines/ce_test_cli.h"
#include "engines/metaengine.h"
#include "graphics/surface.h"
#include "gui/message.h"
#include "scumm/he/animation_he.h"
#include "scumm/treasurehunt_detection.h"

namespace Scumm {

namespace {
const uint32 kBundleMagic = MKTAG('C', 'E', 'T', 'H');
const uint32 kBundleVersion = 1;
const uint32 kMaxSaveSize = 64 * 1024 * 1024;
const uint32 kMaxNativeFileSize = 8 * 1024 * 1024;
const int kHuntMenuRoom = 48;
const int kHuntMenuScript = 2078;
const char *const kNativeSuffixes[] = {"bca", "tha", "thb", "thc", "thd"};

Common::String resumeSession(const Common::String &target) {
	Common::CEAchievementService &service = Common::CEAchievements();
	const Common::String active = service.getCurrentPlaythroughForTarget(target);
	return active.empty() ? service.getLauncherPlaythroughForTarget(target) : active;
}

bool readNativeFile(Common::SaveFileManager *manager, const Common::String &name,
					bool &present, Common::Array<byte> &data) {
	present = !manager->listSavefiles(name).empty();
	data.clear();
	if (!present)
		return true;
	Common::ScopedPtr<Common::InSaveFile> stream(manager->openForLoading(name));
	if (!stream || stream->size() < 0 || stream->size() > kMaxNativeFileSize)
		return false;
	data.resize(stream->size());
	return stream->read(data.data(), data.size()) == data.size() && !stream->err();
}

/** Stage a complete file before replacing its previous contents. */
bool replaceNativeFile(Common::SaveFileManager *manager, const Common::String &name,
					   const byte *data, uint32 size, bool failPublish = false) {
	const Common::String stage = name + ".ce-stage";
	const Common::String previous = name + ".ce-previous";
	if (!manager->listSavefiles(stage).empty() || !manager->listSavefiles(previous).empty())
		return false;
	Common::OutSaveFile *out = manager->openForSaving(stage);
	if (!out)
		return false;
	out->write(data, size);
	out->finalize();
	const bool good = !out->err();
	delete out;
	if (!good) {
		manager->removeSavefile(stage);
		return false;
	}
	const bool existed = !manager->listSavefiles(name).empty();
	if (existed && !manager->renameSavefile(name, previous)) {
		manager->removeSavefile(stage);
		return false;
	}
	if (failPublish || !manager->renameSavefile(stage, name)) {
		// A failed copy may have created a partial destination. The original
		// remains in previous until rollback has actually succeeded.
		if (existed) {
			if (manager->renameSavefile(previous, name))
				manager->removeSavefile(stage);
		} else {
			manager->removeSavefile(name);
			manager->removeSavefile(stage);
		}
		return false;
	}
	if (existed)
		manager->removeSavefile(previous);
	return true;
}
} // namespace

ScummEngineTreasureHunt::ScummEngineTreasureHunt(OSystem *syst, const DetectorResult &dr)
	: ScummEngine_v99he(syst, dr), _disc(Common::String(dr.fp.pattern).hasSuffixIgnoreCase("-Disc2") ? 2 : 1) {
	TreasureHuntInstallation installation;
	if (installation.open(Common::FSNode(ConfMan.getPath("path")))) {
		SearchMan.addDirectory("treasure-disc", installation.discs[_disc - 1], 10, 3);
		SearchMan.addDirectory("treasure-movies", TreasureHuntInstallation::child(installation.discs[_disc - 1], "data"), 11, 2);
	}
	_handoffStarting = ConfMan.hasKey("ce_treasure_handoff_disc", Common::ConfigManager::kTransientDomain);
	const bool sameSession = ConfMan.get("ce_treasure_session") == resumeSession(_targetName);
	const Common::String player = _handoffStarting ? ConfMan.get("ce_treasure_handoff_player", Common::ConfigManager::kTransientDomain)
								  : sameSession    ? ConfMan.get("ce_treasure_player")
												   : Common::String();
	ConfMan.set("StartupPlayerName", player);
	if (!ConfMan.hasKey("save_slot")) {
		if (_handoffStarting) {
			_pendingHunt = ConfMan.getInt("ce_treasure_handoff_hunt", Common::ConfigManager::kTransientDomain);
			_pendingDestination = ConfMan.getInt("ce_treasure_handoff_destination", Common::ConfigManager::kTransientDomain);
		} else if (sameSession) {
			_pendingHunt = ConfMan.getInt("ce_treasure_pending_hunt");
			_pendingDestination = ConfMan.getInt("ce_treasure_pending_destination");
		}
	}
}

void ScummEngineTreasureHunt::scummLoop(int delta) {
	ScummEngine_v99he::scummLoop(delta);
	if (_handoffStarting && _currentScript == 0xFF && !_saveLoadFlag && _moviePlay->getCurFrame() == -1 &&
		_userPut > 0 && !playerName().empty() && (_currentRoom == kHuntMenuRoom || canSaveGameStateCurrently())) {
		rememberProgress(_disc, playerName());
		_handoffStarting = false;
		for (const char *key : {"ce_treasure_handoff_disc", "ce_treasure_handoff_player", "ce_treasure_handoff_session",
								"ce_treasure_handoff_hunt", "ce_treasure_handoff_destination"})
			ConfMan.removeKey(key, Common::ConfigManager::kTransientDomain);
	}
	if (!_pendingHunt || _currentRoom != kHuntMenuRoom || _userPut <= 0 || _cursor.state <= 0 ||
		_currentScript != 0xFF || _saveLoadFlag || _moviePlay->getCurFrame() != -1)
		return;

	// Resume the already selected hunt through its native menu action after the
	// new interpreter has initialized its player and disc-specific resources.
	int object = 0;
	if (_disc == 1 && _pendingHunt == 1)
		object = 527;
	else if (_disc == 1 && _pendingHunt == 2)
		object = 528;
	else if (_disc == 2 && _pendingHunt == 4)
		object = 529;
	else if (_disc == 2 && _pendingHunt == 8)
		object = 530;
	const int localScript = kHuntMenuScript - _numGlobalScripts;
	if (!object || _pendingDestination <= 0 || _pendingDestination >= _numRooms ||
		localScript < 0 || localScript >= (int)ARRAYSIZE(_localScriptOffsets) ||
		!_localScriptOffsets[localScript])
		return;
	_pendingHunt = 0;
	ConfMan.removeKey("ce_treasure_pending_hunt", _targetName);
	ConfMan.removeKey("ce_treasure_pending_destination", _targetName);
	ConfMan.flushToDisk();
	int args[NUM_SCRIPT_LOCAL] = {};
	args[0] = object;
	args[1] = _pendingDestination;
	runScript(kHuntMenuScript, false, false, args);
}

int ScummEngineTreasureHunt::preferredDisc(const Common::String &target) {
	if (ConfMan.hasKey("ce_treasure_handoff_disc", Common::ConfigManager::kTransientDomain) &&
		ConfMan.get("ce_treasure_handoff_session", Common::ConfigManager::kTransientDomain) == resumeSession(target))
		return ConfMan.getInt("ce_treasure_handoff_disc", Common::ConfigManager::kTransientDomain) == 2 ? 2 : 1;
	if (ConfMan.get("ce_treasure_session", target) != resumeSession(target))
		return 1;
	return ConfMan.getInt("ce_treasure_disc", target) == 2 ? 2 : 1;
}

void ScummEngineTreasureHunt::rememberProgress(int disc, const Common::String &player) {
	ConfMan.setInt("ce_treasure_disc", disc);
	ConfMan.set("ce_treasure_player", player);
	ConfMan.set("ce_treasure_session", Common::CEAchievements().getCurrentPlaythroughForTarget(_targetName));
	ConfMan.flushToDisk();
}

bool ScummEngineTreasureHunt::validPlayer(const Common::String &player) {
	if (player.empty() || player.size() > 64 || player == "." || player == "..")
		return false;
	for (const unsigned char c : player) {
		if (c < 32 || strchr("\\/:*?\"<>|[]", c))
			return false;
	}
	return true;
}

Common::String ScummEngineTreasureHunt::playerName() {
	if (!_scummVars || _numVariables <= 293 || !_scummVars[293])
		return Common::String();
	const byte *name = getStringAddress(_scummVars[293]);
	if (!name)
		return Common::String();
	const Common::String player((const char *)name);
	return validPlayer(player) ? player : Common::String();
}

bool ScummEngineTreasureHunt::canLoadGameStateCurrently(Common::U32String *msg) {
	if (!_setupIsComplete || _transitionPending || _saveLoadFlag || _currentScript != 0xFF ||
		vm.cutSceneStackPointer || _moviePlay->getCurFrame() != -1)
		return false;
	for (int i = 0; i < 17; ++i) {
		if (_hInFileTable[i] || _hOutFileTable[i])
			return false;
	}
	return true;
}

bool ScummEngineTreasureHunt::canSaveGameStateCurrently(Common::U32String *msg) {
	if (!canLoadGameStateCurrently() || _currentScript != 0xFF || _userPut <= 0 ||
		_cursor.state <= 0 || vm.cutSceneStackPointer || _moviePlay->getCurFrame() != -1 || playerName().empty())
		return false;
	// Application screens and transitions have no stable gameplay snapshot.
	const int applicationRooms[] = {0, 1, 2, 3, 28, 29, 46, 47, 48, 49, 50, 57, 58, 62};
	for (const int room : applicationRooms) {
		if (_currentRoom == room)
			return false;
	}
	for (int i = 0; i < 17; ++i) {
		if (_hInFileTable[i] || _hOutFileTable[i])
			return false;
	}
	return true;
}

bool ScummEngineTreasureHunt::canSaveAutosaveCurrently() {
	return !isPaused() && canSaveGameStateCurrently();
}

void ScummEngineTreasureHunt::noteConfigWrite(const char *section, const char *option, const char *value) {
	if (!strcmp(section, "Switcher") && !strcmp(option, "SwitchActiveDisk")) {
		if (!strcmp(value, "Blue'sTreasureHunt-Disc1"))
			_requestedDisc = 1;
		else if (!strcmp(value, "Blue'sTreasureHunt-Disc2"))
			_requestedDisc = 2;
	} else if (!strcmp(option, "StartupPlayerName") && validPlayer(value)) {
		_requestedPlayer = value;
	}
}

bool ScummEngineTreasureHunt::queueHandoff(int disc, int slot, const Common::String &player) {
	TreasureHuntInstallation installation;
	if (_transitionPending || (disc != 1 && disc != 2) ||
		!validPlayer(player) || takeTestFault("handoff") || !installation.open(Common::FSNode(ConfMan.getPath("path"))))
		return false;
	const int destination = slot < 0 && _currentScript != 0xFF &&
									vm.slot[_currentScript].number == kHuntMenuScript
								? vm.localvar[_currentScript][1]
								: 0;
	if (slot < 0 && (destination <= 0 || destination >= _numRooms))
		return false;
	const int hunt = slot < 0 && _scummVars && _numVariables > 291 ? _scummVars[291] : 0;
	if (slot < 0 && !((disc == 1 && (hunt == 1 || hunt == 2)) || (disc == 2 && (hunt == 4 || hunt == 8))))
		return false;
	_transitionPending = true;
	ConfMan.setInt("ce_treasure_handoff_disc", disc, Common::ConfigManager::kTransientDomain);
	ConfMan.setInt("ce_treasure_handoff_hunt", hunt, Common::ConfigManager::kTransientDomain);
	ConfMan.setInt("ce_treasure_handoff_destination", destination, Common::ConfigManager::kTransientDomain);
	ConfMan.set("ce_treasure_handoff_player", player, Common::ConfigManager::kTransientDomain);
	ConfMan.set("ce_treasure_handoff_session", resumeSession(_targetName), Common::ConfigManager::kTransientDomain);
	ChainedGamesMan.push(_targetName, slot);
	Common::Event event;
	event.type = Common::EVENT_RETURN_TO_LAUNCHER;
	_system->getEventManager()->pushEvent(event);
	return true;
}

void ScummEngineTreasureHunt::quitGameFromScript() {
	if (_requestedDisc && _requestedDisc != _disc) {
		if (!queueHandoff(_requestedDisc, -1, _requestedPlayer.empty() ? playerName() : _requestedPlayer)) {
			_lastHandoffFailed = true;
			_requestedDisc = 0;
			GUI::MessageDialog dialog(_("Unable to switch discs. Your current game and saved progress have been kept."));
			runDialog(dialog);
		}
		return;
	}
	quitGame();
}

bool ScummEngineTreasureHunt::collectBundle(SaveBundle &bundle) {
	bundle.disc = _disc;
	bundle.autosave = _savingAutosave;
	bundle.player = playerName();
	if (bundle.player.empty())
		return false;
	for (int i = 0; i < 5; ++i) {
		const Common::String name = _targetName + "-" + bundle.player + "." + kNativeSuffixes[i];
		if (!readNativeFile(_saveFileMan, name, bundle.files[i].present, bundle.files[i].data))
			return false;
	}
	return true;
}

void ScummEngineTreasureHunt::writeBundle(Common::SeekableWriteStream &stream, const SaveBundle &bundle) {
	const uint32 start = stream.pos();
	stream.writeByte(bundle.disc);
	stream.writeByte(bundle.autosave ? 1 : 0);
	stream.writeUint16LE(bundle.player.size());
	stream.write(bundle.player.c_str(), bundle.player.size());
	for (const auto &file : bundle.files) {
		stream.writeByte(file.present ? 1 : 0);
		stream.writeUint32LE(file.data.size());
		stream.write(file.data.data(), file.data.size());
	}
	const uint32 length = stream.pos() - start;
	Common::MemoryWriteStreamDynamic &memory = static_cast<Common::MemoryWriteStreamDynamic &>(stream);
	const uint32 checksum = Common::CRC32().crcFast(memory.getData(), stream.pos());
	stream.writeUint32BE(kBundleMagic);
	stream.writeUint32LE(kBundleVersion);
	stream.writeUint32LE(length);
	stream.writeUint32LE(checksum);
}

bool ScummEngineTreasureHunt::readBundle(Common::SeekableReadStream &stream, SaveBundle &bundle) {
	const int64 size = stream.size();
	if (size < 60 || size > kMaxSaveSize || !stream.seek(size - 16))
		return false;
	if (stream.readUint32BE() != kBundleMagic || stream.readUint32LE() != kBundleVersion)
		return false;
	const uint32 length = stream.readUint32LE();
	const uint32 checksum = stream.readUint32LE();
	if (length < 29 || length > size - 60)
		return false;
	Common::Array<byte> body;
	body.resize(size - 16);
	stream.seek(0);
	if (stream.read(body.data(), body.size()) != body.size() ||
		Common::CRC32().crcFast(body.data(), body.size()) != checksum)
		return false;
	Common::MemoryReadStream data(body.data() + body.size() - length, length);
	bundle.disc = data.readByte();
	const int flags = data.readByte();
	bundle.autosave = flags == 1;
	const uint16 playerSize = data.readUint16LE();
	if ((bundle.disc != 1 && bundle.disc != 2) || flags > 1 || !playerSize || playerSize > 64 || playerSize > data.size() - data.pos())
		return false;
	char player[65];
	data.read(player, playerSize);
	player[playerSize] = 0;
	bundle.player = Common::String(player, playerSize);
	if (!validPlayer(bundle.player))
		return false;
	for (auto &file : bundle.files) {
		const int present = data.readByte();
		const uint32 fileSize = data.readUint32LE();
		if (present > 1 || fileSize > kMaxNativeFileSize || fileSize > data.size() - data.pos() || (!present && fileSize))
			return false;
		file.present = present != 0;
		file.data.resize(fileSize);
		if (data.read(file.data.data(), fileSize) != fileSize)
			return false;
	}
	return !data.err() && data.pos() == data.size();
}

int ScummEngineTreasureHunt::savedDisc(const Common::String &target, int slot, bool *autosave) {
	if (slot < 0 || slot > 99)
		return 0;
	Common::ScopedPtr<Common::InSaveFile> stream(g_system->getSavefileManager()->openForLoading(makeSavegameName(target, slot, false)));
	SaveBundle bundle;
	if (!stream || !readBundle(*stream, bundle))
		return 0;
	if (autosave)
		*autosave = bundle.autosave;
	return bundle.disc;
}

bool ScummEngineTreasureHunt::restoreBundle(const SaveBundle &bundle, SaveBundle *previousBundle) {
	NativeFile previous[5];
	Common::String names[5];
	bool changed[5] = {};
	for (int i = 0; i < 5; ++i) {
		names[i] = _targetName + "-" + bundle.player + "." + kNativeSuffixes[i];
		if (!readNativeFile(_saveFileMan, names[i], previous[i].present, previous[i].data))
			return false;
		changed[i] = previous[i].present != bundle.files[i].present || previous[i].data != bundle.files[i].data;
	}
	if (previousBundle) {
		previousBundle->disc = _disc;
		previousBundle->player = bundle.player;
		for (int i = 0; i < 5; ++i)
			previousBundle->files[i] = previous[i];
	}
	// Preserve superseded native checkpoints; never merge players or discard history.
	uint recovery = 0;
	for (; recovery < 10000; ++recovery) {
		const Common::String pattern = Common::String::format("%s-ce-recovery-%u-*", _targetName.c_str(), recovery);
		if (_saveFileMan->listSavefiles(pattern).empty())
			break;
	}
	if (recovery == 10000)
		return false;
	for (int i = 0; i < 5; ++i) {
		if (changed[i] && previous[i].present) {
			const Common::String backup = Common::String::format("%s-ce-recovery-%u-%s.%s", _targetName.c_str(), recovery, bundle.player.c_str(), kNativeSuffixes[i]);
			if (!replaceNativeFile(_saveFileMan, backup, previous[i].data.data(), previous[i].data.size()))
				return false;
		}
	}
	for (int i = 0; i < 5; ++i) {
		if (!changed[i])
			continue;
		const auto &file = bundle.files[i];
		const bool fail = takeTestFault("progress");
		const bool good = file.present ? replaceNativeFile(_saveFileMan, names[i], file.data.data(), file.data.size(), fail) : !fail && _saveFileMan->removeSavefile(names[i]);
		if (!good) {
			for (int j = 0; j <= i; ++j) {
				if (!changed[j])
					continue;
				if (previous[j].present)
					replaceNativeFile(_saveFileMan, names[j], previous[j].data.data(), previous[j].data.size());
				else
					_saveFileMan->removeSavefile(names[j]);
			}
			return false;
		}
	}
	return true;
}

Common::Error ScummEngineTreasureHunt::saveGameState(int slot, const Common::String &description, bool autosave) {
	if (slot < 0 || slot > 99 || (autosave ? slot != 0 : slot == 0) ||
		!canSaveGameStateCurrently() || (autosave && !canSaveAutosaveCurrently()))
		return Common::kWritingFailed;
	_saveLoadFlag = 1;
	_savingAutosave = autosave;
	SaveBundle bundle;
	if (!collectBundle(bundle)) {
		_savingAutosave = false;
		_saveLoadFlag = 0;
		return Common::kWritingFailed;
	}
	PauseToken pause = pauseEngine();
	_saveLoadDescription = description;
	Common::MemoryWriteStreamDynamic data(DisposeAfterUse::YES);
	const bool saved = saveState(&data);
	if (saved)
		writeBundle(data, bundle);
	_savingAutosave = false;
	const Common::String name = makeSavegameName(slot, false);
	if (!saved || data.err() || data.size() > kMaxSaveSize || !replaceNativeFile(_saveFileMan, name, data.getData(), data.size(), takeTestFault("snapshot"))) {
		_saveLoadFlag = 0;
		return Common::kWritingFailed;
	}
	rememberProgress(_disc, bundle.player);
	Common::CEAchievements().recordSaveCreated(name, slot, description);
	_saveLoadFlag = 0;
	return Common::kNoError;
}

Common::Error ScummEngineTreasureHunt::loadGameState(int slot) {
	Common::ScopedPtr<Common::InSaveFile> stream(_saveFileMan->openForLoading(makeSavegameName(slot, false)));
	SaveBundle bundle;
	if (slot < 0 || slot > 99 || !canLoadGameStateCurrently() || !stream || !readBundle(*stream, bundle))
		return Common::kReadingFailed;
	if (bundle.disc != _disc) {
		const bool queued = queueHandoff(bundle.disc, slot, bundle.player);
		_lastHandoffFailed = !queued;
		return queued ? Common::kNoError : Common::kReadingFailed;
	}
	requestLoad(slot);
	return Common::kNoError;
}

bool ScummEngineTreasureHunt::loadState(int slot, bool compat, Common::String &fileName) {
	if (slot == 255)
		return ScummEngine_v99he::loadState(slot, compat, fileName);
	if (slot < 0 || slot > 99)
		return false;
	_lastLoadFailed = true;
	Common::ScopedPtr<Common::InSaveFile> stream(_saveFileMan->openForLoading(makeSavegameName(slot, false)));
	SaveBundle bundle;
	if (!stream || !readBundle(*stream, bundle) || bundle.disc != _disc)
		return false;
	// Validate the header/thumbnail/info sections before replacing native files.
	Common::String description;
	Graphics::Surface *thumbnail = nullptr;
	SaveStateMetaInfos infos;
	SaveStateMetaInfos *info = &infos;
	const bool valid = ScummEngine::querySaveMetaInfos(_targetName.c_str(), slot, _game.heversion, description, thumbnail, info);
	if (thumbnail) {
		thumbnail->free();
		delete thumbnail;
	}
	if (!valid)
		return false;
	_restoreImage.resize(stream->size());
	stream->seek(0);
	if (stream->read(_restoreImage.data(), _restoreImage.size()) != _restoreImage.size() || stream->err()) {
		_restoreImage.clear();
		return false;
	}
	stream.reset();
	Common::MemoryReadStream cached(_restoreImage.data(), _restoreImage.size());
	if (!readBundle(cached, bundle) || bundle.disc != _disc) {
		_restoreImage.clear();
		return false;
	}
	SaveBundle previous;
	if (!restoreBundle(bundle, &previous)) {
		_restoreImage.clear();
		return false;
	}
	// The interpreter reads the same validated bytes, not a second disk read that
	// could fail after native progress has been replaced.
	_restoreSlot = slot;
	const bool loaded = ScummEngine_v99he::loadState(slot, compat, fileName);
	_restoreSlot = -1;
	_restoreImage.clear();
	if (!loaded) {
		restoreBundle(previous);
		return false;
	}
	Common::CEAchievements().recordSaveLoaded(fileName, slot);
	_pendingHunt = 0;
	ConfMan.removeKey("ce_treasure_pending_hunt", _targetName);
	ConfMan.removeKey("ce_treasure_pending_destination", _targetName);
	rememberProgress(_disc, bundle.player);
	_requestedDisc = 0;
	_requestedPlayer.clear();
	_lastLoadFailed = false;
	resetAutosaveTimer();
	return true;
}

Common::SeekableReadStream *ScummEngineTreasureHunt::openSaveFileForReading(int slot, bool compat, Common::String &fileName) {
	if (slot == _restoreSlot && !_restoreImage.empty()) {
		fileName = makeSavegameName(slot, false);
		return new Common::MemoryReadStream(_restoreImage.data(), _restoreImage.size());
	}
	return ScummEngine_v99he::openSaveFileForReading(slot, compat, fileName);
}

bool ScummEngineTreasureHunt::takeTestFault(const char *phase) {
	if (!CETestCLI::active() || _testFault != phase)
		return false;
	if (_testFaultAfter > 0) {
		--_testFaultAfter;
		return false;
	}
	_testFault.clear();
	++_testFaultsConsumed;
	return true;
}

Common::SeekableWriteStream *ScummEngineTreasureHunt::openSaveFileForWriting(int slot, bool compat, Common::String &fileName) {
	if (slot != 255 && (slot < 0 || slot > 99 || (slot == 0 && !_savingAutosave)))
		return nullptr;
	return ScummEngine_v99he::openSaveFileForWriting(slot, compat, fileName);
}

Common::JSONValue *ScummEngineTreasureHunt::testCLIState() {
	Common::JSONValue *state = ScummEngine_v99he::testCLIState();
	if (state->isObject()) {
		Common::JSONObject object;
		for (const auto &entry : state->asObject())
			object[entry._key] = new Common::JSONValue(*entry._value);
		object["disc"] = new Common::JSONValue((long long)_disc);
		object["transition_pending"] = new Common::JSONValue(_transitionPending);
		object["handoff_resume_pending"] = new Common::JSONValue(_pendingHunt != 0);
		object["can_save"] = new Common::JSONValue(canSaveGameStateCurrently());
		object["can_autosave"] = new Common::JSONValue(canSaveAutosaveCurrently());
		object["current_script"] = new Common::JSONValue((long long)_currentScript);
		object["cutscene_depth"] = new Common::JSONValue((long long)vm.cutSceneStackPointer);
		object["movie_frame"] = new Common::JSONValue((long long)_moviePlay->getCurFrame());
		object["player_available"] = new Common::JSONValue(!playerName().empty());
		object["player"] = new Common::JSONValue(playerName());
		object["last_load_failed"] = new Common::JSONValue(_lastLoadFailed);
		object["last_handoff_failed"] = new Common::JSONValue(_lastHandoffFailed);
		object["test_faults_consumed"] = new Common::JSONValue((long long)_testFaultsConsumed);
		object["manual_slot_zero"] = new Common::JSONValue(getMetaEngine()->isSaveSlotAllowed(_targetName.c_str(), 0));
		Common::JSONValue *result = new Common::JSONValue(object);
		delete state;
		return result;
	}
	return state;
}

Common::JSONValue *ScummEngineTreasureHunt::testCLICommand(Common::JSONValue &request) {
	if (!CETestCLI::active())
		return CETestCLI::unsupported();
	if (CETestCLI::stringField(request, "cmd") == "input" &&
		CETestCLI::stringField(request, "action") == "treasure_io_fault") {
		const Common::String phase = CETestCLI::stringField(request, "phase");
		const int after = CETestCLI::intField(request, "after", 0);
		if ((phase != "snapshot" && phase != "progress" && phase != "handoff") || after < 0 || after > 4)
			return CETestCLI::error("invalid_fault_phase");
		_testFault = phase;
		_testFaultAfter = after;
		return CETestCLI::ok();
	}
	if (CETestCLI::stringField(request, "cmd") == "input" &&
		CETestCLI::stringField(request, "action") == "save_policy_metadata") {
		const SaveStateDescriptor autosave = getMetaEngine()->querySaveMetaInfos(_targetName.c_str(), 0);
		Common::JSONObject metadata;
		metadata["ok"] = new Common::JSONValue(true);
		metadata["valid"] = new Common::JSONValue(autosave.isValid());
		metadata["description"] = new Common::JSONValue(autosave.getDescription());
		metadata["automatic"] = new Common::JSONValue(autosave.isAutosave());
		metadata["protected"] = new Common::JSONValue(autosave.getWriteProtectedFlag());
		metadata["deletable"] = new Common::JSONValue(autosave.getDeletableFlag());
		return new Common::JSONValue(metadata);
	}
	if (CETestCLI::stringField(request, "cmd") != "input" ||
		CETestCLI::stringField(request, "action") != "save_policy_probe")
		return Engine::testCLICommand(request);
	const int slot = CETestCLI::intField(request, "slot");
	if (slot != -1 && slot != 0 && slot != 1 && slot != 99 && slot != 100)
		return CETestCLI::error("invalid_probe_slot");
	const Common::String operation = CETestCLI::stringField(request, "operation");
	if (operation != "manual" && operation != "automatic")
		return CETestCLI::error("invalid_probe_operation");
	const Common::Error result = saveGameState(slot, "CE save policy probe", operation == "automatic");
	return result.getCode() == Common::kNoError ? CETestCLI::ok() : CETestCLI::error("save_policy_rejected");
}

} // namespace Scumm
