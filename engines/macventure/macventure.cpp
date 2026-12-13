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
#include "common/formats/json.h"
#include "common/debug-channels.h"
#include "common/debug.h"
#include "common/error.h"
#include "common/config-manager.h"
#include "common/str-enc.h"
#include "common/translation.h"
#include "audio/mixer.h"
#include "engines/advancedDetector.h"
#include "engines/achievements.h"
#include "engines/ce_achievements.h"
#include "engines/ce_test_cli.h"
#include "engines/util.h"
#include "gui/message.h"

#include "macventure/macventure.h"
#include "macventure/amiga_resources.h"
#include "macventure/amiga_original.h"
#include "macventure/amiga_geometry.h"
#include "macventure/amiga_gui.h"
#include "macventure/amiga_engine_data.h"
#include "macventure/wordops.h"

// To move
#include "common/file.h"

namespace MacVenture {

enum {
	kMaxMenuTitleLength = 30
};

enum {
	kFrameDelay = 20
};

enum {
	kDejaVuPoliceTimerGlobal = 6,
	kDejaVuPoliceTimerMaxSafeValue = 5,
	kDejaVuSlotMachineFirstLossScript = 914,
	kDejaVuSlotMachineScript = 915,
	kDejaVuSlotMachineRollMax = 3,
	kDejaVuSlotMachineWinningRoll = 1,
	kDejaVuSewerAlligatorSpawnScript = 970,
	kDejaVuSewerAlligatorRollMax = 2,
	kDejaVuSewerAlligatorSpawnRoll = 1,
	kDejaVuGunScript = 870,
	kDejaVuGunConsumeAmmoScript = 663,
	kDejaVuGunConsumeAmmoStackArgs = 4,
	kDejaVuAmigaSlotMachineFirstLossScript = 913,
	kDejaVuAmigaSlotMachineScript = 914,
	kDejaVuAmigaSewerAlligatorSpawnScript = 956,
	kDejaVuAmigaGunScript = 869,
	kDejaVuAmigaGunConsumeAmmoScript = 662,
	kDejaVuAmigaMoveValidationScript = 769,
	kDejaVuAmigaMuggerScript = 883,
	kDejaVuMoveValidationScript = 771,
	kDejaVuMoveCapacityFailure = 15,
	kDejaVuTrenchCoatObject = 389,
	kDejaVuMuggerScript = 884,
	kDejaVuMuggerCounterGlobal = 24,
	kDejaVuMuggerDeathCounter = 5,
	kDejaVuMuggerMaxSafeCounter = 4,
	kDejaVuMemoryRecoveredScript = 750,
	kDejaVuMemoryRecoveredGlobal = 46,
	kDejaVuPlayerObject = 1,
	kDejaVuInventoryObject = 1,
	kDejaVuRoomOffice = 20,
	kDejaVuRoomYellowCab = 38,
	kDejaVuRoomBlueCab = 44,
	kDejaVuRoomGunPalace = 50,
	kDejaVuCabDestinationWestEnd = 59,
	kDejaVuSafeObject = 241,
	kDejaVuTextBodyOffice = 701,
	kDejaVuTextWakeUp = 1519,
	kDejaVuTextCabArrives = 1624,
	kDejaVuTextShotCabDivider = 1644,
	kDejaVuTextAlligatorShot = 1646,
	kDejaVuTextTrunkOpened = 1685,
	kDejaVuTextWrongDrugChemopapain = 1800,
	kDejaVuTextWrongDrugFatal1 = 1802,
	kDejaVuTextWrongDrugFatal2 = 1804,
	kDejaVuTextWrongDrugOfreeall = 1805,
	kDejaVuTextWrongDrugPentathol = 1807,
	kDejaVuTextAuburnRoad = 1812,
	kDejaVuTextVegetableWarning = 1835,
	kDejaVuTextMissingHardCopy = 1837,
	kDejaVuTextGoodEnding = 1848,
	kDejaVuTextVegetableEnding = 1850,
	kDejaVuTextMurderWeaponConviction1 = 1853,
	kDejaVuTextMurderWeaponConviction2 = 1857,
	kDejaVuTextBadCaseStart = 1860,
	kDejaVuTextBadCaseGun = 1864,
	kDejaVuTextBadCaseEnvelope = 1866,
	kDejaVuTextBadShot = 1867,
	kDejaVuTextBadCaseFinal = 1868,
	kDejaVuTextWhirlpool = 1871,
	kDejaVuTextHardCopy = 1879,
	kDejaVuTextOfficeFileStart = 1040,
	kDejaVuTextOfficeFileEnd = 1042,
	kDejaVuTextDrugFileStart = 1049,
	kDejaVuTextDrugFileEnd = 1055,
	kDejaVuTextMemoryBlockingDrug = 1053,
	kDejaVuTextMercedesMap = 1058,
	kDejaVuTextCarRegistration = 1067,
	kDejaVuTextReceipt = 1068,
	kDejaVuTextPenthousePhoto = 1083,
	kDejaVuTextDiary = 1101,
	kDejaVuTextSlotJackpot = 1751,
	kDejaVuTextMuggerSecondPunch = 1768,
	kDejaVuSyringeObject = 600,
	kDejaVuHolsterObject = 388,
	kDejaVuMurderWeaponObject = 418,
	kDejaVuDiaryObject = 460
};

static const char *kDejaVuCEGame = "deja-vu";
static const char *kDejaVuCEVariant = "macintosh-floppy";
static const char *kDejaVuCabMaskKey = "ce_dejavu_cab_mask";
static const char *kDejaVuOfficeFileMaskKey = "ce_dejavu_office_file_mask";
static const char *kDejaVuDrugFileMaskKey = "ce_dejavu_drug_file_mask";
static const char *kDejaVuChemicalMemoryMaskKey = "ce_dejavu_chemical_memory_mask";
static const char *kDejaVuMercedesClueMaskKey = "ce_dejavu_mercedes_clue_mask";
static const char *kDejaVuPatchSpeechCancelKey = "patch_deja_vu_speech_cancel";
static const char *kDejaVuPatchExpandedDesktopKey = "patch_deja_vu_expanded_desktop";
static const uint32 kDejaVuTurnCounterGlobal = 4;
static const uint32 kDejaVuCabYellowMask = 1 << 0;
static const uint32 kDejaVuCabBlueMask = 1 << 1;
static const uint32 kDejaVuCabCompleteMask = kDejaVuCabYellowMask | kDejaVuCabBlueMask;
static const uint32 kDejaVuChemicalSyringeMask = 1 << 0;
static const uint32 kDejaVuChemicalReceiptMask = 1 << 1;
static const uint32 kDejaVuChemicalCompleteMask = kDejaVuChemicalSyringeMask | kDejaVuChemicalReceiptMask;
static const uint32 kDejaVuMercedesRegistrationMask = 1 << 0;
static const uint32 kDejaVuMercedesMapMask = 1 << 1;
static const uint32 kDejaVuMercedesCompleteMask = kDejaVuMercedesRegistrationMask | kDejaVuMercedesMapMask;

#ifdef MACVENTURE_TRACE_BUILD
static Common::String escapeTraceString(const Common::String &text) {
	Common::String out;
	for (uint i = 0; i < text.size(); ++i) {
		switch (text[i]) {
		case '\r':
			out += "\\r";
			break;
		case '\n':
			out += "\\n";
			break;
		case '\t':
			out += "\\t";
			break;
		case '"':
			out += "\\\"";
			break;
		case '\\':
			out += "\\\\";
			break;
		default:
			out += text[i];
			break;
		}
	}
	return out;
}
#endif

MacVentureEngine::MacVentureEngine(OSystem *syst, const ADGameDescription *gameDesc) : Engine(syst) {
	_gameDescription = gameDesc;
	_rnd = new Common::RandomSource("macventure");
	_randomKind = isAmiga() ? 2 : 1;

	_resourceManager = nullptr;
	_globalSettings = nullptr;
	_gui = nullptr;
	_world = nullptr;
	_scriptEngine = nullptr;
	_filenames = nullptr;

	_decodingDirectArticles = nullptr;
	_decodingNamingArticles = nullptr;
	_decodingIndirectArticles = nullptr;
	_textHuffman = nullptr;

	_soundManager = nullptr;
	_waitingForSound = false;

	_dataBundle = nullptr;

	_nextFrameTime = 0;
	_selectedControl = kNoCommand;
	_executingControl = kNoCommand;
	_commandInProgress = false;
	_gameChanged = false;
	_textEntryPending = false;
	_pendingWindowFocus = kNoWindow;
	_desktopWidth = kScreenWidth;
	_desktopHeight = kScreenHeight;

	debug("MacVenture::MacVentureEngine()");
}

MacVentureEngine::~MacVentureEngine() {
	unmountAmigaOriginalData();
	delete _amigaResources;
	debug("MacVenture::~MacVentureEngine()");
	delete _soundManager;
	_soundManager = nullptr;

	if (_rnd)
		delete _rnd;

	if (_resourceManager)
		delete _resourceManager;

	if (_globalSettings)
		delete _globalSettings;

	if (_gui)
		delete _gui;
	delete _amigaEngineData;

	if (_world)
		delete _world;

	if (_scriptEngine)
		delete _scriptEngine;

	if (_filenames)
		delete _filenames;

	if (_decodingDirectArticles)
		delete _decodingDirectArticles;

	if (_decodingNamingArticles)
		delete _decodingNamingArticles;

	if (_decodingIndirectArticles)
		delete _decodingIndirectArticles;

	if (_textHuffman)
		delete _textHuffman;

	if (_dataBundle)
		delete _dataBundle;
}

Common::Error MacVentureEngine::run() {
	debug("MacVenture::MacVentureEngine::init()");
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.run.begin", "game=%s", getGameFileName());
#endif
	if (isAmiga()) {
		_desktopWidth = 320;
		_desktopHeight = 200;
	} else if (shouldUseExpandedDesktop()) {
		_desktopWidth = 768;
		_desktopHeight = 512;
	} else {
		_desktopWidth = kScreenWidth;
		_desktopHeight = kScreenHeight;
	}
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.desktop", "expanded=%d width=%d height=%d",
				 shouldUseExpandedDesktop() ? 1 : 0, _desktopWidth, _desktopHeight);
#endif
	initGraphics(_desktopWidth, _desktopHeight);

	setInitialFlags();

	setDebugger(new Console(this));

	// Additional setup.
	debug("MacVentureEngine::init");
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.init.begin", "gamePath=%s", _gamePath.getPath().toString().c_str());
#endif

	if (isAmiga()) {
		Common::String bundleFailure;
		if (!loadAmigaDataBundle(bundleFailure))
			return Common::Error(Common::kReadingFailed, bundleFailure);
		_amigaResources = new AmigaResources();
		if (!_amigaResources->load())
			return Common::Error(Common::kReadingFailed, _amigaResources->failure());
		Common::String failure;
		if (!mountAmigaOriginalData(_gamePath, _gameDescription->gameId, failure))
			return Common::Error(Common::kReadingFailed, failure);
		if (!AmigaGui::validateResources(failure))
			return Common::Error(Common::kReadingFailed, failure);
		_globalSettings = new GlobalSettings();
		_amigaResources->apply(*_globalSettings);
		_oldTextEncoding = !loadTextHuffman();
		if (isDejaVu2() && _oldTextEncoding)
			return Common::Error(Common::kReadingFailed, "Cannot read the text decoder table from the original Amiga game interpreter.");
	} else {
		_resourceManager = new Common::MacResManager();
		if (!_resourceManager->open(getGameFileName()))
			error("ENGINE: Could not open %s as a resource fork", getGameFileName());
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.resource_manager.opened", "game=%s", getGameFileName());
#endif

	// Engine-wide loading
	if (!loadGlobalSettings())
		error("ENGINE: Could not load the engine settings");
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.global_settings.loaded", "dataBundle=%p", (const void *)_dataBundle);
#endif

	_oldTextEncoding = !loadTextHuffman();
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.text_huffman.loaded", "oldTextEncoding=%d", _oldTextEncoding ? 1 : 0);
#endif

	_filenames = new StringTable(this, _resourceManager, kFilenamesStringTableID);
	_decodingDirectArticles = new StringTable(this, _resourceManager, kCommonArticlesStringTableID);
	_decodingNamingArticles = new StringTable(this, _resourceManager, kNamingArticlesStringTableID);
	_decodingIndirectArticles = new StringTable(this, _resourceManager, kIndirectArticlesStringTableID);
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.string_tables.loaded", "subdir=%s title=%s object=%s filter=%s text=%s graphic=%s sound=%s",
				 getFilePath(kSubdirPathID).toString().c_str(), getFilePath(kTitlePathID).toString().c_str(),
				 getFilePath(kObjectPathID).toString().c_str(), getFilePath(kFilterPathID).toString().c_str(),
				 getFilePath(kTextPathID).toString().c_str(), getFilePath(kGraphicPathID).toString().c_str(),
				 getFilePath(kSoundPathID).toString().c_str());
#endif

	SearchMan.addSubDirectoryMatching(_gamePath, _filenames->getString(3));
	if (!strcmp(_gameDescription->gameId, "deja_vu"))
		SearchMan.addSubDirectoryMatching(_gamePath, "Deja Vu 2");
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.search_paths.loaded", "canonicalSubdir=%s", _filenames->getString(3).c_str());
#endif

	loadDataBundle();
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.data_bundle.loaded", "bundle=%p", (const void *)_dataBundle);
#endif
	}

	// Big class instantiation
	_gui = isAmiga() ? static_cast<PlatformGui *>(new AmigaGui(this)) : new Gui(this, _resourceManager);
	if (ConfMan.getInt("save_slot") < 0)
		_gui->drawStartup();
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.gui.created", "gui=%p", (const void *)_gui);
#endif
	_world = new World(this, _resourceManager);
	if (isAmiga())
		static_cast<AmigaGui *>(_gui)->initializeSelfScroll(getObjPosition(1));
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.world.created", "world=%p", (const void *)_world);
#endif
	_scriptEngine = new ScriptEngine(this, _world);
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.script.created", "script=%p", (const void *)_scriptEngine);
#endif

	_soundManager = new SoundManager(this, _mixer);
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.sound.created", "sound=%p", (const void *)_soundManager);
#endif

	int directSaveSlotLoading = ConfMan.getInt("save_slot");
	if (directSaveSlotLoading >= 0) {
		if (loadGameState(directSaveSlotLoading).getCode() != Common::kNoError) {
			error("ENGINE: Could not load game from slot '%d'", directSaveSlotLoading);
		}
	} else {
#ifdef MACVENTURE_TRACE_BUILD
		traceRuntime("engine.new_game.before", "save_slot=%d", directSaveSlotLoading);
#endif
		Common::CEAchievements().resetPopupState();
		setNewGameState();
#ifdef MACVENTURE_TRACE_BUILD
		traceRuntime("engine.title.before", "state=%d", _gameState);
#endif
		_gui->drawTitle();
#ifdef MACVENTURE_TRACE_BUILD
		traceRuntime("engine.title.after", "state=%d", _gameState);
#endif
	}
	selectControl(directSaveSlotLoading >= 0 ? kNoCommand : kStartOrResume);
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.initial_control.selected", "control=%d", _selectedControl);
#endif

#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.self_window.add_child.before", "obj=1");
#endif
	_gui->addChild(kSelfWindow, 1);
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.self_window.add_child.after", "obj=1");
	traceRuntime("engine.self_window.update.before", "obj=1");
