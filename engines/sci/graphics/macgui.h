/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef SCI_GRAPHICS_MACGUI_H
#define SCI_GRAPHICS_MACGUI_H

#include "common/array.h"
#include "common/events.h"
#include "common/formats/json.h"
#include "common/noncopyable.h"
#include "graphics/managed_surface.h"

namespace Graphics {
class MacWindowManager;
class MacWindow;
class MacMenu;
} // namespace Graphics

namespace Sci {
class GfxMenu;

// Application presentation only; the 480x300 SCI maps remain game-owned.
class MacSci0Gui : private Common::NonCopyable {
public:
	static bool applies();
	MacSci0Gui(const Graphics::PixelFormat &format, bool monochrome);
	~MacSci0Gui();
	void copyRect(const byte *pixels, int pitch, int x, int y, int w, int h);
	void setPalette(const byte *colors, uint start, uint count);
	void draw();
	void setStatus(const Common::String &text) {
		_status = text;
		draw();
	}
	void syncMenus(const GfxMenu &menus);
	bool processEvent(Common::Event &event);
	uint16 takeCommand();
	bool hasCommand() const { return _command != 0 || !_editCommand.empty(); }
	bool hasEditCommand() const { return !_editCommand.empty(); }
	Common::Point contentOrigin() const;
	Common::Point mouseToContent(Common::Point pos) const;
	Common::JSONValue *testCLIState() const;
	bool hasModalWindow() const;
	void setDialog(uint16 id, const Common::Rect &rect, const Common::String &title, bool decorate, bool opaque);
	void setButton(uint16 port, const Common::Rect &rect, bool selected);
	void removeDialog(uint16 id);
	void clearDialogs();
	void setEditState(uint16 port, bool text, bool selection, bool paste, bool undo);
	Common::String takeEditCommand();
	void setEditBounds(const Common::Rect &rect);
	int editMouseOffset() const { return _editMouseOffset; }
	void setEditText(const Common::String &text);
	static const int kWidth = 512;
	static const int kHeight = 364;

private:
	static void menuCallback(int command, Common::String &text, void *data);
	bool keyboardMenu(Common::Event &event);
	Graphics::MacWindowManager *_wm;
	Graphics::MacWindow *_window;
	Graphics::MacMenu *_menu;
	Graphics::ManagedSurface _presentation;
	byte _palette[768];
	bool _monochrome;
	bool _trackingWindow;
	uint16 _command;
	uint16 _editMenu = 0;
	uint16 _editPort = 0;
	bool _editText = false;
	bool _editSelection = false;
	bool _editPaste = false;
	bool _editUndo = false;
	Common::String _editCommand;
	Common::String _editTextValue;
	Common::Rect _editBounds;
	int _editMouseOffset = 0;
	bool _selectingText = false;
	Common::String _menuSignature;
	Common::String _status;
	bool _needMenuSync = false;
	int _keyboardMenu = -1;
	int _keyboardItem = -1;
	struct Decoration {
		uint16 port;
		Common::Rect rect;
		Common::String title;
		bool button;
		bool selected;
		bool decorate;
		bool opaque;
	};
	Common::Array<Decoration> _decorations;
};

MacSci0Gui *getMacSci0Gui();
} // namespace Sci
#endif
