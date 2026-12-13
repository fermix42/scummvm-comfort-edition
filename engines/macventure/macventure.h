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

#ifndef MACVENTURE_MACVENTURE_H
#define MACVENTURE_MACVENTURE_H

#include "engines/engine.h"
#include "common/scummsys.h"
#include "common/system.h"
#include "common/debug.h"
#include "common/random.h"
#include "common/mutex.h"
#include "common/macresman.h"
#include "common/compression/huffman.h"
#include "common/savefile.h"
#include "common/events.h"
#include "common/queue.h"

#include "gui/debugger.h"

#include "macventure/debug.h"
#include "macventure/macrandom.h"
#include "macventure/amigarandom.h"
#include "macventure/gui.h"
#include "macventure/world.h"
#include "macventure/hufflists.h"
#include "macventure/stringtable.h"
#include "macventure/script.h"
#include "macventure/controls.h"
#include "macventure/windows.h"
#include "macventure/sound.h"
#include "macventure/tick_clock.h"

struct ADGameDescription;

#define GAMEOPTION_DEJA_VU_FREEZE_POLICE_TIMER GUIO_GAMEOPTIONS1
#define GAMEOPTION_DEJA_VU_RIG_SLOT_MACHINE GUIO_GAMEOPTIONS2
#define GAMEOPTION_DEJA_VU_UNLIMITED_AMMO GUIO_GAMEOPTIONS3
#define GAMEOPTION_DEJA_VU_NO_ALLIGATORS GUIO_GAMEOPTIONS4
#define GAMEOPTION_DEJA_VU_UNLIMITED_INVENTORY GUIO_GAMEOPTIONS5
#define GAMEOPTION_DEJA_VU_MUGGER_WONT_KILL GUIO_GAMEOPTIONS6
#define GAMEOPTION_PATCH_DEJA_VU_SPEECH_CANCEL GUIO_GAMEOPTIONS7
#define GAMEOPTION_PATCH_DEJA_VU_EXPANDED_DESKTOP GUIO_GAMEOPTIONS8
#define GAMEOPTION_DEJA_VU_NON_SUNDAY GUIO_GAMEOPTIONS9
#define GAMEOPTION_DEJA_VU_TURN_COUNTER GUIO_GAMEOPTIONS10
#define GAMEOPTION_SHADOWGATE_ETERNAL_INITIAL_TORCH GUIO_GAMEOPTIONS11
#define GAMEOPTION_SHADOWGATE_TURN_COUNTER GUIO_GAMEOPTIONS12
#define GAMEOPTION_UNINVITED_TURN_COUNTER GUIO_GAMEOPTIONS13
#define GAMEOPTION_DEJA_VU2_TURN_COUNTER GUIO_GAMEOPTIONS14
#define GAMEOPTION_UNINVITED_DISABLE_POSSESSION GUIO_GAMEOPTIONS15

namespace MacVenture {

class SaveFileManager;
class AmigaResources;
struct AmigaEngineData;
class PlatformGui;

class Console;
class World;
class ScriptEngine;

class SoundManager;

typedef uint32 ObjID;

enum {
	kScreenWidth = 512,
	kScreenHeight = 342
};

enum {
	kGlobalSettingsID = 0x80,
	kDiplomaGeometryID = 0x81,
	kTextHuffmanTableID = 0x83,
	kDialogBoxTextID = 0x84,
	kDialogBoxDiplomaID = 0x87
};

enum {
	kSaveGameStrID = 0x82,
	kDiplomaFilenameID = 0x83,
	kClickToContinueTextID = 0x84,
	kStartGameFilenameID = 0x85
};

enum FilePathID {
	kMCVID = 1,
	kTitlePathID = 2,
	kSubdirPathID = 3,
	kObjectPathID = 4,
	kFilterPathID = 5,
	kTextPathID = 6,
	kGraphicPathID = 7,
	kSoundPathID = 8
};

const uint kMaxConsoleTextLength = 200000;

class GlobalSettings {
public:
	GlobalSettings();
	~GlobalSettings();

