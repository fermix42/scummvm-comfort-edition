// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_GUI_H
#define MACVENTURE_AMIGA_GUI_H

#include "macventure/platform_gui.h"
#include "common/ptr.h"
#include "macventure/amiga_pointer.h"
#include "macventure/amiga_geometry.h"
#include "macventure/amiga_console_history.h"
#include "macventure/amiga_console_input.h"
#include "macventure/amiga_click.h"
#include "macventure/amiga_menu_sound.h"
#include "macventure/image.h"
#include "macventure/tick_clock.h"
#include "graphics/fonts/amigafont.h"

namespace MacVenture {
class MacVentureEngine;
class AmigaGui : public PlatformGui {
public:
	explicit AmigaGui(MacVentureEngine *engine);
	~AmigaGui() override;
	static bool validateResources(Common::String &failure);
	void reloadInternals() override;
	void initializeSelfScroll(Common::Point position);
	void refreshObject(ObjID object);
	void displayBeep();
	bool updateDisplayBeep();
	void draw() override;
	void markRedraw() override;
	Common::JSONValue *diagnosticState() override;
	void observePresentedScene(uint32 millis) override;
	Common::JSONValue *sceneFrameState() const override;
	/** Read the last test-observed presentation without drawing or measuring. */
	bool lastPresentedScene(uint32 &hash, uint32 &paletteHash, uint32 &sequence) const;
	void drawStartup() override;
	void drawTitle() override;
	bool loadDiploma() override;
	void clearControls() override;
	void setScriptControl(uint16 control) override;
	bool processEvent(Common::Event &event) override;
	bool hasPendingObjectCapture() const { return _pointerDown && _objectCapture; }
	bool hasPendingCommandCapture() const { return _pointerDown && (_objectCapture || _gesture == kRectangleSelection); }
	bool ownsPointerInput() const { return _pointerDown || _menuOpen; }
	void processPendingMenuAction() override;
	void updateWindow(WindowReference winID, bool containerOpen) override;
	bool invertWindowColors(WindowReference winID) override;
	WindowReference createInventoryWindow(ObjID objRef) override;
	bool tryCloseWindow(WindowReference winID, bool animate = false) override;
	void resetWindows() override;
	bool hasPendingInteraction() const override;
	void cancelInteraction() override;
	void captureSaveExtras(SaveExtras &state) override;
	void restoreSaveExtras(const SaveExtras &state) override;
	void highlightExitButton(ObjID objID) override;
	Common::Point getObjMeasures(ObjID obj) override;
	/** Return displayed-child geometry without remeasuring logical attributes. */
	bool getCachedObjectBounds(ObjID object, AmigaObjectBounds &bounds);
	AmigaObjectBounds getObjectBounds(ObjID object);
	WindowReference getObjWindow(ObjID objID) override;
	const WindowData &getWindowData(WindowReference reference) override;
	Common::Rect getWindowContentBounds(WindowReference reference) override { return content(reference); }
	Graphics::MacWindow *findWindow(WindowReference reference) const override;
	uint setConsoleFont(uint16 font, uint16 size, uint firstRow) override;
	void bringToFront(WindowReference window) override;
	void setWindowTitle(WindowReference winID, const Common::String &string) override;
	void updateWindowInfo(WindowReference ref, ObjID objID, const Common::Array<ObjID> &children) override;
	void transferWindowInfo(WindowReference ref, ObjID object, const Common::Array<ObjID> &children);
	void initializeInventoryScroll(WindowReference ref) override;
	void addChild(WindowReference target, ObjID child) override;
	void removeChild(WindowReference target, ObjID child) override;
	void animateObject(ObjID object) override;
	void clearExits() override;
	void rebuildExits();
	void finishObjectUpdates();
	/** Preserve the displayed main image while forced updates prepare its backing. */
	void beginForcedMainUpdate();
	void finishForcedMainUpdate();
	void unselectExits() override;
	void updateExit(ObjID id) override;
	void resetExitBackgroundPattern() override;
	Common::String getConsoleText() const override;
	uint32 getConsoleTextSize() const override;
	void setConsoleText(const Common::String &text) override;
	uint appendConsoleText(const Common::U32String &text, bool startBlock) override;
	bool appendConsoleReturn() override;
	bool appendExplicitConsoleReturn() override;
	bool usesEncodedConsoleHistory() const override;
	bool usesSynchronousConsoleWriter() const override;
	bool isConsoleWriteSuspended() const override;
	bool hasUnreadConsoleOutput() const override;
	bool hasPendingConsoleOutput() const override;
	void advanceConsolePage() override;
	void acceptConsoleContinuation();
	void finishConsoleCommand() override;
	void beginConsoleContinuation() override;
	void endConsoleContinuation() override;
	uint32 getConsoleCharacterCount() const override;
	uint getConsoleRowAtCharacter(uint32 character) override;
	uint getConsoleFirstVisibleRow() override;
	void scrollConsoleToRow(uint row) override;
	void scrollConsoleToPage(uint row) override;
	uint getConsoleRowCount() override;
	uint getConsoleVisibleRows() override;
	void setWaitCursor(bool wait) override;
	void showPrebuiltDialog(PrebuiltDialogs type, const Common::String &title = "") override;
	bool isDialogOpen() override;
	void getTextFromUser(Common::String &title) override;

private:
	void cacheObjectBounds(WindowReference reference, ObjID object, bool inserted);
	void refreshObjectBounds(WindowReference reference, const AmigaObjectBounds *damage = nullptr);
	Common::Point objectPaintPosition(WindowReference reference, ObjID object) const;
	struct SceneRaster;
	void invalidateScene(WindowReference reference);
	void damageObject(WindowReference reference, ObjID object, bool inserted);
	void composeSceneRegion(WindowReference reference, SceneRaster &scene, Graphics::ManagedSurface &target, Common::Rect region, bool selection);
	WindowData &window(WindowReference reference);
	Common::Rect content(WindowReference reference) const;
	Common::Point minimumWindowSize(WindowReference reference) const;
	Common::Point objectOrigin(WindowReference reference) const;
	Common::Rect selectionBounds(Common::Point end) const;
	Common::Rect selectionQueryBounds(Common::Point end);
	void completeRectangleSelection(Common::Point end);
	uint consoleColumns() const;
	uint consoleRows() const;
	uint consoleScrollPageCharacters(bool manual = false) const;
	void scrollConsoleToPot(uint16 pot, bool reflow = false);
	void updateConsoleScrollBar(uint row);
	Common::Rect menuBounds(int menu) const;
	Common::Rect aboutPeopleBounds() const;
	int menuAtHeading(Common::Point point) const;
	int menuItemAt(Common::Point point) const;
	Common::Rect commandBounds(uint index);
	WindowReference at(Common::Point point) const;
	ImageAsset *asset(ObjID object);
	void frame(const WindowData &data);
	void objects(WindowReference reference);
	void selfBitmap();
	void updateExitMarker(ObjID object);
	void paintExitMarker(ObjID object, Common::Point point);
	void resizeExits();
	ObjID pickExit(Common::Point point) const;
	void handleDiplomaEvent(const Common::Event &event);
	void updateDiplomaCursor();
	void drawDiplomaName(Graphics::ManagedSurface &surface, bool editing);
	void text(const Common::String &value, int x, int y, byte pen, int width);
	int inputTextLeft(const Common::String &visibleText) const;
	Common::Rect restartButtonBounds(uint index) const;
	Common::String restartButtonLabel(uint index) const;
	void layoutConsole();
	struct ScrollLimits {
		int left, top, right, bottom;
	};
	ScrollLimits scrollLimits(WindowReference reference);
	void clampScroll(WindowReference reference);
	Common::Rect verticalScrollTrack(WindowReference reference) const;
	Common::Rect verticalScrollKnob(WindowReference reference);
	Common::Rect horizontalScrollTrack(WindowReference reference) const;
	Common::Rect horizontalScrollKnob(WindowReference reference);
	void smallText(const Common::String &value, int x, int y, byte pen, int width);
	void menuAction(uint action, bool discardConfirmed = false);
	void finishUnsavedMenuAction(bool proceed);
	void picture(const Common::Path &path);
	void printDiploma();
	MacVentureEngine *_engine;
	Graphics::ManagedSurface _screen;
	Graphics::ManagedSurface _selfRaster;
	bool _selfNeedsPaint = true;
	bool _selfFrameActive = false;
	Common::Point _selfObjectPosition;
	Common::Point _outlineOrigin;
	Common::Point _initialSelfScroll;
	Common::String _selfFrameTitle;
	Graphics::ManagedSurface _diploma;
	Graphics::ManagedSurface _continuePicture;
	Graphics::ManagedSurface _commandPictures[8];
	uint16 _scriptControl = 0;
	bool _scriptControlSet = false;
	Common::String _diplomaName;
	Common::Rect _diplomaNameBounds;
	uint _diplomaCursor = 0, _diplomaFirstChar = 0, _diplomaMaxChars = 34;
	bool _diplomaNameActive = true;
	bool _diplomaClearEmptyName = false;
	bool _showDiploma = false;
	Common::Array<byte> _diplomaPalette;
	byte _diplomaInk = 1;
	Graphics::AmigaFont *_font;
	Graphics::AmigaFont *_smallFont;
	AmigaPointer _pointers[2];
	bool _cursorBusy = false, _cursorInstalled = false;
	Container *_graphics;
	Common::HashMap<ObjID, ImageAsset *> _assets;
	struct CachedObjectBounds {
		AmigaObjectBounds bounds;
		Common::Point position, size;
		bool visible;
		ObjID parent;
		WindowReference window;
		bool pendingMeasurement;
	};
	struct SceneRaster {
		Graphics::ManagedSurface image, background;
		Common::Array<Common::Rect> damage;
		Common::Point scroll;
		bool backgroundDirty = true;
	};
	Common::HashMap<uint32, Common::SharedPtr<SceneRaster>> _sceneRasters;
	Common::HashMap<ObjID, CachedObjectBounds> _objectBounds;
	Common::Array<WindowData> _windows;
	Common::Array<WindowReference> _stack;
	WindowReference _active = kMainGameWindow;
	Common::String _console, _input, _prompt;
	AmigaConsoleHistory _consoleHistory;
	AmigaConsoleInputSession _consoleInputSession;
	Common::ScopedPtr<AmigaLegacyConsolePage> _legacyConsolePage;
	void enableLegacyConsolePage();
	void syncLegacyConsolePage(bool updateScrollBar = true);
	bool _encodedConsoleEnabled = true;
	void enableEncodedConsoleHistory();
	void renderEncodedConsolePage(bool automatic);
	Common::Array<Common::String> _lines;
	Common::Array<uint32> _lineStarts;
	uint _consoleRow = 0;
	uint32 _consoleCharacter = 0xffffffff;
	uint32 _consoleBlockStart = 0;
	uint16 _consolePot = 0, _consoleBody = 65535;
	uint16 _consoleGesturePot = 0;
	int _consoleGestureKnob = 0;
	bool _consoleThumbPositioned = false;
	struct ExitMarker {
		ObjID object;
		Common::Point point;
	};
	Common::Array<ExitMarker> _exitMarkers;
	Graphics::ManagedSurface _exitRaster;
	bool _exitRebuildAtDrain = false;
	bool _mainSceneDirtyAtDrain = false;
	ObjID _selectedExit = 0;
	bool _mainInverted = false;
	bool _displayBeepActive = false;
	uint32 _displayBeepStarted = 0;
	uint32 _displayBeepDuration = 0;
	AmigaBeepClock _displayBeepClock;
	Graphics::ManagedSurface _forcedMainImage;
	bool _suppressMainCopy = false;
	bool _mainPictureOriginClear = false, _mainPicturePresented = false;
	struct SceneFrame {
		uint32 hash, paletteHash, firstMillis, lastMillis, presentations;
	};
	Common::Array<SceneFrame> _sceneFrames;
	uint32 _scenePresentationSequence = 0;
	uint _dialog = 0;
	uint _inputCursor = 0;
	bool _inputActive = false;
	int _menu = -1, _menuRow = -1;
	bool _menuOpen = false, _menuEnabled = false;
	int _pendingMenuAction = -1;
	int _unsavedMenuAction = -1;
	AmigaMenuSoundCounter _menuSoundCounter;
	Common::Array<int16> _pendingMenuSounds;
	bool _aboutExpanded = false;
	Common::Array<Common::String> _aboutRows, _aboutPeople;
	bool _dirty = true, _pointerDown = false, _moved = false;
	bool _objectCapture = false, _modifiedObjectCapture = false;
	bool _modifiedRectangleCapture = false;
	WindowReference _gestureWindow = kNoWindow;
	ObjID _gestureObject = 0;
	uint _gesture = 0;
	enum { kRectangleSelection = 4 };
	Common::Point _press, _last, _gestureScroll;
	int _pressModifiers = 0;
	Common::Point _inventoryScrollPreview;
	Common::Rect _gestureBounds;
	int _consoleScrollPreview = 0;
	Common::Rect _exitBaseline;
	AmigaClickHistory _clickHistory;
	bool _doubleClick = false;
	bool dispatchObjectPress(ObjID object, WindowReference reference, bool allowCapture);
	bool completeRectangleButton(const Common::Event &event);
	bool ownsCaptureKey(const Common::Event &event) const;
	void dispatchMenuPick(int menu, int row);
};
} // namespace MacVenture
#endif