#endif
	_gui->updateWindow(kSelfWindow, false);
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.self_window.update.after", "obj=1");
#endif

	while (_gameState != kGameStateQuitting && !shouldQuit()) {
		_gui->processPendingMenuAction();
		processEvents();
		if (_waitingForSound && !isSoundPlaying()) {
			_waitingForSound = false;
			_prepared = true;
		}

		if (!_enginePaused && _gameState != kGameStateQuitting && !_gui->isDialogOpen()) {

			if (_prepared && !_waitingForSound && !isAmigaCommandCapturePending()) {
				_prepared = false;

				bool busy = _cmdReady || _halted || (isAmiga() && _amigaFinishingCommand);
				if (busy)
					_gui->setWaitCursor(true);

				if (!_halted && (!isAmiga() || !_amigaFinishingCommand))
					updateState(false);

				if (isAmiga() && _amigaFinishingCommand) {
					_amigaFinishingCommand = finishAmigaCommandOutput();
					_paused = _amigaFinishingCommand;
				} else if (_cmdReady || _halted) {
					_halted = false;
					if (runScriptEngine()) {
						_halted = true;
						_paused = true;
					} else {
						_paused = false;
						if (isAmiga()) {
							_amigaFinishingCommand = finishAmigaCommandOutput();
							_paused = _amigaFinishingCommand;
						} else {
							updateState(true);
							finishConsoleBlock();
							updateControls();
							updateExits();
						}
					}
				}

				if (_gameState == kGameStateLosing && !_deathRequesterPending)
					showLoseGameDialogIfReady();

				if (busy)
					_gui->setWaitCursor(false);

				focusPendingWindow();
				_gui->markRedraw();
			}
		}
		if (!_enginePaused && canSaveGameStateCurrently())
			handleAutoSave();
		refreshScreen();
	}

#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.run.end", "state=%d", _gameState);
#endif
	return Common::kNoError;
}

Common::JSONValue *MacVentureEngine::testCLICommand(Common::JSONValue &request) {
	if (CETestCLI::active() && isAmiga() && _gui && request.hasChild("cmd") && request.child("cmd")->isString() &&
		request.child("cmd")->asString() == "macventure_certificate_fixture") {
		if (!canSaveGameStateCurrently())
			return CETestCLI::error("presentation_busy");
		if (!_gui->loadDiploma())
			return CETestCLI::error("certificate_resource_unavailable");
		_gui->markRedraw();
		refreshScreen();
		Common::JSONObject result;
		result["ok"] = new Common::JSONValue(true);
		result["scope"] = new Common::JSONValue("certificate_presentation_fixture");
		result["gameplay_completion"] = new Common::JSONValue(false);
		return new Common::JSONValue(result);
	}
	if (CETestCLI::active() && request.hasChild("cmd") && request.child("cmd")->isString() &&
		request.child("cmd")->asString() == "macventure_objects") {
		if (!_world || !_globalSettings)
			return CETestCLI::error("not_initialized");
		if (_globalSettings->_numObjects > 2048)
			return CETestCLI::error("inspection_limit");
		Common::JSONArray objects;
		for (uint i = 0; i < _globalSettings->_numObjects; ++i) {
			Common::JSONObject object;
			object["id"] = new Common::JSONValue((long long)i);
			if (isAmiga() && _gui && request.hasChild("graphics") && request.child("graphics")->isBool() && request.child("graphics")->asBool()) {
				const Common::Point size = _gui->getObjMeasures(i);
				object["bitmap_width"] = new Common::JSONValue((long long)size.x);
				object["bitmap_height"] = new Common::JSONValue((long long)size.y);
			}
			object["name"] = new Common::JSONValue(Common::U32String(_world->getText(i, 0, 0)).substr(0, 256).encode());
			objects.push_back(new Common::JSONValue(object));
		}
		Common::JSONObject result;
		result["ok"] = new Common::JSONValue(true);
		result["objects"] = new Common::JSONValue(objects);
		return new Common::JSONValue(result);
	}
	if (CETestCLI::active() && isAmiga() && _soundManager && request.hasChild("cmd") && request.child("cmd")->isString() &&
		request.child("cmd")->asString() == "macventure_sound_assets") {
		if (_soundManager->isPlaying())
			return CETestCLI::error("audio_busy");
		return _soundManager->decodedAssetsState();
	}
	if (CETestCLI::active() && _gui && request.hasChild("cmd") && request.child("cmd")->isString() &&
		request.child("cmd")->asString() == "macventure_frames")
		return _gui->sceneFrameState();
	if (CETestCLI::active() && _scriptEngine && request.hasChild("cmd") && request.child("cmd")->isString() &&
		request.child("cmd")->asString() == "macventure_coverage")
		return _scriptEngine->coverageState();
	return Engine::testCLICommand(request);
}

Common::JSONValue *MacVentureEngine::testCLIState() {
	if (!CETestCLI::active())
		return CETestCLI::unsupported();
	if (!_world || !_globalSettings || !_gui || !_scriptEngine)
		return CETestCLI::error("not_initialized");
	// Bound resource-driven arrays before exposing the existing read-only snapshot.
	if (_globalSettings->_numObjects > 2048 || _globalSettings->_numGlobals > 1024 ||
		_globalSettings->_numAttributes > 64)
		return CETestCLI::error("inspection_limit");
	return diagnosticState();
}

Common::JSONValue *MacVentureEngine::diagnosticState() {
	using namespace Common;
	JSONObject state;
	state["available"] = new JSONValue(_world && _globalSettings);
	state["game_state"] = new JSONValue((long long)_gameState);
	state["deferred_call_limit"] = new JSONValue((long long)getDeferredCallLimit());
	state["selected_action"] = new JSONValue((long long)_selectedControl);
	state["target_object"] = new JSONValue((long long)_destObject);
	state["prepared"] = new JSONValue(_prepared);
	if (_rnd)
		state["random_seed"] = new JSONValue((long long)getRandomSeed());
	state["random_kind"] = new JSONValue((long long)getRandomKind());
	state["command_ready"] = new JSONValue(_cmdReady);
	state["halted"] = new JSONValue(_halted);
	state["halted_at_end"] = new JSONValue(_haltedAtEnd);
	state["halted_in_selection"] = new JSONValue(_haltedInSelection);
	state["click_to_continue"] = new JSONValue(_clickToContinue);
	state["text_entry_pending"] = new JSONValue(_textEntryPending);
	state["pending_interaction"] = new JSONValue(_gui && _gui->hasPendingInteraction());
	state["sound_playing"] = new JSONValue(isSoundPlaying());
	state["waiting_for_sound"] = new JSONValue(_waitingForSound);
	state["pending_text_count"] = new JSONValue((long long)_textQueue.size());
	JSONArray objectQueueEvents;
	for (const auto &event : _objectQueueObservations) {
		JSONObject entry;
		entry["sequence"] = new JSONValue((long long)event.sequence);
		entry["kind"] = new JSONValue(event.selection ? "selection" : "dequeue");
		entry["type"] = new JSONValue((long long)event.request.id);
		entry["object"] = new JSONValue((long long)event.request.object);
		entry["target"] = new JSONValue((long long)event.request.target);
		entry["parent"] = new JSONValue((long long)event.request.parent);
		entry["x"] = new JSONValue((long long)event.request.x);
		entry["y"] = new JSONValue((long long)event.request.y);
		entry["exit_x"] = new JSONValue((long long)event.request.exitx);
		entry["exit_y"] = new JSONValue((long long)event.request.exity);
		entry["hidden"] = new JSONValue(event.request.hidden);
		entry["offscreen"] = new JSONValue(event.request.offscreen);
		entry["invisible"] = new JSONValue(event.request.invisible);
		entry["window"] = new JSONValue((long long)event.window);
		entry["pending"] = new JSONValue((long long)event.pending);
		entry["selected"] = new JSONValue((long long)event.selected);
		objectQueueEvents.push_back(new JSONValue(entry));
	}
	state["object_queue_events"] = new JSONValue(objectQueueEvents);
	JSONArray soundSubmissions;
	for (const auto &event : _soundSubmissionObservations) {
		JSONObject entry;
		entry["cue"] = new JSONValue((long long)event.cue);
		entry["type"] = new JSONValue((long long)event.type);
		entry["scene_available"] = new JSONValue(event.sceneAvailable);
		entry["scene_hash"] = new JSONValue(Common::String::format("%08x", event.sceneHash));
		entry["palette_hash"] = new JSONValue(Common::String::format("%08x", event.paletteHash));
		entry["presentation_sequence"] = new JSONValue((long long)event.presentationSequence);
		soundSubmissions.push_back(new JSONValue(entry));
	}
	state["sound_submissions"] = new JSONValue(soundSubmissions);
	state["pending_text_bytes"] = new JSONValue((long long)0);
	state["console_pending_characters"] = new JSONValue((long long)_consolePendingCharacters);
	state["console_paging"] = new JSONValue(_consolePaging);
	state["console_explicit_pause"] = new JSONValue(_consoleExplicitPause);
	state["pending_object_count"] = new JSONValue((long long)_objQueue.size());
	if (isAmiga()) {
		JSONArray operations;
		for (uint i = 0; i < MIN<uint>(_objQueue.size(), 64); ++i) {
			const QueuedObject &queued = _objQueue[i];
			JSONObject operation;
			operation["type"] = new JSONValue((long long)queued.id);
			operation["object"] = new JSONValue((long long)queued.object);
			operation["target"] = new JSONValue((long long)queued.target);
			operation["old_parent"] = new JSONValue((long long)queued.parent);
			operation["old_x"] = new JSONValue((long long)amigaSignedWord(uint16(queued.x)));
			operation["old_y"] = new JSONValue((long long)amigaSignedWord(uint16(queued.y)));
			operation["old_exit_x"] = new JSONValue((long long)amigaSignedWord(uint16(queued.exitx)));
			operation["old_exit_y"] = new JSONValue((long long)amigaSignedWord(uint16(queued.exity)));
			operation["old_hidden"] = new JSONValue(queued.hidden);
			operation["old_offscreen"] = new JSONValue(queued.offscreen);
			operation["old_unclickable"] = new JSONValue(queued.invisible);
			operations.push_back(new JSONValue(operation));
		}
		state["pending_object_operations"] = new JSONValue(operations);
	}
	state["pending_sound_count"] = new JSONValue((long long)_soundQueue.size());
	state["save_allowed"] = new JSONValue(canSaveGameStateCurrently());
	state["unsaved_changes"] = new JSONValue(_gameChanged);
	const String console = _gui ? getConsoleText() : String();
	const String tail = console.size() > 16384 ? console.substr(console.size() - 16384) : console;
	state["console_tail"] = new JSONValue(isAmiga() ? U32String(tail, kLatin1).encode(kUtf8) : tail);
	JSONArray selection;
	for (auto id : _currentSelection)
		selection.push_back(new JSONValue((long long)id));
	state["selection"] = new JSONValue(selection);
	if (_world && _globalSettings) {
		const uint32 room = _world->getObjAttr(1, kAttrParentObject);
		state["room"] = new JSONValue((long long)room);
		state["room_name"] = new JSONValue(_world->getText(room, 0, 0));
		JSONArray globals;
		for (uint i = 0; i < _globalSettings->_numGlobals; ++i)
			globals.push_back(new JSONValue((long long)(int16)_world->getGlobal(i)));
		state["globals_signed16"] = new JSONValue(globals);
		JSONArray objects;
		for (uint id = 0; id < _globalSettings->_numObjects; ++id) {
			JSONArray attributes;
			for (uint attr = 0; attr < _globalSettings->_numAttributes; ++attr)
				attributes.push_back(new JSONValue((long long)(int16)_world->getObjAttr(id, attr)));
			objects.push_back(new JSONValue(attributes));
		}
		// Both arrays are indexed by their original game IDs, without filtering.
		state["object_attributes_signed16"] = new JSONValue(objects);
	}
	if (_scriptEngine)
		state["scripts"] = _scriptEngine->diagnosticState();
	if (_soundManager)
		state["sound_driver"] = _soundManager->diagnosticState();
	if (_gui)
		state["interface"] = _gui->diagnosticState();
	return new JSONValue(state);
}

void MacVentureEngine::presentScreen() {
	_gui->draw();
	g_system->updateScreen();
	const uint32 now = g_system->getMillis();
	_tickClock.observe(now);
	if (CETestCLI::active())
		_gui->observePresentedScene(now);
}

void MacVentureEngine::refreshScreen() {
	presentScreen();
	uint32 now = g_system->getMillis();
	if (now < _nextFrameTime)
		g_system->delayMillis(_nextFrameTime - now);
	_nextFrameTime = g_system->getMillis() + kFrameDelay;
}

void MacVentureEngine::waitForTicks(int16 ticks) {
	const uint32 start = g_system->getMillis();
	const uint32 duration = isAmiga() ? amigaDosDelayMillis(ticks) : _tickClock.waitMillis(start, ticks);
	if (!duration)
		return;
	presentScreen();
	while (_gameState != kGameStateQuitting) {
		if (isAmiga() && isDejaVu() && static_cast<AmigaGui *>(_gui)->updateDisplayBeep()) {
			g_system->updateScreen();
			if (CETestCLI::active())
				_gui->observePresentedScene(g_system->getMillis());
		}
		const uint32 elapsed = g_system->getMillis() - start;
		if (elapsed >= duration)
			break;
		g_system->delayMillis(MIN<uint32>(duration - elapsed, 5));
	}
}

void MacVentureEngine::flashMain(int16 ticks) {
	presentScreen();
	if (isAmiga() && isDejaVu()) {
		static_cast<AmigaGui *>(_gui)->displayBeep();
		g_system->updateScreen();
		if (CETestCLI::active())
			_gui->observePresentedScene(g_system->getMillis());
		return;
	}
	const bool amigaRectangle = isAmiga() && !isDejaVu();
	if (amigaRectangle && isUninvited())
		ticks = 8;
	if ((!amigaRectangle && ticks <= 0) || !_gui->invertWindowColors(kMainGameWindow))
		return;
	if (amigaRectangle)
		presentScreen();
	waitForTicks(ticks);
	_gui->invertWindowColors(kMainGameWindow);
	presentScreen();
}

void MacVentureEngine::newGame() {
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("game.new", "previousState=%d", _gameState);
#endif
	Common::CEAchievements().resetPopupState();
	_world->startNewGame();
	setConsoleText(Common::String());
	reset();
	setInitialFlags();
	setNewGameState();
	selectControl(kStartOrResume);
}

void MacVentureEngine::setInitialFlags(GameState gameState) {
	_executingControl = kNoCommand;
	_commandInProgress = false;
	_paused = false;
	_halted = false;
	_cmdReady = false;
	_haltedAtEnd = false;
	_haltedInSelection = false;
	_clickToContinue = true;
	_gameState = gameState;
	_destObject = 0;
	_prepared = true;
	_enginePaused = false;
	_consoleRowsSincePause = 0;
	_consolePageStartRow = 0;
}

void MacVentureEngine::setNewGameState() {
	_cmdReady = true;
	ObjID playerParent = _world->getObjAttr(1, kAttrParentObject);
	_currentSelection.push_back(playerParent);// Push the parent of the player
	_world->setObjAttr(playerParent, kAttrContainerOpen, 1);
}

bool MacVentureEngine::isAmiga() const {
	return _gameDescription->platform == Common::kPlatformAmiga;
}

bool MacVentureEngine::isDejaVu() const {
	return _gameDescription && Common::String(_gameDescription->gameId) == "deja_vu";
}

bool MacVentureEngine::isDejaVu2() const {
	return _gameDescription && Common::String(_gameDescription->gameId) == "deja_vu2";
}

bool MacVentureEngine::isShadowgate() const {
	return _gameDescription && Common::String(_gameDescription->gameId) == "shadowgate";
}

bool MacVentureEngine::isUninvited() const {
	return _gameDescription && Common::String(_gameDescription->gameId) == "uninvited";
}

bool MacVentureEngine::usesBreadthFirstChildren() const {
	if (isAmiga())
		return !isDejaVu2();
	if (!isUninvited() || _gameDescription->platform != Common::kPlatformMacintosh)
		return false;
	// Keep the scoped ordering correction separate from other interpreter revisions.
	const char *md5 = _gameDescription->filesDescriptions[0].md5;
	return md5 && !strcmp(md5, "20291feb9bce70a32979031631c42da1");
}