	void loadSettings(Common::SeekableReadStream *dataStream);

// HACK MAybe this should be private, but the class is only here to handle
// memory allocation/deallocation
public:
	uint16 _numObjects;    // number of game objects defined
	uint16 _numGlobals;    // number of globals defined
	uint16 _numCommands;   // number of commands defined
	uint16 _numAttributes; // number of attributes
	uint16 _numGroups;     // number of object groups
	uint16 _invTop;        // inventory window bounds
	uint16 _invLeft;
	uint16 _invHeight;
	uint16 _invWidth;
	uint16 _invOffsetY;    // positioning offset for
	uint16 _invOffsetX;    // new inventory windows
	uint16 _defaultFont;   // default font
	uint16 _defaultSize;   // default font size
	Common::Array<uint8> _attrIndices; // attribute indices into attribute table
	Common::Array<uint16> _attrMasks;   // attribute masks
	Common::Array<uint8> _attrShifts;  // attribute bit shifts
	Common::Array<uint8> _cmdArgCnts;  // command argument counts
	Common::Array<uint8> _commands;    // command buttons
};

enum SaveLoadDialogResult {
	kSaveLoadCanceled,
	kSaveLoadSucceeded,
	kSaveLoadFailed
};

enum GameState {
	kGameStateInit,
	kGameStatePlaying,
	kGameStateWinning,
	kGameStateLosing,
	kGameStateQuitting
};

enum ObjectQueueID {
	kFocusWindow = 2,
	kOpenWindow = 3,
	kCloseWindow = 4,
	kUpdateObject = 7,
	kUpdateWindow = 8,
	kSetToPlayerParent = 12,
	kHightlightExits = 13,
	kAnimateBack = 14
};

struct QueuedObject {
	ObjectQueueID id;
	ObjID object;
	ObjID parent;
	uint x;
	uint y;
	uint exitx;
	uint exity;
	bool hidden;
	bool offscreen;
	bool invisible;
	ObjID target; // For swapping
};

enum TextQueueID {
	kTextNumber = 1,
	kTextNewLine = 2,
	kTextPlain = 3
};

struct QueuedText {
	TextQueueID id;
	ObjID source;
	ObjID destination;
	ObjID asset;
};

enum SoundQueueID {
	kSoundPlay = 1,
	kSoundPlayAndWait = 2,
	kSoundStop = 3
};

struct QueuedSound {
	SoundQueueID id;
	ObjID reference;
};

struct Item {
	ObjID id;
	Common::Rect bounds;
};

class Layout {
public:
	void append(Item item) {
		_items.push_back(item);
		_width += 8 + item.bounds.width();
	}

	Item remove(uint index) {
		Item out = _items.remove_at(index);
		_width -= 8 + out.bounds.width();
		return out;
	}

	Item at(uint index) {
		return _items[index];
	}

	inline uint size() const { return _items.size(); }
	inline int width() const { return _width; }

private:
	int _width = 8;
	Common::Array<Item> _items;
};

class MacVentureEngine : public Engine {

public:
	MacVentureEngine(OSystem *syst, const ADGameDescription *gameDesc);
	~MacVentureEngine() override;

	void initializePath(const Common::FSNode &gamePath) override;

	bool hasFeature(EngineFeature f) const override;

	Common::Error run() override;
	Common::JSONValue *diagnosticState() override;
	Common::JSONValue *testCLIState() override;
	Common::JSONValue *testCLICommand(Common::JSONValue &request) override;

	/** Run the shared chooser; return true only after a successful save or load. */
	bool scummVMSaveLoadDialog(bool isSave);
	SaveLoadDialogResult runSaveLoadDialog(bool isSave);
	void resumeDeathAfterCanceledLoad();
	bool canLoadGameStateCurrently(Common::U32String *msg = nullptr) override;
	bool canSaveGameStateCurrently(Common::U32String *msg = nullptr) override;
	Common::Error loadGameState(int slot) override;
	Common::Error saveGameState(int slot, const Common::String &desc, bool isAutosave = false) override;
	void newGame();
	void setInitialFlags(GameState gameState = kGameStateInit);
	void setNewGameState();

	void reset();
	void resetInternals();
	void resetGui();
	void refreshScreen();
	/** Present pending drawing without the normal idle-loop frame pacing. */
	void presentScreen();
	/** Present and finish a tick wait without dispatching game input. */
	void waitForTicks(int16 ticks);
	void flashMain(int16 ticks);

	// datafiles.cpp
	void loadDataBundle();
	bool loadAmigaDataBundle(Common::String &failure);
	Common::SeekableReadStream *getBorderFile(MVWindowType windowType, bool isActive);

