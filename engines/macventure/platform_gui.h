// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_PLATFORM_GUI_H
#define MACVENTURE_PLATFORM_GUI_H

#include "common/events.h"
#include "common/formats/json.h"
#include "common/ustr.h"
#include "macventure/windows.h"
#include "macventure/prebuilt_dialogs.h"

namespace Graphics {
class MacWindow;
}
namespace MacVenture {
struct SaveExtras;
/** Shared engine-facing contract. Platform implementations own chrome and events. */
class PlatformGui {
public:
	virtual ~PlatformGui() {}
	virtual void reloadInternals() = 0;
	virtual void draw() = 0;
	virtual void markRedraw() = 0;
	virtual Common::JSONValue *diagnosticState() = 0;
	virtual void observePresentedScene(uint32 millis) = 0;
	virtual Common::JSONValue *sceneFrameState() const = 0;
	/** Optional startup image retained while the engine loads its world. */
	virtual void drawStartup() {}
	virtual void drawTitle() = 0;
	virtual bool loadDiploma() = 0;
	virtual void clearControls() = 0;
	/** Script gadget selection does not dispatch a user command. */
	virtual void setScriptControl(uint16 control) {}
	virtual bool processEvent(Common::Event &event) = 0;
	/** Dispatch platform menu selections after the current command has unwound. */
	virtual void processPendingMenuAction() {}
	virtual void updateWindow(WindowReference winID, bool containerOpen) = 0;
	virtual bool invertWindowColors(WindowReference winID) = 0;
	virtual WindowReference createInventoryWindow(ObjID objRef) = 0;
	virtual bool tryCloseWindow(WindowReference winID, bool animate = false) = 0;
	virtual void resetWindows() = 0;
	virtual bool hasPendingInteraction() const = 0;
	virtual void cancelInteraction() = 0;
	virtual void captureSaveExtras(SaveExtras &state) = 0;
	virtual void restoreSaveExtras(const SaveExtras &state) = 0;
	virtual void highlightExitButton(ObjID objID) = 0;
	virtual Common::Point getObjMeasures(ObjID obj) = 0;
	virtual WindowReference getObjWindow(ObjID objID) = 0;
	virtual const WindowData &getWindowData(WindowReference reference) = 0;
	virtual Common::Rect getWindowContentBounds(WindowReference reference) { return getWindowData(reference).bounds; }
	virtual Graphics::MacWindow *findWindow(WindowReference reference) const = 0;
	virtual uint setConsoleFont(uint16 font, uint16 size, uint firstRow) = 0;
	virtual void bringToFront(WindowReference window) = 0;
	virtual void setWindowTitle(WindowReference winID, const Common::String &string) = 0;
	virtual void updateWindowInfo(WindowReference ref, ObjID objID, const Common::Array<ObjID> &children) = 0;
	virtual void initializeInventoryScroll(WindowReference ref) = 0;
	virtual void addChild(WindowReference target, ObjID child) = 0;
	virtual void removeChild(WindowReference target, ObjID child) = 0;
	virtual void animateObject(ObjID object) = 0;
	virtual void clearExits() = 0;
	virtual void unselectExits() = 0;
	virtual void updateExit(ObjID id) = 0;
	virtual void resetExitBackgroundPattern() = 0;
	virtual Common::String getConsoleText() const = 0;
	virtual uint32 getConsoleTextSize() const = 0;
	virtual void setConsoleText(const Common::String &text) = 0;
	virtual uint appendConsoleText(const Common::U32String &text, bool startBlock) = 0;
	virtual bool appendConsoleReturn() = 0;
	/** Append a script-requested return, independently of block spacing. */
	virtual bool appendExplicitConsoleReturn() { return appendConsoleReturn(); }
	virtual bool usesEncodedConsoleHistory() const { return false; }
	virtual bool hasUnreadConsoleOutput() const { return false; }
	virtual bool hasPendingConsoleOutput() const { return false; }
	/** A synchronous writer owns the current item until its page wait resumes. */
	virtual bool isConsoleWriteSuspended() const { return false; }
	virtual bool usesSynchronousConsoleWriter() const { return false; }
	virtual void advanceConsolePage() {}
	virtual void finishConsoleCommand() {}
	virtual void beginConsoleContinuation() {}
	virtual void endConsoleContinuation() {}
	virtual uint32 getConsoleCharacterCount() const = 0;
	virtual uint getConsoleRowAtCharacter(uint32 character) = 0;
	virtual uint getConsoleFirstVisibleRow() = 0;
	virtual void scrollConsoleToRow(uint row) = 0;
	/** Present a response page; platforms may retain unused space below it. */
	virtual void scrollConsoleToPage(uint row) { scrollConsoleToRow(row); }
	virtual uint getConsoleRowCount() = 0;
	virtual uint getConsoleVisibleRows() = 0;
	virtual void setWaitCursor(bool wait) = 0;
	virtual void showPrebuiltDialog(PrebuiltDialogs type, const Common::String &title = "") = 0;
	virtual bool isDialogOpen() = 0;
	virtual void getTextFromUser(Common::String &title) = 0;
};
} // namespace MacVenture
#endif