uint16 MacVentureEngine::getDeferredCallLimit() const {
	if (_gameDescription->platform != Common::kPlatformMacintosh)
		return 0;
	const char *md5 = _gameDescription->filesDescriptions[0].md5;
	if (!md5)
		return 0;
	if (isUninvited() && !strcmp(md5, "20291feb9bce70a32979031631c42da1"))
		return 16;
	if (!strcmp(md5, "0f4eb65cf369c6c75e4b991b986c34a2") &&
		(isShadowgate() || !strcmp(_gameDescription->gameId, "deja_vu") ||
		 !strcmp(_gameDescription->gameId, "deja_vu2")))
		return 64;
	return 0;
}

uint16 MacVentureEngine::getScenario() const {
	const Common::String game = _gameDescription->gameId;
	if (game == "deja_vu")
		return 1;
	if (game == "uninvited")
		return 2;
	if (game == "shadowgate")
		return 3;
	if (game == "deja_vu2")
		return 4;
	return 0;
}

bool MacVentureEngine::shouldFixDejaVuSpeechCancel() const {
	const Common::String domain = ConfMan.getActiveDomainName();
	return isDejaVu() && (!ConfMan.hasKey(kDejaVuPatchSpeechCancelKey, domain) || ConfMan.getBool(kDejaVuPatchSpeechCancelKey, domain));
}

bool MacVentureEngine::shouldUseExpandedDesktop() const {
	const Common::String domain = ConfMan.getActiveDomainName();
	return isDejaVu() && ConfMan.getBool(kDejaVuPatchExpandedDesktopKey, domain);
}

bool MacVentureEngine::shouldShowAmigaTurnCounter() const {
	if (!isAmiga())
		return false;
	if (!strcmp(_gameDescription->gameId, "shadowgate"))
		return AchMan.shouldApplyCECheat("shadowgate_turn_counter");
	if (!strcmp(_gameDescription->gameId, "uninvited"))
		return AchMan.shouldApplyCECheat("uninvited_turn_counter");
	if (!strcmp(_gameDescription->gameId, "deja_vu2"))
		return AchMan.shouldApplyCECheat("deja_vu2_turn_counter");
	return false;
}

int MacVentureEngine::getAmigaTurnCount() {
	if (!isAmiga() || !_world ||
		(strcmp(_gameDescription->gameId, "shadowgate") && strcmp(_gameDescription->gameId, "uninvited") && strcmp(_gameDescription->gameId, "deja_vu2")))
		return 0;

	return _world->getGlobal(4);
}

bool MacVentureEngine::shouldShowDejaVuTurnCounter() const {
	return isDejaVu() && AchMan.shouldApplyCECheat("deja_vu_turn_counter");
}

int MacVentureEngine::getDejaVuTurnCount() {
	if (!isDejaVu() || !_world)
		return 0;

	return _world->getGlobal(kDejaVuTurnCounterGlobal);
}

int MacVentureEngine::adjustWeekday(int weekday) const {
	if (isDejaVu() && weekday == 1 && AchMan.shouldApplyCECheat("deja_vu_non_sunday")) {
#ifdef MACVENTURE_TRACE_BUILD
		const_cast<MacVentureEngine *>(this)->traceRuntime("cheat.non_sunday", "requested=%d forced=2", weekday);
#endif
		return 2;
	}

	return weekday;
}

void MacVentureEngine::cancelPendingCommand() {
	_executingControl = kNoCommand;
	_commandInProgress = false;
	_currentSelection.clear();
	_destObject = 0;
	_selectedControl = kNoCommand;
	_cmdReady = false;
	setDeltaPoint(Common::Point(0, 0));
	toggleExits();
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("control.cancel_pending", "selection=0 dest=0 control=%d", _selectedControl);
#endif
}

void MacVentureEngine::noteDejaVuAchievementEvent(const Common::String &event) {
	if (!isDejaVu())
		return;

	AchMan.noteCEGameEvent(kDejaVuCEGame, kDejaVuCEVariant, event);
}

bool MacVentureEngine::isDejaVuObjectInInventory(ObjID objID) {
	for (uint i = 0; i < 32 && objID != 0; ++i) {
		if (objID == kDejaVuInventoryObject)
			return true;
		objID = _world->getObjAttr(objID, kAttrParentObject);
	}

	return false;
}

void MacVentureEngine::updateDejaVuAchievementMask(const char *key, uint32 bit, uint32 completeMask, const Common::String &event) {
	uint32 mask = Common::CEAchievements().getPopupProgress(key);
	if ((mask & bit) == bit)
		return;

	mask |= bit;
	Common::CEAchievements().setPopupProgress(key, mask);
	if ((mask & completeMask) == completeMask)
		noteDejaVuAchievementEvent(event);
}

void MacVentureEngine::checkDejaVuAchievementInventory() {
	if (!isDejaVu())
		return;

	if (isDejaVuObjectInInventory(kDejaVuTrenchCoatObject) &&
		isDejaVuObjectInInventory(kDejaVuHolsterObject))
		noteDejaVuAchievementEvent("outfit_recovered");

	if (isDejaVuObjectInInventory(kDejaVuSyringeObject))
		updateDejaVuAchievementMask(kDejaVuChemicalMemoryMaskKey, kDejaVuChemicalSyringeMask, kDejaVuChemicalCompleteMask, "chemical_memory_uncovered");
}

void MacVentureEngine::checkDejaVuAchievementScript(uint32 scriptID, ControlAction action, ObjID source, ObjID destination) {
	(void)action;
	(void)source;
	(void)destination;

	if (!isDejaVu())
		return;

	if (scriptID == kDejaVuSlotMachineScript)
		noteDejaVuAchievementEvent("slot_machine_played");
}

void MacVentureEngine::checkDejaVuAchievementObjectChange(ObjID objID, uint32 attrID, int16 oldValue, int16 newValue) {
	if (!isDejaVu() || oldValue == newValue)
		return;

	if (objID == kDejaVuSafeObject && attrID == kAttrContainerOpen && oldValue == 0 && newValue != 0)
		noteDejaVuAchievementEvent("siegel_safe_opened");

	if (attrID != kAttrParentObject) {
		checkDejaVuAchievementInventory();
		return;
	}

	if (objID == kDejaVuDiaryObject && !isDejaVuObjectInInventory(oldValue) && isDejaVuObjectInInventory(newValue))
		noteDejaVuAchievementEvent("vickers_file_found");

	if (objID == kDejaVuPlayerObject) {
		switch (newValue) {
		case kDejaVuRoomGunPalace:
			noteDejaVuAchievementEvent("gun_palace_shopped");
			break;
		case kDejaVuRoomYellowCab:
			updateDejaVuAchievementMask(kDejaVuCabMaskKey, kDejaVuCabYellowMask, kDejaVuCabCompleteMask, "both_cabs_ridden");
			break;
		case kDejaVuRoomBlueCab:
			updateDejaVuAchievementMask(kDejaVuCabMaskKey, kDejaVuCabBlueMask, kDejaVuCabCompleteMask, "both_cabs_ridden");
			break;
		default:
			break;
		}
	}

	checkDejaVuAchievementInventory();
}

void MacVentureEngine::checkDejaVuAchievementGlobalChange(uint32 scriptID, ControlAction action, uint32 globalID, int16 oldValue, int16 newValue) {
	(void)action;

	if (!isDejaVu() || oldValue == newValue)
		return;

	if (scriptID == kDejaVuMemoryRecoveredScript && globalID == kDejaVuMemoryRecoveredGlobal && oldValue != 0 && newValue == 0)
		noteDejaVuAchievementEvent("memory_recovered");
}

void MacVentureEngine::checkDejaVuAchievementText(ObjID textID, ObjID source, ObjID destination) {
	if (!isDejaVu())
		return;

	if (textID >= kDejaVuTextOfficeFileStart && textID <= kDejaVuTextOfficeFileEnd) {
		const uint32 bit = 1 << (textID - kDejaVuTextOfficeFileStart);
		const uint32 completeMask = (1 << (kDejaVuTextOfficeFileEnd - kDejaVuTextOfficeFileStart + 1)) - 1;
		updateDejaVuAchievementMask(kDejaVuOfficeFileMaskKey, bit, completeMask, "office_files_read");
	}

	if (textID >= kDejaVuTextDrugFileStart && textID <= kDejaVuTextDrugFileEnd) {
		const uint32 bit = 1 << (textID - kDejaVuTextDrugFileStart);
		const uint32 completeMask = (1 << (kDejaVuTextDrugFileEnd - kDejaVuTextDrugFileStart + 1)) - 1;
		updateDejaVuAchievementMask(kDejaVuDrugFileMaskKey, bit, completeMask, "pharmacy_files_read");
	}

	switch (textID) {
	case kDejaVuTextBodyOffice:
		noteDejaVuAchievementEvent("body_found");
		break;
	case kDejaVuTextWakeUp:
		noteDejaVuAchievementEvent("bathroom_stall_awakened");
		break;
	case kDejaVuTextMemoryBlockingDrug:
		noteDejaVuAchievementEvent("memory_blocking_drug_identified");
		break;
	case kDejaVuTextPenthousePhoto:
		noteDejaVuAchievementEvent("penthouse_lead");
		break;
	case kDejaVuTextCarRegistration:
		updateDejaVuAchievementMask(kDejaVuMercedesClueMaskKey, kDejaVuMercedesRegistrationMask, kDejaVuMercedesCompleteMask, "glove_compartment_searched");
		break;
	case kDejaVuTextMercedesMap:
		updateDejaVuAchievementMask(kDejaVuMercedesClueMaskKey, kDejaVuMercedesMapMask, kDejaVuMercedesCompleteMask, "glove_compartment_searched");
		break;
	case kDejaVuTextReceipt:
		updateDejaVuAchievementMask(kDejaVuChemicalMemoryMaskKey, kDejaVuChemicalReceiptMask, kDejaVuChemicalCompleteMask, "chemical_memory_uncovered");
		break;
	case kDejaVuTextCabArrives:
		if (_world->getGlobal(9) == kDejaVuCabDestinationWestEnd)
			noteDejaVuAchievementEvent("west_end_reached");
		break;
	case kDejaVuTextShotCabDivider:
	case kDejaVuTextBadShot:
		noteDejaVuAchievementEvent("reckless_shot_fired");
		break;
	case kDejaVuTextAlligatorShot:
		noteDejaVuAchievementEvent("alligator_survived");
		break;
	case kDejaVuTextTrunkOpened:
		noteDejaVuAchievementEvent("mercedes_trunk_opened");
		break;
	case kDejaVuTextSlotJackpot:
		noteDejaVuAchievementEvent("slot_jackpot_won");
		break;
	case kDejaVuTextMuggerSecondPunch:
		noteDejaVuAchievementEvent("mugger_survived");
		break;
	case kDejaVuTextWrongDrugChemopapain:
	case kDejaVuTextWrongDrugFatal1:
	case kDejaVuTextWrongDrugFatal2:
	case kDejaVuTextWrongDrugOfreeall:
	case kDejaVuTextWrongDrugPentathol:
		noteDejaVuAchievementEvent("wrong_drug_used");
		break;
	case kDejaVuTextAuburnRoad:
		noteDejaVuAchievementEvent("auburn_road_reached");
		break;
	case kDejaVuTextVegetableWarning:
	case kDejaVuTextVegetableEnding:
		noteDejaVuAchievementEvent("memory_loss_game_over");
		break;
	case kDejaVuTextMissingHardCopy:
	case kDejaVuTextBadCaseStart:
	case kDejaVuTextBadCaseGun:
	case kDejaVuTextBadCaseEnvelope:
	case kDejaVuTextBadCaseFinal:
		noteDejaVuAchievementEvent("bad_case_closed");
		break;
	case kDejaVuTextGoodEnding:
		noteDejaVuAchievementEvent("case_cleared");
		break;
	case kDejaVuTextMurderWeaponConviction1:
	case kDejaVuTextMurderWeaponConviction2:
		noteDejaVuAchievementEvent("murder_weapon_conviction");
		break;
	case kDejaVuTextWhirlpool:
		noteDejaVuAchievementEvent("whirlpool_item_lost");
		if (source == kDejaVuMurderWeaponObject)
			noteDejaVuAchievementEvent("planted_evidence_disposed");
		break;
	case kDejaVuTextHardCopy:
		noteDejaVuAchievementEvent("notepad_shaded");
		break;
	default:
		break;
	}
}

void MacVentureEngine::reset() {
	resetInternals();
	resetGui();
}

void MacVentureEngine::resetInternals() {
	_deathRequesterPending = false;
	_amigaFinishingCommand = false;
	_executingControl = kNoCommand;
	_commandInProgress = false;
	_gui->resetWindows();
	_scriptEngine->reset();
	_currentSelection.clear();
	_objQueue.clear();
	_inQueue.clear();
	++_soundQueueGeneration;
	_soundQueue.clear();
	_amigaDeferredInput.clear();
	_amigaInputFromMainPort = false;
	_inputModifiers = 0;
	_selectedObjs.clear();
	_pendingWindowFocus = kNoWindow;
	_userInput.clear();
	_waitingForSound = false;
	if (_soundManager)
		_soundManager->stop();
	_textQueue.clear();
	_consolePendingCharacters = 0;
	_consolePaging = false;
	_consoleExplicitPause = false;
	_consoleExplicitAfterWrite = false;
	if (_gui)
		_gui->endConsoleContinuation();
	_consoleRowsSincePause = 0;
	_consolePageStartRow = 0;
	_textEntryPending = false;
}

void MacVentureEngine::resetGui() {
	_gui->reloadInternals();
	updateControls();
	updateExits();
	_gui->markRedraw();
	refreshScreen();
}

void MacVentureEngine::requestQuit() {
	// TODO: Display save game dialog and such
	if (Common::CEAchievements().hasActivePlaythroughInProgress()) {
		Common::Event event;
		event.type = Common::EVENT_QUIT;
		g_system->getEventManager()->pushEvent(event);
		return;
	}
	_gameState = kGameStateQuitting;
}

void MacVentureEngine::requestUnpause() {
	_paused = false;
	_gameState = kGameStatePlaying;
}

void MacVentureEngine::activateScriptControl(ControlAction id) {
	if (isAmiga())
		_gui->setScriptControl(uint16(id));
	else
		selectControl(id);
}