	void requestQuit();
	void requestUnpause();
	void selectControl(ControlAction action);
	void activateScriptControl(ControlAction action);
	void refreshReady();
	void preparedToRun();
	bool isConsoleWriteSuspended() const;
	bool isScriptConsumerPending() const { return _enginePaused || _textEntryPending || _waitingForSound; }
	bool isSessionEnding() const { return _gameState == kGameStateQuitting || shouldQuit(); }
	void gameChanged();
	bool hasUnsavedChanges() const { return _gameChanged; }
	void winGame();
	void loseGame();
	void showLoseGameDialogIfReady();
	void clickToContinue(bool scroll = true);
	void pauseForConsole();
	bool finishConsoleBlock();

	void updateState(bool pause);

	void enqueueObject(ObjectQueueID type, ObjID objID, ObjID target = 0);
	void enqueueText(TextQueueID type, ObjID target, ObjID source, ObjID text);
	void enqueueSound(SoundQueueID type, ObjID target);

	void runObjQueue();
	void printTexts();
	void appendConsoleChunk(const Common::String &text);
	void playSounds(bool pause);
	void playConsoleFeedback();
	void focusPendingWindow();

	Item removeOutlier(Layout &layout, bool flag, Common::Rect rect);
	void cleanUp(WindowReference reference);
	void messUp(WindowReference reference);
	void moveItems(Common::Array<Item> &items, WindowReference reference);

	void unselectAll();
	void selectObject(ObjID objID);
	void handleObjectSelect(ObjID objID, WindowReference win, bool shiftPressed, bool isDoubleClick);
	/** Install Amiga selection feedback before a possible pointer capture. */
	bool beginAmigaObjectPress(ObjID object, WindowReference window, bool modified, bool doubleClick, bool allowCapture);
	bool beginAmigaSourcePress(ObjID object, bool modified, bool doubleClick, bool allowCapture);
	void finishAmigaObjectPress(bool modified);
	void finishAmigaRectangleSelection(WindowReference window, const Common::Array<ObjID> &objects, bool modified, bool doubleClick);
	bool isAmigaCommandCapturePending() const;
	bool isAmigaDestinationPending() const { return isAmiga() && _selectedControl && _destObject == 0xffff && !_currentSelection.empty(); }
	void handleObjectDrop(ObjID objID, Common::Point delta, ObjID newParent);
	void setDeltaPoint(Common::Point newPos);
	void focusObjectWindow(ObjID objID);
	void updateWindow(WindowReference winID);
	void forceAmigaMainUpdate(ObjID object);

	bool showTextEntry(ObjID text, ObjID srcObj, ObjID destObj);
	void setTextInput(const Common::String &content);
	void cancelTextInput();
	Common::String getUserInput();
	Common::String getComparisonText(ObjID text);

	// Data retrieval
	Common::Path getDiplomaFileName();
	Common::Path getStartGameFileName();
	bool isPaused();
	bool needsClickToContinue();
	Common::String getCommandsPausedString() const;
	const GlobalSettings &getGlobalSettings() const;
	Common::Path getFilePath(FilePathID id) const;
	bool isOldText() const;
	const HuffmanLists *getDecodingHuffman() const;
	uint32 randBetween(uint32 min, uint32 max);
	uint16 randomWordForSound();
	uint16 randomForScript(uint16 bound);
	uint32 getRandomSeed() const;
	uint16 getRandomKind() const;
	void pauseEngineIntern(bool pause) override;
	uint32 getInvolvedObjects();
	uint32 getInvolvedObjects(ControlAction control);
	int findObjectInArray(ObjID objID, const Common::Array<ObjID> &list);
	uint getPrefixNdx(ObjID obj);
	Common::String getPrefixString(uint flag, ObjID obj);
	Common::String getNoun(ObjID ndx);
	ScriptEngine *getScriptEngine() const { return _scriptEngine; }
	Common::Array<ObjID> &getSelectedObjects() { return _selectedObjs; }
	GameState getGameState() const { return _gameState; }
	uint16 getScenario() const;
	bool isSoundPlaying() const;
	void waitForSound();
	bool isWaitingForSound() const { return _waitingForSound; }
	/** Modifier state captured when the current input event was polled. */
	int getInputModifiers() const { return _inputModifiers; }
	bool isAmigaInputFromMainPort() const { return _amigaInputFromMainPort; }
	bool isAmigaSoundInputBlocked() const;
	void cacheGraphic(ObjID object);
	void cacheSound(ObjID sound);

