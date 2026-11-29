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

#include "common/macresman.h"
#include "graphics/fontman.h"
#include "graphics/fonts/macfont.h"
#include "graphics/macgui/macfontmanager.h"
#include "graphics/macgui/macwindowmanager.h"
#include "sci/graphics/macfont.h"
#include "sci/sci.h"
#include "sci/resource/resource.h"
#include "sci/graphics/scifont.h"
#include "graphics/surface.h"

namespace Sci {

// Adapt the native-size control face from the installed SCI resources to the
// shared Font API. The existing SCI decoder owns all glyph interpretation.
class MacSciControlFont : public Graphics::Font {
public:
	MacSciControlFont(ResourceManager *resMan, GfxScreen *screen, GuiResourceId id) : _font(resMan, screen, id) {}
	int getFontHeight() const override { return _font.getHeight(); }
	int getFontAscent() const override { return _font.getHeight(); }
	int getFontLeading() const override { return 0; }
	int getMaxCharWidth() const override {
		int width = 0;
		for (uint16 i = 0; i < _font.getCharCount(); ++i)
			width = MAX<int>(width, _font.getCharWidth(i));
		return width;
	}
	int getCharWidth(uint32 chr) const override { return chr < _font.getCharCount() ? _font.getCharWidth(chr) : 0; }
	void drawChar(Graphics::Surface *surface, uint32 chr, int x, int y, uint32 color) const override {
		const int width = getCharWidth(chr);
		const int height = getFontHeight();
		if (!width || !height)
			return;
		Common::Array<byte> glyph(width * height, 0);
		_font.drawToBuffer(chr, 0, 0, 1, false, glyph.data(), width, height);
		for (int row = 0; row < height; ++row)
			for (int column = 0; column < width; ++column) {
				if (!glyph[row * width + column] || x + column < 0 || y + row < 0 || x + column >= surface->w || y + row >= surface->h)
					continue;
				byte *pixel = static_cast<byte *>(surface->getBasePtr(x + column, y + row));
				if (surface->format.bytesPerPixel == 1)
					*pixel = color;
				else if (surface->format.bytesPerPixel == 2)
					WRITE_UINT16(pixel, color);
				else if (surface->format.bytesPerPixel == 4)
					WRITE_UINT32(pixel, color);
			}
	}

private:
	mutable GfxFontFromResource _font;
};

GfxMacFontManager::GfxMacFontManager(Common::MacResManager *macExecutable, bool earlyMac) : _defaultFont(nullptr), _earlyMac(earlyMac) {
	if (earlyMac) {
		_usesSystemFonts = false;
		_macFontManager = new Graphics::MacFontManager(Graphics::kWMModeForceMacFonts, Common::EN_ANY);
		const bool adventure = g_sci->getGameId() == GID_SQ3;
		const int family = adventure ? Graphics::kMacFontMonaco : Graphics::kMacFontSystem;
		const Graphics::Font *small = _macFontManager->getFont(Graphics::MacFont(family, adventure ? 6 : 9));
		const Graphics::Font *medium = _macFontManager->getFont(Graphics::MacFont(family, adventure ? 9 : 12));
		if (small && medium) {
			_defaultFont = new MacFontItem{small, medium};
			_macFonts.setVal(0, _defaultFont);
		}
		return;
	}

	if (macExecutable != nullptr) {
		// Load fonts from mac executable.
		// Use kWMModeForceBuiltinFonts to prevent MacFontManager from attempting
		// to load fonts from classicmacfonts.dat, as we don't use them and it
		// will produce a warning() when it's not present.
		_usesSystemFonts = false;
		uint32 mode = Graphics::MacGUIConstants::kWMModeForceBuiltinFonts;
		_macFontManager = new Graphics::MacFontManager(mode, Common::Language::UNK_LANG);
		_macFontManager->loadFonts(macExecutable);

		// Register each font family that was loaded from the executable so that
		// their Graphics::Font can be retrieved through FontManager::getFontByName().
		const Common::Array<Graphics::MacFontFamily *> &fontFamilies = _macFontManager->getFontFamilies();
		for (uint i = 0; i < fontFamilies.size(); ++i) {
			_macFontManager->registerFontName(fontFamilies[i]->getName(), fontFamilies[i]->getFontFamilyId());
		}

		if (!initFromFontTable(macExecutable)) {
			_macFonts.clear(true);
			_defaultFont = nullptr;
		}
	} else {
		// Load fonts from classicmacfonts.dat. This logs a warning if it can't be found.
		_usesSystemFonts = true;
		_macFontManager = new Graphics::MacFontManager(0, Common::Language::UNK_LANG);

		// Load Palatino. These values were hard-coded in the interpreter in SciToMacFont.
		const Graphics::Font *palatinoSmall = getMacFont(Graphics::kMacFontPalatino, 10);
		const Graphics::Font *palatinoLarge = getMacFont(Graphics::kMacFontPalatino, 18);
		if (palatinoSmall == nullptr || palatinoLarge == nullptr) {
			return;
		}

		// Map all fonts to Palatino.
		_defaultFont = new MacFontItem { palatinoSmall, palatinoLarge };
		_macFonts.setVal(0, _defaultFont);
	}
}

GfxMacFontManager::~GfxMacFontManager() {
	for (Common::HashMap<GuiResourceId, MacFontItem *>::iterator it = _macFonts.begin(); it != _macFonts.end(); ++it) {
		delete it->_value;
	}
	delete _macFontManager;
	for (auto font : _resourceFonts)
		delete font;
}

// The font mapping table is a small binary resource with id 128 and type `ftbl`
bool GfxMacFontManager::initFromFontTable(Common::MacResManager *macExecutable) {
	Common::String macExecutableName = macExecutable->getBaseFileName().baseName();
	Common::ScopedPtr<Common::SeekableReadStream> table(
		macExecutable->getResource(MKTAG('f', 't', 'b', 'l'), 128)
	);
	if (!table) {
		warning("Mac font table not found in \"%s\"", macExecutableName.c_str());
		return false;
	}

	// Table header is 4 bytes followed by entries of 10 bytes each
	uint16 defaultFontIndex = table->readUint16BE();
	uint16 numberOfFonts = table->readUint16BE();
	if (table->eos() || table->size() < 4 + numberOfFonts * 10) {
		warning("Invalid mac font table in \"%s\"", macExecutableName.c_str());
		return false;
	}

	for (uint16 i = 0; i < numberOfFonts; ++i) {
		uint16 sciFontId = table->readUint16BE();
		if (_macFonts.contains(sciFontId)) {
			warning("Duplicate Mac font table entry for %d in \"%s\"", sciFontId, macExecutableName.c_str());
			return false;
		}
		uint16 macFontId = table->readUint16BE();
		uint16 smallFontSize = table->readUint16BE();
		uint16 mediumFontSize = table->readUint16BE(); // large in KQ5 (not supported yet)
		uint16 largeFontSize = table->readUint16BE();

		const Graphics::Font *smallFont = getMacFont(macFontId, smallFontSize);
		const Graphics::Font *largeFont = getMacFont(macFontId, MAX(mediumFontSize, largeFontSize));
		if (smallFont == nullptr || largeFont == nullptr) {
			warning("Mac font %d not found in \"%s\"", macFontId, macExecutableName.c_str());
			return false;
		}

		MacFontItem *font = new MacFontItem { smallFont, largeFont };
		_macFonts.setVal(sciFontId, font);

		if (i == defaultFontIndex) {
			_defaultFont = font;
		}
	}

	return true;
}

const Graphics::Font *GfxMacFontManager::getMacFont(int macFontId, int size) {
	// Is this font in MacFontManager? This logs a warning if it isn't.
	if (_macFontManager->getFontName(macFontId).empty()) {
		return nullptr;
	}

	// Build a MacFont to get the full font name for this size and style (regular)
	Graphics::MacFont macFont(macFontId, size, 0);
	Common::String fontName = _macFontManager->getFontName(macFont);

	// Get the font through the regular FontManager through which MacFontManager
	// registered it when loading fonts. MacFontManager::getFont() does lots of
	// extra stuff and fallback handling which we're not interested in.
	// We just want the font if it's there and nullptr if it isn't. Our fallback
	// behavior if we can't get the mac fonts is to use SCI fonts.
	return FontMan.getFontByName(fontName);
}

bool GfxMacFontManager::hasFonts() {
	return _defaultFont != nullptr;
}

bool GfxMacFontManager::usesSystemFonts() {
	return _usesSystemFonts;
}

const Graphics::Font *GfxMacFontManager::getSmallFont(GuiResourceId sciFontId) {
	ensureEarlyFont(sciFontId);
	MacFontItem *item = _macFonts.getValOrDefault(sciFontId, _defaultFont);
	return item->smallFont;
}

const Graphics::Font *GfxMacFontManager::getLargeFont(GuiResourceId sciFontId) {
	ensureEarlyFont(sciFontId);
	MacFontItem *item = _macFonts.getValOrDefault(sciFontId, _defaultFont);
	return item->largeFont;
}

void GfxMacFontManager::ensureEarlyFont(GuiResourceId sciFontId) {
	if (!_earlyMac || _macFonts.contains(sciFontId))
		return;
	if (sciFontId == 4 && g_sci->getResMan()->testResource(ResourceId(kResourceTypeFont, sciFontId))) {
		Graphics::Font *font = new MacSciControlFont(g_sci->getResMan(), g_sci->_gfxScreen, sciFontId);
		_resourceFonts.push_back(font);
		_macFonts.setVal(sciFontId, new MacFontItem{font, font});
		return;
	}
	Resource *resource = g_sci->getResMan()->findResource(ResourceId(kResourceTypeFont, sciFontId), false);
	const bool smallText = resource && resource->size() >= 6 && resource->getUint16SE32At(4) <= 6;
	const int family = smallText ? Graphics::kMacFontMonaco : Graphics::kMacFontSystem;
	const Graphics::Font *small = _macFontManager->getFont(Graphics::MacFont(family, smallText ? 6 : 9));
	const Graphics::Font *medium = _macFontManager->getFont(Graphics::MacFont(family, smallText ? 9 : 12));
	if (small && medium)
		_macFonts.setVal(sciFontId, new MacFontItem{small, medium});
}

} // End of namespace Sci