void MacVentureEngine::selectControl(ControlAction id) {
	debugC(2, kMVDebugMain, "Select control %x", id);
	if (id == kClickToContinue) {
		if (isAmiga() && isDejaVu())
			static_cast<AmigaGui *>(_gui)->acceptConsoleContinuation();
		if (_gui->usesSynchronousConsoleWriter()) {
			if (_gui->isConsoleWriteSuspended())
				_gui->advanceConsolePage();
			if (!_gui->isConsoleWriteSuspended())
				printTexts();
			_consolePendingCharacters = 0;
			_consolePaging = false;
			if (_gui->isConsoleWriteSuspended()) {
				clickToContinue(false);
				return;
			}
			if (_consoleExplicitAfterWrite) {
				_consoleExplicitAfterWrite = false;
				clickToContinue(false);
				return;
			}
		}
		if (_gui->usesEncodedConsoleHistory()) {
			const bool hadPendingPage = _gui->hasPendingConsoleOutput();
			_gui->advanceConsolePage();
			_consolePaging = _gui->hasPendingConsoleOutput();
			if (_consolePaging) {
				clickToContinue(false);
				return;
			}
			// Showing the final page does not acknowledge the script's wait.
			if (hadPendingPage && _consoleExplicitPause) {
				_consoleExplicitPause = false;
				clickToContinue(false);
				return;
			}
		}
		if (isAmiga() && !isDejaVu())
			_consoleExplicitPause = false;
		uint rowCount = _gui->getConsoleRowCount();
		uint visibleRows = _gui->getConsoleVisibleRows();
		uint pageRows = MAX<uint>(1, visibleRows);
#ifdef MACVENTURE_TRACE_BUILD
		traceRuntime("control.continue", "rowCount=%u visibleRows=%u pageRows=%u pageStart=%u rowsSincePause=%u",
					 rowCount, visibleRows, pageRows, _consolePageStartRow, _consoleRowsSincePause);
#endif
		if (_consolePaging) {
			const uint lastLine = rowCount ? rowCount - 1 : 0;
			if (lastLine > _consolePageStartRow && lastLine - _consolePageStartRow > visibleRows) {
				_consolePageStartRow = MIN<uint>(_consolePageStartRow + pageRows, rowCount > 1 ? rowCount - 2 : 0);
				_gui->scrollConsoleToPage(_consolePageStartRow);
			}
			_consoleRowsSincePause = lastLine > _consolePageStartRow ? lastLine - _consolePageStartRow : 0;
			if (_consoleRowsSincePause > visibleRows) {
				clickToContinue();
				return;
			}
			_consolePaging = false;
			if (_consoleExplicitPause) {
				clickToContinue();
				return;
			}
		}

		_consoleRowsSincePause = 0;
		_consolePageStartRow = rowCount;
		_consoleExplicitPause = false;
		_consoleExplicitAfterWrite = false;
		_gui->endConsoleContinuation();
		_clickToContinue = false;
		_enginePaused = false;
		_paused = true;
		_prepared = true;
		return;
	}

	if (!_clickToContinue) {
		_consoleRowsSincePause = 0;
		_consolePageStartRow = _gui->getConsoleRowCount();
	}

	_selectedControl = id;
	refreshReady();
}

void MacVentureEngine::refreshReady() {
	switch (getInvolvedObjects()) {
	case 0: // No selected object
		_cmdReady = true;
		break;
	case 1: // We have some selected object
		_cmdReady = _currentSelection.size() != 0;
		break;
	case 2:
		if (isAmiga() && _selectedControl != kStartOrResume) {
			if (_destObject && _destObject != 0xffff)
				_cmdReady = true;
			else
				_destObject = _currentSelection.empty() ? 0 : 0xffff;
			break;
		}
		if (_destObject > 0) // We have a destination selected
			_cmdReady = true;
		break;
	default:
		break;
	}
}

void MacVentureEngine::preparedToRun() {
	_prepared = true;
}

void MacVentureEngine::gameChanged() {
	_gameChanged = true;
}

void MacVentureEngine::winGame() {
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("game.win", "state=%d", _gameState);
#endif
	if (isAmiga()) {
		_paused = true;
		_gameState = kGameStateWinning;
	}
	if (_gui->loadDiploma()) {
		_paused = true;
		_gameState = kGameStateWinning;
	} else if (isAmiga()) {
		GUI::MessageDialog(_("The game is complete, but its certificate could not be loaded."), _("Quit")).runModal();
		requestQuit();
	}
}

void MacVentureEngine::loseGame() {
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("game.lose", "state=%d", _gameState);
#endif
	_paused = true;
	_gameState = kGameStateLosing;
	if (!isAmiga())
		showLoseGameDialogIfReady();
}

void MacVentureEngine::resumeDeathAfterCanceledLoad() {
	if (isAmiga() && _gameState == kGameStateLosing)
		_deathRequesterPending = true;
}

void MacVentureEngine::showLoseGameDialogIfReady() {
	if (_clickToContinue || !_textQueue.empty() || _consolePendingCharacters || _gui->isDialogOpen())
		return;

#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("game.lose.dialog", "state=%d", _gameState);
#endif
	if (isAmiga())
		_gameChanged = false;
	_gui->showPrebuiltDialog(kLoseGameDialog);
}

void MacVentureEngine::clickToContinue(bool scroll) {
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("console.pause", "rowCount=%u visibleRows=%u pageStart=%u rowsSincePause=%u",
				 _gui->getConsoleRowCount(), _gui->getConsoleVisibleRows(), _consolePageStartRow, _consoleRowsSincePause);
#endif
	if (scroll)
		_gui->scrollConsoleToPage(_consolePageStartRow);
	_gui->beginConsoleContinuation();
	_clickToContinue = true;
	_enginePaused = true;
}

void MacVentureEngine::pauseForConsole() {
	updateState(false);
	if (isAmiga() && isSessionEnding())
		return;
	if (_gui->usesSynchronousConsoleWriter()) {
		_consolePendingCharacters = 0;
		_consoleExplicitPause = true;
		_consoleExplicitAfterWrite = _gui->isConsoleWriteSuspended();
		clickToContinue(false);
		return;
	}
	if (_gui->usesEncodedConsoleHistory()) {
		_consolePendingCharacters = 0;
		if (_gui->hasPendingConsoleOutput())
			_gui->advanceConsolePage();
		_consolePaging = _gui->hasPendingConsoleOutput();
		_consoleExplicitPause = true;
		clickToContinue(false);
		return;
	}
	const bool hadText = _consolePendingCharacters != 0;
	finishConsoleBlock();
	_consoleExplicitPause = true;
	if (!hadText)
		_consolePageStartRow = _gui->getConsoleFirstVisibleRow();
	clickToContinue(hadText);
}

bool MacVentureEngine::finishConsoleBlock() {
	if (_gui->usesSynchronousConsoleWriter()) {
		_consolePendingCharacters = 0;
		_consolePaging = false;
		const bool waiting = _gui->isConsoleWriteSuspended();
		if (waiting)
			clickToContinue(false);
		return waiting;
	}
	if (_gui->usesEncodedConsoleHistory()) {
		_consolePendingCharacters = 0;
		// Present the first page before deciding whether continuation is needed.
		if (_gui->hasPendingConsoleOutput())
			_gui->advanceConsolePage();
		_consolePaging = _gui->hasPendingConsoleOutput();
		if (_consolePaging)
			clickToContinue(false);
		return _consolePaging;
	}
	if (!_consolePendingCharacters)
		return false;
	for (uint i = 0; i < 2; ++i) {
		if (_gui->appendConsoleReturn())
			++_consolePendingCharacters;
	}
	const uint32 length = _gui->getConsoleCharacterCount();
	const uint32 start = length - MIN<uint32>(length, _consolePendingCharacters);
	// A queue flush can finish only part of a command's response. Keep its
	// current page until player input or a continuation starts another one.
	if (!_consoleRowsSincePause)
		_consolePageStartRow = _gui->getConsoleRowAtCharacter(start);
	_consolePendingCharacters = 0;
	const uint rows = _gui->getConsoleRowCount();
	const uint lastLine = rows ? rows - 1 : 0;
	_consoleRowsSincePause = lastLine > _consolePageStartRow ? lastLine - _consolePageStartRow : 0;
	_gui->scrollConsoleToPage(_consolePageStartRow);
	_consolePaging = _consoleRowsSincePause > _gui->getConsoleVisibleRows();
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("console.finish", "characters=%u start=%u pageStart=%u rowCount=%u paging=%d",
				 length, start, _consolePageStartRow, rows, _consolePaging);
#endif
	if (_consolePaging)
		clickToContinue();
	return _consolePaging;
}

void MacVentureEngine::enqueueObject(ObjectQueueID type, ObjID objID, ObjID target) {
	QueuedObject obj = {};
	obj.id = type;

	if (!isAmiga() && type == kUpdateObject && isObjEnqueued(objID)) {
		return;
	}

	if (type == kUpdateWindow) {
		obj.target = target;
	}

	if (type != kHightlightExits)
		obj.object = isAmiga() && type == kFocusWindow ? uint16(objID) : objID;
	if (type != kHightlightExits && (!isAmiga() || type != kFocusWindow)) {
		obj.parent = _world->getObjAttr(objID, kAttrParentObject);
		obj.x = _world->getObjAttr(objID, kAttrPosX);
		obj.y = _world->getObjAttr(objID, kAttrPosY);
		obj.exitx = _world->getObjAttr(objID, kAttrExitX);
		obj.exity = _world->getObjAttr(objID, kAttrExitY);
		obj.hidden = _world->getObjAttr(objID, kAttrHiddenExit);
		obj.offscreen = _world->getObjAttr(objID, kAttrInvisible);
		obj.invisible = _world->getObjAttr(objID, kAttrUnclickable);
	}
	_objQueue.push_back(obj);
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("queue.object.enqueue", "type=%d obj=%u target=%u parent=%u pos=(%u,%u) exit=(%u,%u) hidden=%d offscreen=%d invisible=%d size=%u",
				 type, objID, target, obj.parent, obj.x, obj.y, obj.exitx, obj.exity, obj.hidden ? 1 : 0, obj.offscreen ? 1 : 0, obj.invisible ? 1 : 0, (uint)_objQueue.size());
#endif
}

void MacVentureEngine::enqueueText(TextQueueID type, ObjID target, ObjID source, ObjID text) {
	QueuedText newText;
	newText.id = type;
	newText.destination = target;
	newText.source = source;
	newText.asset = text;
	_textQueue.push_back(newText);
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("queue.text.enqueue", "type=%d text=%u source=%u target=%u size=%u", type, text, source, target, (uint)_textQueue.size());
#endif
}

void MacVentureEngine::enqueueSound(SoundQueueID type, ObjID target) {
	QueuedSound newSound;
	newSound.id = type;
	newSound.reference = target;
	_soundQueue.push_back(newSound);
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("queue.sound.enqueue", "type=%d sound=%u size=%u", type, target, (uint)_soundQueue.size());
#endif
}

bool MacVentureEngine::isAmigaCommandCapturePending() const {
	return isAmiga() && static_cast<AmigaGui *>(_gui)->hasPendingCommandCapture();
}

void MacVentureEngine::finishAmigaObjectPress(bool modified) {
	if (!isAmiga() || isSessionEnding())
		return;
	modified = modified && (isDejaVu2() || isShadowgate());
	if (!modified) {
		if (getInvolvedObjects() == 1)
			_cmdReady = true;
		else if (!_destObject)
			_destObject = 0xffff;
	}
	preparedToRun();
}

bool MacVentureEngine::beginAmigaObjectPress(ObjID object, WindowReference window, bool modified, bool doubleClick, bool allowCapture) {
	if (!isAmiga() || isSessionEnding())
		return false;
	if (window == kExitsWindow)
		window = kMainGameWindow;
	if (!object)
		object = _gui->getWindowData(window).objRef;
	if (!object)
		return false;

	if (isAmigaDestinationPending()) {
		selectPrimaryObject(object);
		preparedToRun();
		return false;
	}
	return beginAmigaSourcePress(object, modified, doubleClick, allowCapture);
}

bool MacVentureEngine::beginAmigaSourcePress(ObjID object, bool modified, bool doubleClick, bool allowCapture) {
	if (!isAmiga() || isSessionEnding())
		return false;
	modified = modified && (isDejaVu2() || isShadowgate());
	const int index = findObjectInArray(object, _currentSelection);
	if (modified && index != -1) {
		unselectObject(object);
		preparedToRun();
		return false;
	}
	if (!modified && doubleClick && index != -1 && _currentSelection.size() == 1) {
		if (isDejaVu() || isUninvited()) {
			unselectAll();
			selectObject(object);
		}
		if (!_cmdReady) {
			selectPrimaryObject(object);
			setDeltaPoint(Common::Point(0, 0));
			if (!_selectedControl) {
				selectControl(kActivateObject);
				_cmdReady = true;
			}
		}
		preparedToRun();
		return false;
	}
	if (!modified && index == -1)
		unselectAll();
	selectObject(object);
	if (allowCapture && _world->isObjDraggable(object))
		return true;
	finishAmigaObjectPress(modified);
	return false;
}

void MacVentureEngine::finishAmigaRectangleSelection(WindowReference window, const Common::Array<ObjID> &objects, bool modified, bool doubleClick) {
	if (!isAmiga() || isSessionEnding())
		return;
	modified = modified && (isDejaVu2() || isShadowgate());
	if (objects.empty()) {
		const ObjID owner = _gui->getWindowData(window).objRef;
		if (modified) {
			selectObject(owner);
			finishAmigaObjectPress(true);
		} else {
			if (isDejaVu2() || isShadowgate())
				selectObject(owner);
			beginAmigaSourcePress(owner, false, doubleClick, false);
		}
		return;
	}
	for (ObjID object : objects) {
		if (modified && findObjectInArray(object, _currentSelection) != -1)
			unselectObject(object);
		else
			selectObject(object);
	}
	finishAmigaObjectPress(modified);
}

void MacVentureEngine::handleObjectSelect(ObjID objID, WindowReference win, bool shiftPressed, bool isDoubleClick) {
	if (win == kExitsWindow) {
		win = kMainGameWindow;
	}

	const WindowData &windata = _gui->getWindowData(win);
	const bool nativeDestination = isAmiga() && isDejaVu2() && _selectedControl && _selectedControl != kStartOrResume &&
								   !_currentSelection.empty() && getInvolvedObjects() > 1 && _destObject == 0xffff;
	if (nativeDestination) {
		selectPrimaryObject(objID ? objID : windata.objRef);
		preparedToRun();
		return;
	}

	if (shiftPressed) {
		if (objID == 0) {
			objID = windata.objRef;
		}
		if (objID > 0) {
			if (findObjectInArray(objID, _currentSelection) != -1) {
				unselectObject(objID);
			} else {
				selectObject(objID);
			}
			refreshReady();
			preparedToRun();
		}
	} else {
		if (_selectedControl && _currentSelection.size() > 0 && getInvolvedObjects() > 1 &&
			(!isAmiga() || !isDejaVu2())) {
			if (objID == 0) {
				selectPrimaryObject(windata.objRef);
			} else {
				selectPrimaryObject(objID);
			}
			preparedToRun();
		} else {
			if (objID == 0) {
				unselectAll();
				objID = windata.objRef;
			}
			if (objID > 0) {
				int currentObjectIndex = findObjectInArray(objID, _currentSelection);

				if (currentObjectIndex == -1)
					unselectAll();

				if (isDoubleClick && (!isAmiga() || (currentObjectIndex != -1 && _currentSelection.size() == 1 && !_cmdReady))) {
					selectObject(objID);
					_destObject = objID;
					setDeltaPoint(Common::Point(0, 0));
					if (!_cmdReady && (!isAmiga() || !_selectedControl)) {
						selectControl(kActivateObject);
						_cmdReady = true;
					}
				} else {
					selectObject(objID);
					if (getInvolvedObjects() == 1)
						_cmdReady = true;
					else if (isAmiga() && isDejaVu2() && getInvolvedObjects() == 2)
						refreshReady();
				}
				preparedToRun();
			}
		}
	}
}

void MacVentureEngine::handleObjectDrop(ObjID objID, Common::Point delta, ObjID newParent) {
	_destObject = newParent;
	setDeltaPoint(delta);
	selectControl(kMoveObject);
	// A completed drop has a destination even when it is the desktop (zero).
	// Let the game reject it and enqueue its normal snap-back response.
	_cmdReady = !_currentSelection.empty();
	preparedToRun();
}

void MacVentureEngine::setDeltaPoint(Common::Point newPos) {
	debugC(4, kMVDebugMain, "Update delta: Old(%d, %d), New(%d, %d)",
		_deltaPoint.x, _deltaPoint.y,
		newPos.x, newPos.y);
	_deltaPoint = newPos;
}

void MacVentureEngine::forceAmigaMainUpdate(ObjID object) {
	AmigaGui *gui = static_cast<AmigaGui *>(_gui);
	gui->beginForcedMainUpdate();
	enqueueObject(kFocusWindow, object);
	runObjQueue();
	updateWindow(kMainGameWindow);
	presentScreen();
	gui->finishForcedMainUpdate();
	presentScreen();
}