	Common::String getConsoleText() const;
	void setConsoleText(const Common::String &text);
	void markConsoleTextRestored();
	void changeConsoleFont(uint16 font, uint16 size);
	uint16 clampGlobalValue(uint32 attrID, uint16 value) const;
	int16 adjustGlobalValue(uint32 scriptID, ControlAction action, uint32 globalID, int16 oldValue, int16 value) const;
	int16 adjustRandomValue(uint32 scriptID, int16 max, int16 value) const;
	int16 adjustQueuedScript(uint32 scriptID) const;
	int16 adjustScriptResult(uint32 scriptID, ControlAction action, ObjID source, ObjID destination, int16 result) const;
	uint skipScriptCallStackPopCount(uint32 currentScriptID, int16 targetScriptID) const;
	bool shouldPreserveAmigaInitialTorch(uint32 currentScriptID, int16 targetScriptID, int16 objectID, int16 globalID) const;
	bool isAmiga() const;
	const AmigaResources &getAmigaResources() const { return *_amigaResources; }
	const AmigaEngineData &getAmigaEngineData() const { return *_amigaEngineData; }
	bool isDejaVu() const;
	bool isDejaVu2() const;
	bool isShadowgate() const;
	bool isUninvited() const;
	bool usesBreadthFirstChildren() const;
	/** Return the deferred-entry bound for a matched interpreter variant, or zero. */
	uint16 getDeferredCallLimit() const;
	void checkDejaVuAchievementScript(uint32 scriptID, ControlAction action, ObjID source, ObjID destination);
	void checkDejaVuAchievementText(ObjID textID, ObjID source, ObjID destination);
	void checkDejaVuAchievementObjectChange(ObjID objID, uint32 attrID, int16 oldValue, int16 newValue);
	void checkDejaVuAchievementGlobalChange(uint32 scriptID, ControlAction action, uint32 globalID, int16 oldValue, int16 newValue);

	// Attributes consult
	Common::Point getObjPosition(ObjID objID);
	bool isObjVisible(ObjID objID);
	bool isObjClickable(ObjID objID);
	bool isObjDraggable(ObjID objID);
	bool isObjSelected(ObjID objID);
	bool isObjExit(ObjID objID);
	bool isHiddenExit(ObjID objID);
	Common::Point getObjExitPosition(ObjID objID);
	ObjID getParent(ObjID objID);

	// Utils
	ControlAction referenceToAction(ControlType id);

	// Encapsulation HACK
	Common::Rect getObjBounds(ObjID objID);
	uint32 getAmigaObjectDimensions(ObjID objID);
	/** Native move eligibility tests signed leading words, including negative coordinates. */
	bool isAmigaMovePositionAllowed(ObjID object, Common::Point delta);
	/** Apply title-specific Amiga command gates without changing Macintosh policy. */
	bool isAmigaCommandSourceEligible(ObjID object);
	uint getOverlapPercent(ObjID one, ObjID other);

	WindowReference getObjWindow(ObjID objID);
	WindowReference findParentWindow(ObjID objID);

	Common::Point getDeltaPoint();
	ObjID getDestObject();
	ControlAction getSelectedControl();
	/** Return the command retained for the current batch, including suspension. */
	ControlAction getExecutingControl() const;
	bool isCommandInProgress() const { return _commandInProgress; }
	bool shouldUseExpandedDesktop() const;
	bool shouldShowDejaVuTurnCounter() const;
	int getDejaVuTurnCount();
	bool shouldShowAmigaTurnCounter() const;
	int getAmigaTurnCount();
	int adjustWeekday(int weekday) const;
	int getDesktopWidth() const { return _desktopWidth; }
	int getDesktopHeight() const { return _desktopHeight; }

#ifdef MACVENTURE_TRACE_BUILD
	void traceRuntime(const char *event, const char *fmt, ...);
#endif

private:
	void processEvents();

	bool runScriptEngine();
	bool finishAmigaCommandOutput();
	void endGame();
	void updateControls();
	void resetVars();

	void unselectObject(ObjID objID);
	void highlightExit(ObjID objID);
	void selectPrimaryObject(ObjID objID);
	void updateExits();

	// Object queue methods
	void openObject(ObjID objID);
	void closeObject(ObjID objID);
	void checkObject(QueuedObject objID);
	void reflectSwap(ObjID fromID, ObjID toID);
	void toggleExits();
	void zoomObject(ObjID objID);