void MacVentureEngine::updateWindow(WindowReference winID) {
	_gui->updateWindow(winID, true);
}

bool MacVentureEngine::showTextEntry(ObjID text, ObjID srcObj, ObjID destObj) {
	debugC(3, kMVDebugMain, "Showing speech dialog, asset %d from %d to %d", text, srcObj, destObj);
	if (isAmiga()) {
		_textSource = srcObj;
		_textTarget = destObj;
	}
	Common::String title = _world->getText(text, srcObj, destObj);
	_gui->getTextFromUser(title);
	_textEntryPending = true;

	_prepared = false;
	warning("Show text entry: not fully tested");
	return true;
}

void MacVentureEngine::setTextInput(const Common::String &content) {
	_textEntryPending = false;
	_prepared = true;
	_userInput = content;
	if (isAmiga() && !_userInput.empty() && _userInput.lastChar() == ' ')
		_userInput.deleteLastChar();
	_clickToContinue = false;
	_enginePaused = false;
}

void MacVentureEngine::cancelTextInput() {
	if (!_textEntryPending)
		return;

#ifdef MACVENTURE_TRACE_BUILD
	bool canceledScriptResult = _scriptEngine->cancelPendingDialogResult();
#else
	_scriptEngine->cancelPendingDialogResult();
#endif
	_userInput.clear();
	if (!isAmiga() && shouldFixDejaVuSpeechCancel())
		cancelPendingCommand();

	_textEntryPending = false;
	_prepared = true;
	_clickToContinue = false;
	_enginePaused = false;
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("dialog.cancel_text_input", "fixed=1 canceledScriptResult=%d", canceledScriptResult ? 1 : 0);
#endif
}

Common::String MacVentureEngine::getComparisonText(ObjID text) {
	return _world->getText(text, isAmiga() ? _textSource : 0, isAmiga() ? _textTarget : 0);
}

Common::String MacVentureEngine::getUserInput() {
	return _userInput;
}

Common::Path MacVentureEngine::getDiplomaFileName() {
	if (isAmiga())
		return _amigaResources->path(isDejaVu() ? 10 : 9);
	Common::SeekableReadStream *res;
	res = _resourceManager->getResource(MKTAG('S', 'T', 'R', ' '), kDiplomaFilenameID);
	if (!res)
		return "";

	byte length = res->readByte();
	char *fileName = new char[length + 1];
	res->read(fileName, length);
	fileName[length] = '\0';

	Common::U32String result(fileName, Common::kMacRoman);

	delete[] fileName;
	delete res;

	Common::Path path(result);
	if (!strcmp(_gameDescription->gameId, "deja_vu") && !Common::File::exists(path))
		path = Common::Path("Deja Diploma");

	return path;
}

Common::Path MacVentureEngine::getStartGameFileName() {
	if (isAmiga())
		return _amigaResources->path(0);
	Common::SeekableReadStream *res;
	res = _resourceManager->getResource(MKTAG('S', 'T', 'R', ' '), kStartGameFilenameID);
	if (!res)
		return "";

	byte length = res->readByte();
	char *fileName = new char[length + 1];
	res->read(fileName, length);
	fileName[length] = '\0';

	Common::U32String result(fileName, Common::kMacRoman);

	delete[] fileName;
	delete res;

	Common::Path path(result);
	if (!strcmp(_gameDescription->gameId, "deja_vu") && !Common::File::exists(path))
		path = Common::Path("Deja Game");

	return path;
}

const GlobalSettings& MacVentureEngine::getGlobalSettings() const {
	return *_globalSettings;
}

uint16 MacVentureEngine::clampGlobalValue(uint32 attrID, uint16 value) const {
	if (strcmp(_gameDescription->gameId, "deja_vu") ||
		attrID != kDejaVuPoliceTimerGlobal ||
		value <= kDejaVuPoliceTimerMaxSafeValue ||
		!AchMan.shouldApplyCECheat("deja_vu_freeze_police_timer")) {
		return value;
	}

#ifdef MACVENTURE_TRACE_BUILD
	const_cast<MacVentureEngine *>(this)->traceRuntime("cheat.freeze_police_timer", "global=%u requested=%u clamped=%u",
													   attrID, value, kDejaVuPoliceTimerMaxSafeValue);
#endif

	return kDejaVuPoliceTimerMaxSafeValue;
}

bool MacVentureEngine::shouldPreserveAmigaInitialTorch(uint32 currentScriptID, int16 targetScriptID, int16 objectID, int16 globalID) const {
	return isAmiga() && !strcmp(_gameDescription->gameId, "shadowgate") &&
		   currentScriptID == 847 && targetScriptID == 846 && objectID == 483 && globalID == 64 &&
		   AchMan.shouldApplyCECheat("shadowgate_eternal_initial_torch");
}

int16 MacVentureEngine::adjustGlobalValue(uint32 scriptID, ControlAction action, uint32 globalID, int16 oldValue, int16 value) const {
	const uint32 muggerScript = isAmiga() ? kDejaVuAmigaMuggerScript : kDejaVuMuggerScript;
	if (strcmp(_gameDescription->gameId, "deja_vu") ||
		scriptID != muggerScript ||
		action != kHit ||
		globalID != kDejaVuMuggerCounterGlobal ||
		oldValue != kDejaVuMuggerMaxSafeCounter ||
		value != kDejaVuMuggerDeathCounter ||
		!AchMan.shouldApplyCECheat("deja_vu_mugger_wont_kill")) {
		return value;
	}

#ifdef MACVENTURE_TRACE_BUILD
	const_cast<MacVentureEngine *>(this)->traceRuntime("cheat.mugger_wont_kill", "script=%u global=%u old=%d requested=%d clamped=%d",
													   scriptID, globalID, oldValue, value, kDejaVuMuggerMaxSafeCounter);
#endif

	return kDejaVuMuggerMaxSafeCounter;
}

int16 MacVentureEngine::adjustRandomValue(uint32 scriptID, int16 max, int16 value) const {
	const uint32 slotMachineScript = isAmiga() ? kDejaVuAmigaSlotMachineScript : kDejaVuSlotMachineScript;
	const uint32 alligatorScript = isAmiga() ? kDejaVuAmigaSewerAlligatorSpawnScript : kDejaVuSewerAlligatorSpawnScript;
	if (strcmp(_gameDescription->gameId, "deja_vu")) {
		return value;
	}

	if (scriptID == slotMachineScript &&
		max == kDejaVuSlotMachineRollMax &&
		AchMan.shouldApplyCECheat("deja_vu_rig_slot_machine")) {
#ifdef MACVENTURE_TRACE_BUILD
		const_cast<MacVentureEngine *>(this)->traceRuntime("cheat.rig_slot_machine", "script=%u max=%d requested=%d forced=%d",
														   scriptID, max, value, kDejaVuSlotMachineWinningRoll);
#endif
		return kDejaVuSlotMachineWinningRoll;
	}

	if (scriptID == alligatorScript &&
		max == kDejaVuSewerAlligatorRollMax &&
		value == kDejaVuSewerAlligatorSpawnRoll &&
		AchMan.shouldApplyCECheat("deja_vu_no_alligators")) {
#ifdef MACVENTURE_TRACE_BUILD
		const_cast<MacVentureEngine *>(this)->traceRuntime("cheat.no_alligators", "script=%u max=%d requested=%d forced=0",
														   scriptID, max, value);
#endif
		return 0;
	}

	return value;
}

int16 MacVentureEngine::adjustQueuedScript(uint32 scriptID) const {
	const uint32 firstLossScript = isAmiga() ? kDejaVuAmigaSlotMachineFirstLossScript : kDejaVuSlotMachineFirstLossScript;
	const int16 slotMachineScript = isAmiga() ? kDejaVuAmigaSlotMachineScript : kDejaVuSlotMachineScript;
	if (strcmp(_gameDescription->gameId, "deja_vu") ||
		scriptID != firstLossScript ||
		!AchMan.shouldApplyCECheat("deja_vu_rig_slot_machine")) {
		return scriptID;
	}

#ifdef MACVENTURE_TRACE_BUILD
	const_cast<MacVentureEngine *>(this)->traceRuntime("cheat.rig_slot_machine.queue", "requestedScript=%u forcedScript=%u",
													   scriptID, slotMachineScript);
#endif

	return slotMachineScript;
}

int16 MacVentureEngine::adjustScriptResult(uint32 scriptID, ControlAction action, ObjID source, ObjID destination, int16 result) const {
	const uint32 moveValidationScript = isAmiga() ? kDejaVuAmigaMoveValidationScript : kDejaVuMoveValidationScript;
	if (strcmp(_gameDescription->gameId, "deja_vu") ||
		scriptID != moveValidationScript ||
		action != kMoveObject ||
		destination != kDejaVuTrenchCoatObject ||
		result != kDejaVuMoveCapacityFailure ||
		!AchMan.shouldApplyCECheat("deja_vu_unlimited_inventory")) {
		return result;
	}

#ifdef MACVENTURE_TRACE_BUILD
	const_cast<MacVentureEngine *>(this)->traceRuntime("cheat.unlimited_inventory", "script=%u src=%u dest=%u result=%d forced=0",
													   scriptID, source, destination, result);
#endif

	return 0;
}

uint MacVentureEngine::skipScriptCallStackPopCount(uint32 currentScriptID, int16 targetScriptID) const {
	// Suppress possession warnings and expiry without freezing other turn logic.
	if (isAmiga() && !strcmp(_gameDescription->gameId, "uninvited") &&
		currentScriptID == 1078 && targetScriptID == 1071 &&
		AchMan.shouldApplyCECheat("uninvited_disable_possession"))
		return 1;

	const uint32 gunScript = isAmiga() ? kDejaVuAmigaGunScript : kDejaVuGunScript;
	const int16 consumeAmmoScript = isAmiga() ? kDejaVuAmigaGunConsumeAmmoScript : kDejaVuGunConsumeAmmoScript;
	if (strcmp(_gameDescription->gameId, "deja_vu") ||
		currentScriptID != gunScript ||
		targetScriptID != consumeAmmoScript ||
		!AchMan.shouldApplyCECheat("deja_vu_unlimited_ammo")) {
		return 0;
	}

#ifdef MACVENTURE_TRACE_BUILD
	const_cast<MacVentureEngine *>(this)->traceRuntime("cheat.unlimited_ammo", "script=%u skippedCall=%d popArgs=%u",
													   currentScriptID, targetScriptID, kDejaVuGunConsumeAmmoStackArgs);
#endif

	return kDejaVuGunConsumeAmmoStackArgs;
}

// Private engine methods
bool MacVentureEngine::isAmigaSoundInputBlocked() const {
	if (!isAmiga())
		return false;
	if (_waitingForSound)
		return true;
	return !isDejaVu() && !_commandInProgress && !_clickToContinue &&
		   !_gui->isDialogOpen() && !static_cast<AmigaGui *>(_gui)->ownsPointerInput() && isSoundPlaying();
}

void MacVentureEngine::processEvents() {
	if (_deathRequesterPending && _gameState != kGameStateLosing)
		_deathRequesterPending = false;
	if (_deathRequesterPending && !_clickToContinue && _textQueue.empty() && !_consolePendingCharacters && !_gui->isDialogOpen()) {
		_deathRequesterPending = false;
		showLoseGameDialogIfReady();
	}
	Common::Event event;
	// Audio owns entry to the input pump, not each message already being drained.
	const bool deferInput = isAmigaSoundInputBlocked();

	while (true) {
		if (isAmiga() && isSessionEnding()) {
			_amigaDeferredInput.clear();
			break;
		}
		if (!_amigaDeferredInput.empty() && !deferInput) {
			const DeferredAmigaInput input = _amigaDeferredInput.pop();
			event = input.event;
			_inputModifiers = input.modifiers;
			_amigaInputFromMainPort = input.fromMainPort;
		} else {
			if (!_eventMan->pollEvent(event))
				break;
			_inputModifiers = _eventMan->getModifierState();
			_amigaInputFromMainPort = false;
		}
		if (deferInput && (Common::isMouseEvent(event) || event.type == Common::EVENT_KEYDOWN || event.type == Common::EVENT_KEYUP)) {
			_amigaDeferredInput.push({event, _inputModifiers, true});
			continue;
		}
		// Messages queued for game windows cannot operate a newly opened requester.
		if (_amigaInputFromMainPort && _gui->isDialogOpen())
			continue;
		if (_deathRequesterPending && (Common::isMouseEvent(event) || event.type == Common::EVENT_KEYDOWN || event.type == Common::EVENT_KEYUP))
			continue;
		if (_waitingForSound && !isAmiga() &&
			(Common::isMouseEvent(event) || event.type == Common::EVENT_KEYDOWN || event.type == Common::EVENT_KEYUP))
			continue;
		if (_gui->processEvent(event))
			continue;

		switch (event.type) {
		case Common::EVENT_QUIT:
		case Common::EVENT_RETURN_TO_LAUNCHER:
			_gameState = kGameStateQuitting;
			break;
		default:
			break;
		}
	}
	_amigaInputFromMainPort = false;
}

bool MacVentureEngine::isConsoleWriteSuspended() const {
	return _gui->isConsoleWriteSuspended();
}

bool MacVentureEngine::finishAmigaCommandOutput() {
	if (!isAmiga() || isSessionEnding())
		return false;
	// Selection feedback ends before output; command arguments survive paging.
	if (!_amigaFinishingCommand)
		toggleExits();
	updateState(true);
	if (isSessionEnding())
		return false;
	const bool waiting = finishConsoleBlock();
	if (waiting)
		return true;
	updateControls();
	updateExits();
	_gui->finishConsoleCommand();
	return false;
}

bool MacVenture::MacVentureEngine::runScriptEngine() {
	if (isAmiga() && isConsoleWriteSuspended())
		return true;
	debugC(3, kMVDebugMain, "Running script engine");
	if (!_commandInProgress) {
		// Script activation changes the UI choice, not this command's arguments.
		_executingControl = _selectedControl;
		_commandInProgress = true;
	}
	if (_haltedAtEnd) {
		_haltedAtEnd = false;
		if (_scriptEngine->resume(false)) {
			_haltedAtEnd = true;
			return true;
		}
		return false;
	}

	if (_haltedInSelection) {
		_haltedInSelection = false;
		if (_scriptEngine->resume(false)) {
			_haltedInSelection = true;
			return true;
		}
		updateState(true);
		if ((!isAmiga() || isDejaVu()) && finishConsoleBlock())
			return true;
	}

	while (!_currentSelection.empty()) {
		ObjID obj = _currentSelection.front();
		_currentSelection.remove_at(0);
		if (isGameRunning() && (isAmiga() ? isAmigaCommandSourceEligible(obj) : _world->isObjActive(obj))) {
			if (_scriptEngine->runControl(_executingControl, obj, _destObject, _deltaPoint)) {
				_haltedInSelection = true;
				return true;
			}
			updateState(true);
			if ((!isAmiga() || isDejaVu()) && finishConsoleBlock())
				return true;
		}
	}
	if (_executingControl == kStartOrResume) {
		_gameChanged = false;
	} else if (isGameRunning()) {
		if (_scriptEngine->runControl(kTick, _executingControl, _destObject, _deltaPoint)) {
			_haltedAtEnd = true;
			return true;
		}
	}
	return false;
}

void MacVentureEngine::endGame() {
	requestQuit();
}

void MacVentureEngine::updateState(bool pause) {
	_prepared = false;
	if (isAmiga() && isSessionEnding())
		return;
	runObjQueue();
	if (isAmiga() && isSessionEnding())
		return;
	if (isAmiga())
		presentScreen();
	playSounds(pause);
	if (isAmiga() && isSessionEnding())
		return;
	printTexts();
}

void MacVentureEngine::focusPendingWindow() {
	if (_pendingWindowFocus != kNoWindow) {
#ifdef MACVENTURE_TRACE_BUILD
		traceRuntime("engine.window.focus_pending", "window=%d", _pendingWindowFocus);
#endif
		_gui->bringToFront(_pendingWindowFocus);
		_pendingWindowFocus = kNoWindow;
	}
}

static uint objectQueuePriority(ObjectQueueID type, bool amiga) {
	if (amiga) {
		switch (type) {
		case kSetToPlayerParent:
			return 1;
		case kHightlightExits:
			return 6;
		case kAnimateBack:
			return 5;
		default:
			break;
		}
	}
	return type;
}

void MacVentureEngine::observeObjectQueue(const QueuedObject &request, bool selection, WindowReference window) {
	if (!CETestCLI::active())
		return;
	if (_objectQueueObservations.size() == 128)
		_objectQueueObservations.remove_at(0);
	_objectQueueObservations.push_back({++_objectQueueObservationSerial, request, selection, window, _objQueue.size(), _selectedObjs.size()});
}

void MacVentureEngine::runObjQueue() {
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("queue.object.run.begin", "size=%u", (uint)_objQueue.size());
#endif
	while (!_objQueue.empty() && (!isAmiga() || !isSessionEnding())) {
		uint32 biggest = 0;
		uint32 index = 0;
		uint32 temp;
		for (uint i = 0; i < _objQueue.size(); i++) {
			temp = objectQueuePriority(_objQueue[i].id, isAmiga());
			if (temp > biggest) {
				biggest = temp;
				index = i;
			}
		}
		QueuedObject obj = _objQueue[index];
		_objQueue.remove_at(index);
		observeObjectQueue(obj);
#ifdef MACVENTURE_TRACE_BUILD
		traceRuntime("queue.object.run.item", "type=%d obj=%u target=%u parent=%u pos=(%u,%u) remaining=%u",
					 obj.id, obj.object, obj.target, obj.parent, obj.x, obj.y, (uint)_objQueue.size());
#endif
		switch (obj.id) {
		case 0x2:
			focusObjectWindow(obj.object);
			break;
		case 0x3:
			openObject(obj.object);
			break;
		case 0x4:
			closeObject(obj.object);
			break;
		case 0x7:
			checkObject(obj);
			break;
		case 0x8:
			reflectSwap(obj.object, obj.target);
			break;
		case 0xc:
			_world->setObjAttr(_gui->getWindowData(kMainGameWindow).objRef, kAttrContainerOpen, 0);
			_world->setObjAttr(_world->getObjAttr(1, kAttrParentObject), kAttrContainerOpen, 1);
			break;
		case 0xd:
			toggleExits();
			break;
		case 0xe:
			zoomObject(obj.object);
			break;
		default:
			break;
		}
	}
	if (isAmiga() && isSessionEnding()) {
		_objQueue.clear();
		return;
	}
	if (isAmiga())
		static_cast<AmigaGui *>(_gui)->finishObjectUpdates();
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("queue.object.run.end", "size=%u", (uint)_objQueue.size());
#endif
}

void MacVentureEngine::appendConsoleChunk(const Common::String &text) {
	Common::U32String characters(isAmiga() ? Common::String(text.c_str()) : text, Common::kUtf8);
	for (auto &character : characters) {
		if (character == '\r' && !isAmiga())
			character = '\n';
	}
	if (characters.empty())
		return;
	const uint removedRows = _gui->appendConsoleText(characters, !_consolePendingCharacters);
	_consolePageStartRow -= MIN<uint>(_consolePageStartRow, removedRows);
	_consolePendingCharacters += characters.size();
}

void MacVentureEngine::printTexts() {
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("queue.text.run.begin", "size=%u", (uint)_textQueue.size());
#endif
	while (!_textQueue.empty()) {
		if (_gui->isConsoleWriteSuspended())
			return;
		QueuedText text = _textQueue.front();
		_textQueue.remove_at(0);
		switch (text.id) {
		case kTextNumber:
#ifdef MACVENTURE_TRACE_BUILD
			traceRuntime("queue.text.run.item", "type=number value=%u source=%u target=%u", text.asset, text.source, text.destination);
#endif
			appendConsoleChunk(Common::String::format("%d", text.asset));
			if (!isAmiga())
				gameChanged();
			break;
		case kTextNewLine: {
#ifdef MACVENTURE_TRACE_BUILD
			traceRuntime("queue.text.run.item", "type=newline pendingCharacters=%u", _consolePendingCharacters);
#endif
			if (_gui->appendExplicitConsoleReturn() && (isAmiga() || _consolePendingCharacters))
				++_consolePendingCharacters;
			if (!isAmiga())
				gameChanged();
			break;
		}
		case kTextPlain: {
			if (isAmiga()) {
				_textSource = text.source;
				_textTarget = text.destination;
			}
			Common::String renderedText = _world->getText(text.asset, text.source, text.destination);
			checkDejaVuAchievementText(text.asset, text.source, text.destination);
#ifdef MACVENTURE_TRACE_BUILD
			traceRuntime("queue.text.run.item", "type=plain text=%u source=%u target=%u rendered=\"%s\"",
						 text.asset, text.source, text.destination, escapeTraceString(renderedText).c_str());
#endif
			appendConsoleChunk(renderedText);
		}
			if (!isAmiga())
				gameChanged();
			break;
		default:
			break;
		}
	}

#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("queue.text.run.end", "size=%u rowsSincePause=%u pageStart=%u rowCount=%u visibleRows=%u",
				 (uint)_textQueue.size(), _consoleRowsSincePause, _consolePageStartRow,
				 _gui->getConsoleRowCount(), _gui->getConsoleVisibleRows());
#endif
}

bool MacVentureEngine::isSoundPlaying() const {
	return _soundManager && _soundManager->isPlaying();
}

void MacVentureEngine::waitForSound() {
	if (isSoundPlaying()) {
		_gui->cancelInteraction();
		_waitingForSound = true;
		_prepared = false;
	}
}

void MacVentureEngine::cacheGraphic(ObjID object) {
	if (object < _globalSettings->_numObjects)
		_gui->getObjMeasures(object);
}

void MacVentureEngine::cacheSound(ObjID sound) {
	_soundManager->cacheSound(sound);
}

void MacVentureEngine::observeSoundSubmission(const QueuedSound &request) {
	if (!CETestCLI::active() || !isAmiga() || !_gui)
		return;
	SoundSubmissionObservation event = {};
	event.cue = request.reference;
	event.type = request.id;
	event.sceneAvailable = static_cast<AmigaGui *>(_gui)->lastPresentedScene(event.sceneHash, event.paletteHash, event.presentationSequence);
	if (_soundSubmissionObservations.size() == 64)
		_soundSubmissionObservations.remove_at(0);
	_soundSubmissionObservations.push_back(event);
}

void MacVentureEngine::playConsoleFeedback() {
	if (!isAmiga() || !needsClickToContinue() || _waitingForSound || isSessionEnding())
		return;
	const uint32 generation = _soundQueueGeneration;
	auto finishAudio = [this, generation]() {
		_waitingForSound = true;
		while (isSoundPlaying() && !isSessionEnding() && generation == _soundQueueGeneration) {
			Common::Event event;
			while (_eventMan->pollEvent(event)) {
				if (Common::isMouseEvent(event) || event.type == Common::EVENT_KEYDOWN || event.type == Common::EVENT_KEYUP) {
					// Keep occurrence timestamps and FIFO order without dispatching
					// continuation input while the native-equivalent cue owns it.
					_amigaDeferredInput.push({event, _eventMan->getModifierState(), false});
				} else if (event.type == Common::EVENT_QUIT || event.type == Common::EVENT_RETURN_TO_LAUNCHER) {
					_gameState = kGameStateQuitting;
					break;
				} else {
					_gui->processEvent(event);
				}
			}
			if (isSessionEnding() || generation != _soundQueueGeneration)
				break;
			refreshScreen();
			g_system->delayMillis(5);
		}
		_waitingForSound = false;
		if (isSessionEnding())
			_amigaDeferredInput.clear();
		return !isSessionEnding() && generation == _soundQueueGeneration;
	};
	if ((isDejaVu2() || isShadowgate()) && !finishAudio()) {
		if (isSessionEnding())
			_soundManager->stop();
		return;
	}
	const int rate = g_system->getMixer()->getOutputRate();
	// Portable steady-state cue duration; window activation is separate.
	const uint32 frames = rate > 0 ? uint32((uint64(rate) * 140 + 999) / 1000) : 0;
	if (_soundManager->startConsoleFeedback(frames) && !finishAudio() && isSessionEnding())
		_soundManager->stop();
}

void MacVentureEngine::playSounds(bool) {
	const uint32 generation = _soundQueueGeneration;
	auto completeAudio = [this, generation]() {
		_waitingForSound = isSoundPlaying();
		if (_waitingForSound)
			_gui->cancelInteraction();
		while (_waitingForSound && _gameState != kGameStateQuitting && generation == _soundQueueGeneration) {
			processEvents();
			if (_gameState == kGameStateQuitting || generation != _soundQueueGeneration)
				break;
			refreshScreen();
			if (!isSoundPlaying())
				break;
			g_system->delayMillis(5);
		}
		_waitingForSound = false;
		return _gameState != kGameStateQuitting && generation == _soundQueueGeneration;
	};

	while (!_soundQueue.empty() && _gameState != kGameStateQuitting && generation == _soundQueueGeneration) {
		const QueuedSound item = _soundQueue.front();
		_soundQueue.remove_at(0);
		if (item.id == kSoundStop) {
			_soundManager->stop();
			continue;
		}
		const uint repetitions = isAmiga() && isUninvited() && (item.reference == 3 || item.reference == 14)
									 ? 3 + randomForScript(3)
									 : 1;
		bool submitted = true;
		for (uint repeat = 0; repeat < repetitions; ++repeat) {
			// Later interpreters retire prior requests before submitting another cue.
			if (isAmiga() && !isDejaVu() && !completeAudio()) {
				submitted = false;
				break;
			}
			observeSoundSubmission(item);
			_soundManager->playSound(item.reference);
		}
		if (!submitted)
			break;
		const bool sampledDejaVu = isAmiga() && isDejaVu() &&
								   (item.reference == 0 || (item.reference >= 3 && item.reference <= 7));
		const bool score = isAmiga() && ((isDejaVu() && (item.reference == 1 || item.reference == 2)) ||
										 (isDejaVu2() && (item.reference == 4 || item.reference == 8)) ||
										 (isShadowgate() && (item.reference == 15 || item.reference == 18)) ||
										 (isUninvited() && item.reference == 11));
		if ((item.id == kSoundPlayAndWait || sampledDejaVu || score) && !completeAudio())
			break;
	}
	if (_gameState == kGameStateQuitting) {
		_soundQueue.clear();
		_soundManager->stop();
	}
}

Item MacVentureEngine::removeOutlier(Layout &layout, bool flag, Common::Rect rect) {
	int max = flag ? 0x7fff : -0x8000;
	bool first = true;
	int outlier = -1;

	for (int i = 0; i < (int)layout.size(); i++) {
		Common::Rect childBounds = layout.at(i).bounds;
		bool oob = (childBounds.bottom > rect.bottom || childBounds.top < rect.top);
		if (flag)
			oob = !oob;
		if (first && oob) {
			first = false;
			max = flag ? 0x7fff : -0x8000;
		}
		if (first || oob) {
			int center = childBounds.left + childBounds.width() / 2;
			bool over = false;
			if (flag) {
				over = (max >= center);
			} else {
				over = (max <= center);
			}
			if (over) {
				outlier = i;
				max = center;
			}
		}
	}

	return layout.remove(outlier);
}

void MacVentureEngine::cleanUp(WindowReference reference) {
	const WindowData &data = _gui->getWindowData(reference);
	Common::Rect innerDims = isAmiga() ? _gui->getWindowContentBounds(reference) : _gui->findWindow(reference)->getInnerDimensions();
	Common::Rect windowBounds(0, 0, innerDims.width(), innerDims.height());
	windowBounds.translate(data.scrollPos.x, data.scrollPos.y);
	Common::Array<Item> items;

	Layout onScreen, offScreen;
	Layout line, overflow;

	for (int i = data.children.size() - 1; i >= 0; i--) {
		DrawableObject child = data.children[i];
		Common::Rect childBounds = getObjBounds(child.obj);
		if (childBounds.bottom > windowBounds.bottom || childBounds.top < windowBounds.top) {
			offScreen.append(Item{child.obj, childBounds});
		} else if (16 + childBounds.width() > windowBounds.width()) {
			offScreen.append(Item{child.obj, childBounds});
		} else {
			onScreen.append(Item{child.obj, childBounds});
		}
	}

	int y = windowBounds.top + 8;

	while (onScreen.size() || offScreen.size()) {
		int min = 0x7fff;
		int minIdx = -1;
		int height = 0;

		// Find highest element onscreen
		for (int i = onScreen.size() - 1; i >= 0; i--) {
			Item child = onScreen.at(i);
			if (child.bounds.top < min) {
				min = child.bounds.top;
				height = child.bounds.height();
				minIdx = i;
			}
		}

		if (minIdx != -1) {
			// Remove it and put it on line
			line.append(onScreen.remove(minIdx));
			// along with all elements in same line
			bool done;
			do {
				done = true;
				for (int i = onScreen.size() - 1; i >= 0; i--) {
					Item child = onScreen.at(i);
					if (child.bounds.top < min + height) {
						if (height < child.bounds.height()) {
							done = false;
							height = child.bounds.height();
						}
						line.append(onScreen.remove(i));
					}
				}
			} while (!done);
		}
		// Line is too long? Put items back onscreen
		while (line.size() && line.width() > windowBounds.width()) {
			onScreen.append(removeOutlier(line, false, windowBounds));
		}
		// Find line height
		height = 0;
		for (int i = line.size() - 1; i >= 0; i--) {
			Item child = line.at(i);
			if (height < child.bounds.height())
				height = child.bounds.height();
		}
		// While there's room, add offscreen items
		while (offScreen.size() && line.width() < windowBounds.width()) {
			Item outlier = removeOutlier(offScreen, true, windowBounds);

			if (onScreen.size() && outlier.bounds.height() > height) {
				overflow.append(outlier);
			} else if (line.width() + 8 + outlier.bounds.width() <= windowBounds.width()) {
				// Adjust line height
				if (height < outlier.bounds.height())
					height = outlier.bounds.height();
				line.append(outlier);
			} else {
				overflow.append(outlier);
			}
		}
		// Move all overflow back offscreen
		while (overflow.size()) {
			offScreen.append(overflow.remove(0));
		}
		// Is line empty? Put one offscreen item on there
		if (!line.size() && offScreen.size()) {
			Item offscreenItem = offScreen.remove(0);

			if (height < offscreenItem.bounds.height())
				height = offscreenItem.bounds.height();
			line.append(offscreenItem);
		}
		int x = windowBounds.left + 8;
		// Now add line to new positions
		while (line.size()) {
			Item outlier = removeOutlier(line, true, windowBounds);

			Item toAdd;
			toAdd.id = outlier.id;
			toAdd.bounds = Common::Rect(Common::Point(x, y + (height - outlier.bounds.height()) / 2),
										outlier.bounds.width(), outlier.bounds.height());
			items.push_back(toAdd);

			x += outlier.bounds.width() + 8;
		}

		y += height + 8;
	}

	moveItems(items, reference);
}