	bool isObjEnqueued(ObjID obj);

	bool isGameRunning();
	bool shouldFixDejaVuSpeechCancel() const;
	void cancelPendingCommand();
	void noteDejaVuAchievementEvent(const Common::String &event);
	bool isDejaVuObjectInInventory(ObjID objID);
	void checkDejaVuAchievementInventory();
	void updateDejaVuAchievementMask(const char *key, uint32 bit, uint32 completeMask, const Common::String &event);

	// Data loading
	bool loadGlobalSettings();
	bool loadTextHuffman();

	const char *getGameFileName() const;

	Common::String capitalize(const Common::String &str) const;

private: // Attributes

	const ADGameDescription *_gameDescription;
	Common::RandomSource *_rnd;
	MacRandom _macRandom;
	AmigaRandom _amigaRandom;
	uint16 _randomKind;
	Common::Mutex _randomMutex;

	Common::MacResManager *_resourceManager;

	PlatformGui *_gui;
	AmigaResources *_amigaResources = nullptr;
	AmigaEngineData *_amigaEngineData = nullptr;
	ObjID _textSource = 0;
	ObjID _textTarget = 0;
	World *_world;
	ScriptEngine *_scriptEngine;

	// String tables
	StringTable *_filenames;
	StringTable *_decodingDirectArticles;
	StringTable *_decodingNamingArticles;
	StringTable *_decodingIndirectArticles;

	SoundManager *_soundManager;

	Common::FSNode _gamePath;
	Common::Archive *_dataBundle;

	// Engine state
	GameState _gameState;
	bool _deathRequesterPending = false;
	GlobalSettings *_globalSettings;
	HuffmanLists *_textHuffman;
	bool _oldTextEncoding;
	bool _paused, _halted, _cmdReady, _prepared;
	bool _haltedAtEnd, _haltedInSelection;
	bool _gameChanged;
	bool _clickToContinue;
	bool _enginePaused;
	bool _textEntryPending;
	bool _waitingForSound;
	struct DeferredAmigaInput {
		Common::Event event;
		int modifiers;
		bool fromMainPort;
	};
	Common::Queue<DeferredAmigaInput> _amigaDeferredInput;
	bool _amigaInputFromMainPort = false;
	int _inputModifiers = 0;
	WindowReference _pendingWindowFocus;
	uint32 _nextFrameTime;
	MacTickClock _tickClock;
	uint _consoleRowsSincePause;
	uint _consolePageStartRow;
	int _desktopWidth;
	int _desktopHeight;

	Common::Array<QueuedObject> _objQueue;
	struct ObjectQueueObservation {
		uint32 sequence;
		QueuedObject request;
		bool selection;
		WindowReference window;
		uint pending;
		uint selected;
	};
	Common::Array<ObjectQueueObservation> _objectQueueObservations;
	uint32 _objectQueueObservationSerial = 0;
	void observeObjectQueue(const QueuedObject &request, bool selection = false, WindowReference window = kNoWindow);
	Common::Array<QueuedObject> _inQueue;
	Common::Array<QueuedSound> _soundQueue;
	struct SoundSubmissionObservation {
		ObjID cue;
		SoundQueueID type;
		uint32 sceneHash;
		uint32 paletteHash;
		uint32 presentationSequence;
		bool sceneAvailable;
	};
	Common::Array<SoundSubmissionObservation> _soundSubmissionObservations;
	void observeSoundSubmission(const QueuedSound &request);
	uint32 _soundQueueGeneration = 0;
	Common::Array<QueuedText> _textQueue;

	// Selections
	ObjID _destObject;
	ControlAction _selectedControl;
	ControlAction _executingControl;
	bool _commandInProgress;
	bool _amigaFinishingCommand = false;
	Common::Array<ObjID> _currentSelection;
	Common::Array<ObjID> _selectedObjs;
	Common::Point _deltaPoint;
	Common::String _userInput;

	uint32 _consolePendingCharacters = 0;
	bool _consolePaging = false;
	bool _consoleExplicitPause = false;
	bool _consoleExplicitAfterWrite = false;
};


class Console : public GUI::Debugger {
public:
	Console(MacVentureEngine *vm) {}
	~Console(void) override {}
};
} // End of namespace MacVenture

#endif