void MacVentureEngine::messUp(WindowReference reference) {
	const WindowData &data = _gui->getWindowData(reference);
	const Common::Rect inner = isAmiga() ? _gui->getWindowContentBounds(reference) : _gui->findWindow(reference)->getInnerDimensions();
	Common::Array<Item> items;

	for (auto &child : data.children) {
		Common::Point childMeasures = _gui->getObjMeasures(child.obj);
		int scale = inner.height() - childMeasures.y;
		if (scale < 0)
			scale = 0;
		int y = scaleSignedRandomWord(scale, int16(randBetween(0, 0xFFFF))) + data.scrollPos.y;

		scale = inner.width() - childMeasures.x;
		if (scale < 0)
			scale = 0;
		int x = scaleSignedRandomWord(scale, int16(randBetween(0, 0xFFFF))) + data.scrollPos.x;

		items.push_back(Item{child.obj, Common::Rect(Common::Point(x, y), childMeasures.x, childMeasures.y)});
	}

	moveItems(items, reference);
}

void MacVentureEngine::moveItems(Common::Array<Item> &items, WindowReference reference) {
	for (auto &item : items) {
		Common::Point pt = getObjPosition(item.id);
		if (pt.y != item.bounds.top || pt.x != item.bounds.left) {
			_world->setObjAttr(item.id, kAttrPosX, item.bounds.left);
			_world->setObjAttr(item.id, kAttrPosY, item.bounds.top);
			gameChanged();
		}
	}

	runObjQueue();
	updateWindow(reference);
}

void MacVentureEngine::updateControls() {
	selectControl(kNoCommand);
	_gui->clearControls();
	toggleExits();
	resetVars();
}

void MacVentureEngine::resetVars() {
	_executingControl = kNoCommand;
	_commandInProgress = false;
	selectControl(kNoCommand);
	_currentSelection.clear();
	_destObject = 0;
	setDeltaPoint(Common::Point(0, 0));
	_cmdReady = false;
}

void MacVentureEngine::unselectAll() {
	while (!_currentSelection.empty()) {
		unselectObject(_currentSelection.front());
	}
}

void MacVentureEngine::selectObject(ObjID objID) {
	if (isAmiga() && isDejaVu2() && !_currentSelection.empty() &&
		findParentWindow(objID) != findParentWindow(_currentSelection.front()))
		unselectAll();
	if (findObjectInArray(objID, _currentSelection) == -1) {
		_currentSelection.push_back(objID);
	}
	if (findObjectInArray(objID, _selectedObjs) == -1) {
		_selectedObjs.push_back(objID);
		highlightExit(objID);
	}
}

void MacVentureEngine::unselectObject(ObjID objID) {
	int idx = findObjectInArray(objID, _currentSelection);
	if (idx != -1) {
		_currentSelection.remove_at(idx);
	}
	if ((idx = findObjectInArray(objID, _selectedObjs)) != -1) {
		_selectedObjs.remove_at(idx);
		highlightExit(objID);
	}
}


void MacVentureEngine::updateExits() {
	if (isAmiga()) {
		static_cast<AmigaGui *>(_gui)->rebuildExits();
		return;
	}
	_gui->clearExits();
	_gui->unselectExits();

	Common::Array<ObjID> exits = _world->getChildren(_world->getObjAttr(1, kAttrParentObject), true);
	for (uint i = 0; i < exits.size(); i++)
		_gui->updateExit(exits[i]);

	_gui->resetExitBackgroundPattern();
}

int MacVentureEngine::findObjectInArray(ObjID objID, const Common::Array<ObjID> &list) {
	// Find the object in the current selection
	bool found = false;
	uint i = 0;
	while (i < list.size() && !found) {
		if (list[i] == objID) {
			found = true;
		} else {
			i++;
		}
	}
	// HACK, should use iterator
	return found ? (int)i : -1;
}

uint MacVentureEngine::getPrefixNdx(ObjID obj) {
	return _world->getObjAttr(obj, kAttrPrefixes);
}

Common::String MacVentureEngine::getPrefixString(uint flag, ObjID obj) {
	uint ndx = getPrefixNdx(obj);
	ndx = ((ndx) >> flag) & 3;
	if (isAmiga()) {
		const char *articles[] = {"", "the ", "a ", "an "};
		return articles[ndx];
	}
	return ndx ? _decodingNamingArticles->getString(ndx) : Common::String();
}

Common::String MacVentureEngine::getNoun(ObjID ndx) {
	if (isAmiga()) {
		const char *nouns[] = {"", "he", "she", "it", "zipnick"};
		return ndx < ARRAYSIZE(nouns) ? nouns[ndx] : "";
	}
	return _decodingIndirectArticles->getString(ndx);
}

Common::String MacVentureEngine::getConsoleText() const {
	Common::String consoleText = _gui->getConsoleText();
	if (consoleText.size() > kMaxConsoleTextLength) {
		consoleText = consoleText.substr(consoleText.size() - kMaxConsoleTextLength);
	}
	return consoleText;
}

void MacVentureEngine::setConsoleText(const Common::String &text) {
	_gui->setConsoleText(text);
}

void MacVentureEngine::markConsoleTextRestored() {
	const uint rowCount = _gui->getConsoleRowCount();

	_consoleRowsSincePause = 0;
	_consolePageStartRow = rowCount;
	_consolePendingCharacters = 0;
	_consolePaging = false;
	_consoleExplicitPause = false;
	_clickToContinue = false;
	_enginePaused = false;
	_gui->scrollConsoleToRow(rowCount);

#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("console.restore", "rowCount=%u visibleRows=%u pageStart=%u rowsSincePause=%u",
				 rowCount, _gui->getConsoleVisibleRows(), _consolePageStartRow, _consoleRowsSincePause);
#endif
}

void MacVentureEngine::changeConsoleFont(uint16 font, uint16 size) {
	_consolePageStartRow = _gui->setConsoleFont(font, size, _consolePageStartRow);
	if (_consoleRowsSincePause) {
		const uint rows = _gui->getConsoleRowCount();
		_consoleRowsSincePause = rows > _consolePageStartRow ? rows - _consolePageStartRow - 1 : 0;
	}
	if (_clickToContinue)
		_gui->scrollConsoleToPage(_consolePageStartRow);
	else
		_gui->scrollConsoleToRow(_gui->getConsoleRowCount());
}

void MacVentureEngine::highlightExit(ObjID objID) {
	_gui->highlightExitButton(objID);
}

void MacVentureEngine::selectPrimaryObject(ObjID objID) {
	if (objID == _destObject) {
		return;
	}
	int idx;
	debugC(4, kMVDebugMain, "Select primary object (%d)", objID);
	if (_destObject > 0 &&
		(idx = findObjectInArray(_destObject, _selectedObjs)) != -1 &&
		findObjectInArray(_destObject, _currentSelection) == -1) {
		_selectedObjs.remove_at(idx);
		highlightExit(_destObject);
	}
	_destObject = objID;
	if (findObjectInArray(_destObject, _selectedObjs) == -1) {
		_selectedObjs.push_back(_destObject);
		highlightExit(_destObject);
	}

	_cmdReady = true;
}

void MacVentureEngine::focusObjectWindow(ObjID objID) {
	if (objID) {
		WindowReference win = getObjWindow(objID);
		if (win) {
			if (isAmiga())
				_gui->bringToFront(win);
			else
				_pendingWindowFocus = win;
		}
	}
}

void MacVentureEngine::openObject(ObjID objID) {
	if (isAmiga() && !objID)
		return;
	debugC(3, kMVDebugMain, "Open Object[%d] parent[%d] x[%d] y[%d]",
		objID,
		_world->getObjAttr(objID, kAttrParentObject),
		_world->getObjAttr(objID, kAttrPosX),
		_world->getObjAttr(objID, kAttrPosY));

	WindowReference existingWindow = getObjWindow(objID);
	if (existingWindow) {
		if (!isAmiga())
			_pendingWindowFocus = existingWindow;
		return;
	}
	if (objID == _world->getObjAttr(1, kAttrParentObject)) {
		_gui->updateWindowInfo(kMainGameWindow, objID, _world->getChildren(objID, true));
		_gui->updateWindow(kMainGameWindow, _world->getObjAttr(objID, kAttrContainerOpen));
		updateExits();
		const Common::String title = _world->getText(objID, objID, objID);
		_gui->setWindowTitle(kMainGameWindow, isAmiga() ? title : capitalize(title));
	} else { // Open inventory window
		Common::Point p(_world->getObjAttr(objID, kAttrPosX), _world->getObjAttr(objID, kAttrPosY));
		WindowReference invID = _gui->createInventoryWindow(objID);
		Common::String title = _world->getText(objID, objID, objID);
		_gui->setWindowTitle(invID, title);
		_gui->updateWindowInfo(invID, objID, _world->getChildren(objID, true));
		_gui->initializeInventoryScroll(invID);
		_gui->updateWindow(invID, _world->getObjAttr(objID, kAttrContainerOpen));
		if (isAmiga())
			_gui->bringToFront(invID);
		else
			_pendingWindowFocus = invID;
	}
}

void MacVentureEngine::closeObject(ObjID objID) {
	const WindowReference window = getObjWindow(objID);
	if (_pendingWindowFocus == window)
		_pendingWindowFocus = kNoWindow;
	_gui->tryCloseWindow(window, true);
}

void MacVentureEngine::checkObject(QueuedObject old) {
	bool hasChanged = false;
	debugC(3, kMVDebugMain, "Check Object[%d] parent[%d] x[%d] y[%d]",
		old.object,
		old.parent,
		old.x,
		old.y);
	ObjID id = old.object;
	if (id == 1) {
		const bool parentChanged = old.parent != _world->getObjAttr(id, kAttrParentObject);
		if (parentChanged) {
			if (!isAmiga() && old.parent) {
				Common::Array<ObjID> oldParentChildren = _world->getChildren(old.parent, false);
				for (uint i = 0; i < oldParentChildren.size(); i++)
					enqueueObject(kUpdateObject, oldParentChildren[i]);
			}
			enqueueObject(kSetToPlayerParent, id);
		}
		if ((!isAmiga() || (!parentChanged && (isDejaVu2() || isShadowgate()))) &&
			(old.offscreen != !!_world->getObjAttr(id, kAttrInvisible) ||
			 old.invisible != !!_world->getObjAttr(id, kAttrUnclickable))) {
			updateWindow(findParentWindow(id));
		}
	} else if (old.parent != _world->getObjAttr(id, kAttrParentObject) ||
				old.x != _world->getObjAttr(id, kAttrPosX) ||
				old.y != _world->getObjAttr(id, kAttrPosY)) {
		WindowReference oldWin = getObjWindow(old.parent);
		if (oldWin) {
			_gui->removeChild(oldWin, id);
			hasChanged = true;
		}

		WindowReference newWin = findParentWindow(id);
		if (newWin) {
			_gui->addChild(newWin, id);
			hasChanged = true;
		}
	} else if (old.offscreen != !!_world->getObjAttr(id, kAttrInvisible) ||
				old.invisible != !!_world->getObjAttr(id, kAttrUnclickable)) {
		if (isAmiga())
			static_cast<AmigaGui *>(_gui)->refreshObject(id);
		else
			updateWindow(findParentWindow(id));
	}

	if (_world->getObjAttr(id, kAttrIsExit)) {
		if ((!isAmiga() && hasChanged) ||
			old.hidden != !!_world->getObjAttr(id, kAttrHiddenExit) ||
			old.exitx != _world->getObjAttr(id, kAttrExitX) ||
			old.exity != _world->getObjAttr(id, kAttrExitY))
			_gui->updateExit(id);
	}
	WindowReference win = getObjWindow(id);
	ObjID cur = id;
	ObjID root = _world->getObjAttr(1, kAttrParentObject);
	while (cur != root)	{
		if (cur == 0 || !_world->getObjAttr(cur, kAttrContainerOpen)) {
			break;
		}
		cur = _world->getObjAttr(cur, kAttrParentObject);
	}
	if (cur == root) {
		if (win) {
			return;
		}
		enqueueObject(kOpenWindow, id); //open
	} else {
		if (!win) {
			return;
		}
		enqueueObject(kCloseWindow, id); //close
	}

	// Update children
	Common::Array<ObjID> children = _world->getChildren(id, true);
	for (uint i = 0; i < children.size(); i++) {
		enqueueObject(kUpdateObject, children[i]);
	}
}

void MacVentureEngine::reflectSwap(ObjID fromID, ObjID toID) {
	WindowReference from = getObjWindow(fromID);
	WindowReference to = getObjWindow(toID);
	WindowReference tmp = to;
	debugC(3, kMVDebugMain, "Swap Object[%d] to Object[%d], from win[%d] to win[%d] ",
		fromID, toID, from, to);
	if (isAmiga() && from && to)
		_world->setObjAttr(fromID, kAttrContainerOpen, 0);

	if (!to) {
		tmp = from;
	}
	if (tmp) {
		if (!isAmiga()) {
			Common::String newTitle = _world->getText(toID, 0, 0); // Ignores src and targ in the original
			_gui->setWindowTitle(tmp, newTitle);
		}
		if (isAmiga()) {
			static_cast<AmigaGui *>(_gui)->transferWindowInfo(tmp, toID, _world->getChildren(toID, true));
		} else {
			_gui->updateWindowInfo(tmp, toID, _world->getChildren(toID, true));
			updateWindow(tmp);
		}
	}
	if (isAmiga()) {
		const Common::Array<ObjID> children = _world->getChildren(fromID, true);
		for (ObjID child : children)
			_world->setObjAttr(child, kAttrParentObject, toID);
		if (_world->getObjAttr(toID, kAttrIsExit))
			static_cast<AmigaGui *>(_gui)->rebuildExits();
	}
}

void MacVentureEngine::toggleExits() {
	while (!_selectedObjs.empty()) {
		ObjID obj;
		if (isAmiga()) {
			obj = _selectedObjs.front();
			_selectedObjs.remove_at(0);
		} else {
			obj = _selectedObjs.back();
			_selectedObjs.pop_back();
		}
		highlightExit(obj);
		const WindowReference reference = findParentWindow(obj);
		updateWindow(reference);
		if (CETestCLI::active()) {
			QueuedObject request = {};
			request.id = kHightlightExits;
			request.object = obj;
			observeObjectQueue(request, true, reference);
		}
	}
}

void MacVentureEngine::zoomObject(ObjID objID) {
	if (isAmiga() && (isDejaVu() || isUninvited())) {
		getObjWindow(objID);
		return;
	}
	_gui->animateObject(objID);
}

bool MacVentureEngine::isObjEnqueued(ObjID objID) {
	Common::Array<QueuedObject>::const_iterator it;
	for (it = _objQueue.begin(); it != _objQueue.end(); it++) {
		if (it->id == kUpdateObject && it->object == objID) {
			return true;
		}
	}
	return false;
}

bool MacVentureEngine::isGameRunning() {
	return (_gameState == kGameStateInit || _gameState == kGameStatePlaying);
}

ControlAction MacVenture::MacVentureEngine::referenceToAction(ControlType id) {
	switch (id) {
	case MacVenture::kControlExitBox:
		return kActivateObject;//?? Like this in the original
	case MacVenture::kControlExamine:
		return kExamine;
	case MacVenture::kControlOpen:
		return kOpen;
	case MacVenture::kControlClose:
		return kClose;
	case MacVenture::kControlSpeak:
		return kSpeak;
	case MacVenture::kControlOperate:
		return kOperate;
	case MacVenture::kControlGo:
		return kGo;
	case MacVenture::kControlHit:
		return kHit;
	case MacVenture::kControlConsume:
		return kConsume;
	default:
		return kNoCommand;
	}
}

// Data retrieval

bool MacVentureEngine::isPaused() {
	return _paused;
}

bool MacVentureEngine::needsClickToContinue() {
	return _clickToContinue;
}

Common::String MacVentureEngine::getCommandsPausedString() const {
	return Common::String("Click to continue");
}

Common::Path MacVentureEngine::getFilePath(FilePathID id) const {
	if (isAmiga()) {
		const uint indices[] = {0, 0, isDejaVu() ? 8u : 7u, 11, 3, 4, 2, 1, 5};
		return _amigaResources->path(indices[id]);
	}
	Common::Path path(_filenames->getString(id));

	if (!strcmp(_gameDescription->gameId, "deja_vu") && !Common::File::exists(path)) {
		switch (id) {
		case kTitlePathID:
			path = Common::Path("Deja Title");
			break;
		case kSubdirPathID:
			path = Common::Path("Deja Vu 2");
			break;
		case kObjectPathID:
			path = Common::Path("Deja Object");
			break;
		case kFilterPathID:
			path = Common::Path("Deja Filter");
			break;
		case kTextPathID:
			path = Common::Path("Deja Text");
			break;
		case kGraphicPathID:
			path = Common::Path("Deja Graphic");
			break;
		case kSoundPathID:
			path = Common::Path("Deja Sound");
			break;
		default:
			break;
		}
	}

	return path;
}

bool MacVentureEngine::isOldText() const {
	return _oldTextEncoding;
}

const HuffmanLists *MacVentureEngine::getDecodingHuffman() const {
	return _textHuffman;
}

uint32 MacVentureEngine::randBetween(uint32 min, uint32 max) {
	assert(min <= max);
	if (_soundManager)
		_soundManager->service();
	Common::StackLock lock(_randomMutex);
	uint32 value;
	if (_randomKind == 0) {
		value = _rnd->getRandomNumber(max - min) + min;
	} else if (_randomKind == 2) {
		const uint64 range = uint64(max) - min + 1;
		const uint16 word = _amigaRandom.next(range <= 0x10000 ? uint16(range) : 0);
		value = min + (range <= 0x10000 ? uint32(word) : uint32((uint64(word) * range) >> 16));
	} else {
		value = min + uint32((uint64(_macRandom.nextWord()) * (uint64(max) - min + 1)) >> 16);
	}
#ifdef MACVENTURE_TRACE_BUILD
	traceRuntime("engine.random", "min=%u max=%u result=%u", min, max, value);
#endif
	return value;
}

uint16 MacVentureEngine::randomForScript(uint16 bound) {
	if (_randomKind != 2)
		return scaleRandomWord(bound, uint16(randBetween(0, 0xffff)));
	if (_soundManager)
		_soundManager->service();
	Common::StackLock lock(_randomMutex);
	return _amigaRandom.next(bound);
}

uint16 MacVentureEngine::randomWordForSound() {
	Common::StackLock lock(_randomMutex);
	return _randomKind == 0 ? uint16(_rnd->getRandomNumber(0xffff)) : _randomKind == 2 ? _amigaRandom.next(0)
																					   : _macRandom.nextWord();
}

uint32 MacVentureEngine::getRandomSeed() const {
	Common::StackLock lock(_randomMutex);
	return _randomKind == 0 ? _rnd->getSeed() : _randomKind == 2 ? _amigaRandom.getSeed()
																 : _macRandom.getSeed();
}

uint16 MacVentureEngine::getRandomKind() const {
	Common::StackLock lock(_randomMutex);
	return _randomKind;
}

void MacVentureEngine::pauseEngineIntern(bool pause) {
	if (_soundManager)
		_soundManager->setPaused(pause);
	Engine::pauseEngineIntern(pause);
}

uint32 MacVentureEngine::getInvolvedObjects() {
	return getInvolvedObjects(_selectedControl);
}

uint32 MacVentureEngine::getInvolvedObjects(ControlAction control) {
	// If there is no valid control selected, we return a number too big
	// to be useful. There is no control that uses that many objects.
	const uint32 index = uint32(control) - 1;
	const Common::Array<byte> &counts = getGlobalSettings()._cmdArgCnts;
	return index < counts.size() ? counts[index] : 3000;
}

Common::Point MacVentureEngine::getObjPosition(ObjID objID) {
	return Common::Point(_world->getObjAttr(objID, kAttrPosX), _world->getObjAttr(objID, kAttrPosY));
}

bool MacVentureEngine::isObjVisible(ObjID objID) {
	return _world->getObjAttr(objID, kAttrInvisible) == 0;
}

bool MacVentureEngine::isObjClickable(ObjID objID) {
	return _world->getObjAttr(objID, kAttrUnclickable) == 0;
}

bool MacVentureEngine::isObjDraggable(ObjID objID) {
	return _world->isObjDraggable(objID);
}

bool MacVentureEngine::isObjSelected(ObjID objID) {
	int idx = findObjectInArray(objID, _selectedObjs);
	return idx != -1;
}

bool MacVentureEngine::isObjExit(ObjID objID) {
	return _world->getObjAttr(objID, kAttrIsExit);
}

bool MacVentureEngine::isHiddenExit(ObjID objID) {
	return _world->getObjAttr(objID, kAttrHiddenExit);
}

Common::Point MacVentureEngine::getObjExitPosition(ObjID objID) {
	uint x = _world->getObjAttr(objID, kAttrExitX);
	uint y = _world->getObjAttr(objID, kAttrExitY);
	return Common::Point(x, y);
}

ObjID MacVentureEngine::getParent(ObjID objID) {
	return _world->getObjAttr(objID, kAttrParentObject);
}

uint32 MacVentureEngine::getAmigaObjectDimensions(ObjID objID) {
	const AmigaObjectBounds bounds = static_cast<AmigaGui *>(_gui)->getObjectBounds(objID);
	return amigaPackedDimensions(bounds.left, bounds.top, bounds.right, bounds.bottom);
}

bool MacVentureEngine::isAmigaMovePositionAllowed(ObjID object, Common::Point delta) {
	const AmigaObjectBounds bounds = static_cast<AmigaGui *>(_gui)->getObjectBounds(object);
	if (!amigaMoveLeadingCoordinates(bounds.left, bounds.top, delta))
		return false;
	if (!isDejaVu() && !isUninvited())
		return true;

	const int16 left = amigaSignedWord(uint16(uint16(bounds.left) + uint16(delta.x)));
	const int16 top = amigaSignedWord(uint16(uint16(bounds.top) + uint16(delta.y)));
	const int16 right = amigaSignedWord(uint16(uint16(bounds.right) + uint16(delta.x)));
	const int16 bottom = amigaSignedWord(uint16(uint16(bounds.bottom) + uint16(delta.y)));
	return MAX<int16>(left, 4) < MIN<int16>(right, 162) && MAX<int16>(top, 10) < MIN<int16>(bottom, 110);
}

bool MacVentureEngine::isAmigaCommandSourceEligible(ObjID object) {
	if (!isAmiga())
		return _world->isObjActive(object);

	if (!_world->getAncestor(object))
		return false;
	// Negative script words are window reasons or the pending-target sentinel.
	if (getInvolvedObjects(_executingControl) >= 2 && _destObject > 0 && _destObject < 0x8000 && !_world->getAncestor(_destObject))
		return false;
	if (_executingControl != kMoveObject)
		return true;
	if (!_world->isObjDraggable(object))
		return false;
	if (_destObject != _world->getObjAttr(1, kAttrParentObject))
		return true;
	return isAmigaMovePositionAllowed(object, _deltaPoint);
}

Common::Rect MacVentureEngine::getObjBounds(ObjID objID) {
	if (isAmiga()) {
		const AmigaObjectBounds bounds = static_cast<AmigaGui *>(_gui)->getObjectBounds(objID);
		if (bounds.right < bounds.left || bounds.bottom < bounds.top)
			return Common::Rect();
		return Common::Rect(bounds.left, bounds.top, bounds.right, bounds.bottom);
	}
	Common::Point pos = getObjPosition(objID);

	Common::Point measures = _gui->getObjMeasures(objID);
	uint w = measures.x;
	uint h = measures.y;
	return Common::Rect(pos.x, pos.y, pos.x + w, pos.y + h);
}

uint MacVentureEngine::getOverlapPercent(ObjID one, ObjID other) {
	// If it's not the same parent, there's 0 overlap
	if (_world->getObjAttr(one, kAttrParentObject) !=
		_world->getObjAttr(other, kAttrParentObject))
		return 0;

	Common::Rect oneBounds = getObjBounds(one);
	Common::Rect otherBounds = getObjBounds(other);
	return intersectionPercent(oneBounds, otherBounds);
}

WindowReference MacVentureEngine::getObjWindow(ObjID objID) {
	return _gui->getObjWindow(objID);
}

WindowReference MacVentureEngine::findParentWindow(ObjID objID) {
	if (objID == 1) {
		return kSelfWindow;
	}
	ObjID parent = _world->getObjAttr(objID, kAttrParentObject);
	if (parent == 0) {
		return kNoWindow;
	}
	return getObjWindow(parent);
}

Common::Point MacVentureEngine::getDeltaPoint() {
	return _deltaPoint;
}

ObjID MacVentureEngine::getDestObject() {
	return _destObject;
}

ControlAction MacVentureEngine::getSelectedControl() {
	return _selectedControl;
}

ControlAction MacVentureEngine::getExecutingControl() const {
	return _commandInProgress ? _executingControl : _selectedControl;
}

#ifdef MACVENTURE_TRACE_BUILD
void MacVentureEngine::traceRuntime(const char *event, const char *fmt, ...) {
	static Common::DumpFile logFile;
	static bool triedOpen = false;
	static bool didOpen = false;
	static uint traceSeq = 0;

	if (!triedOpen) {
		triedOpen = true;
		didOpen = logFile.open(Common::Path("macventure-trace.log", Common::Path::kNoSeparator));
		if (!didOpen) {
			warning("MACVENTURE_TRACE unable to open macventure-trace.log");
		} else {
			warning("MACVENTURE_TRACE opened macventure-trace.log");
		}
	}

	va_list va;
	va_start(va, fmt);
	Common::String detail = Common::String::vformat(fmt, va);
	va_end(va);

	Common::String line = Common::String::format(
		"MACVENTURE_TRACE %06u ms=%u event=%s state=%d selected=%d dest=%u delta=(%d,%d) detail=\"%s\"\n",
		traceSeq++, g_system ? g_system->getMillis() : 0, event, _gameState, _selectedControl,
		_destObject, _deltaPoint.x, _deltaPoint.y, escapeTraceString(detail).c_str());

	if (didOpen) {
		logFile.write(line.c_str(), line.size());
		logFile.flush();
	}

	warning("%s", line.c_str());
}
#endif

// Data loading

bool MacVentureEngine::loadGlobalSettings() {
	Common::MacResIDArray resArray;

	if ((resArray = _resourceManager->getResIDArray(MKTAG('G', 'N', 'R', 'L'))).size() == 0)
		return false;

	Common::SeekableReadStream *res;
	res = _resourceManager->getResource(MKTAG('G', 'N', 'R', 'L'), kGlobalSettingsID);
	if (res) {
		_globalSettings = new GlobalSettings();
		_globalSettings->loadSettings(res);
		delete res;
		return true;
	}
	return false;
}

bool MacVentureEngine::loadTextHuffman() {
	Common::SeekableReadStream *res = nullptr;
	if (isAmiga()) {
		if (!isDejaVu2())
			return false;
		Common::File *file = new Common::File();
		if (!file->open("text-huffman")) {
			delete file;
			return false;
		}
		res = file;
	} else {
		res = _resourceManager->getResource(MKTAG('G', 'N', 'R', 'L'), kTextHuffmanTableID);
	}
	if (res) {
		if (res->size() < 4) {
			delete res;
			return false;
		}
		uint32 numEntries = res->readUint16BE();
		if (!numEntries || numEntries > 256 || uint64(numEntries) * 4 + 2 > uint64(res->size())) {
			delete res;
			return false;
		}
		res->readUint16BE(); // Skip

		uint32 *masks = new uint32[numEntries];
		for (uint i = 0; i < numEntries - 1; i++) {
			// For some reason there are one lass mask than entries
			masks[i] = res->readUint16BE();
		}
		// make sure array is fully initialized
		masks[numEntries - 1] = 0x10000;
		// by setting the 'last' enttry to 0x10000 (max 16 bit integer + 1) we make sure that the 
		// iteration in TextAsset::decodeHuffmann never fails. This iteration will search for a
		// 16 bit value < mask[i]. If array is not properly set up, we either get a random value for 
		// mask[numEntries - 1] (0 on optimized code). Depending on value, NO entry is found in 
		// huffman table resulting in an out of bounds index. That will ultimately result in assert 
		// failure when accessing an element in _textHuffman.

		uint32 *lengths = new uint32[numEntries];
		for (uint i = 0; i < numEntries; i++) {
			lengths[i] = res->readByte();
		}

		uint32 *values = new uint32[numEntries];
		for (uint i = 0; i < numEntries; i++) {
			values[i] = res->readByte();
		}

		_textHuffman = new HuffmanLists(numEntries, lengths, masks, values);
		debugC(4, kMVDebugMain, "Text is huffman-encoded");

		delete res;
		delete[] masks;
		delete[] lengths;
		delete[] values;
		return true;
	}
	return false;
}

Common::String MacVentureEngine::capitalize(const Common::String &str) const {
	Common::String out(str);
	bool shouldCapitalize = true;

	for (char &c : out) {
		if (shouldCapitalize) {
			c = toupper(c);
			shouldCapitalize = false;
		} else {
			if (c == ' ')
				shouldCapitalize = true;
		}
	}

	return out;
}

// Global Settings
GlobalSettings::GlobalSettings() {
}

GlobalSettings::~GlobalSettings() {

}

void GlobalSettings::loadSettings(Common::SeekableReadStream *dataStream) {
	if (!dataStream || dataStream->size() - dataStream->pos() < 28)
		error("MacVenture: Truncated global settings");
	_numObjects = dataStream->readUint16BE();
	_numGlobals = dataStream->readUint16BE();
	_numCommands = dataStream->readUint16BE();
	_numAttributes = dataStream->readUint16BE();
	_numGroups = dataStream->readUint16BE();
	dataStream->readUint16BE(); // unknown
	_invTop = dataStream->readUint16BE();
	_invLeft = dataStream->readUint16BE();
	_invHeight = dataStream->readUint16BE();
	_invWidth = dataStream->readUint16BE();
	_invOffsetY = dataStream->readUint16BE();
	_invOffsetX = dataStream->readSint16BE();
	_defaultFont = dataStream->readUint16BE();
	_defaultSize = dataStream->readUint16BE();
	if (_numObjects < 2 || !_numGroups || _numGroups > 128 ||
		uint64(_numAttributes) * 4 + uint64(_numCommands) * 2 > uint64(dataStream->size() - dataStream->pos()))
		error("MacVenture: Invalid global settings");
	_attrIndices.clear();
	_attrMasks.clear();
	_attrShifts.clear();

	uint8 *attrIndices = new uint8[_numAttributes];
	dataStream->read(attrIndices, _numAttributes);
	_attrIndices = Common::Array<uint8>(attrIndices, _numAttributes);
	delete[] attrIndices;

	for (int i = 0; i < _numAttributes; i++) {
		_attrMasks.push_back(dataStream->readUint16BE());
	}

	uint8 *attrShifts = new uint8[_numAttributes];
	dataStream->read(attrShifts, _numAttributes);
	_attrShifts = Common::Array<uint8>(attrShifts, _numAttributes);
	delete[] attrShifts;
	for (uint i = 0; i < _numAttributes; ++i) {
		if (_attrShifts[i] >= 16 || (!(_attrIndices[i] & 0x80) && _attrIndices[i] >= _numGroups))
			error("MacVenture: Invalid attribute settings");
	}

	uint8 *cmdArgCnts = new uint8[_numCommands];
	dataStream->read(cmdArgCnts, _numCommands);
	_cmdArgCnts = Common::Array<uint8>(cmdArgCnts, _numCommands);
	delete[] cmdArgCnts;

	uint8 *commands = new uint8[_numCommands];
	dataStream->read(commands, _numCommands);
	_commands = Common::Array<uint8>(commands, _numCommands);
	delete[] commands;
}

} // End of namespace MacVenture
