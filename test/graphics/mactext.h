/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "common/endian.h"
#include "common/events.h"
#include "common/memstream.h"
#include "graphics/font.h"
#include "graphics/fontman.h"
#include "graphics/fonts/macfont.h"
#include "graphics/macgui/mactext.h"
#include "graphics/macgui/mactextwindow.h"
#include "graphics/macgui/macwindowmanager.h"
#include "test/system/null_osystem.h"

#if NULL_OSYSTEM_IS_AVAILABLE
class MacTextTestSuite : public CxxTest::TestSuite {
public:
	void setUp() { Common::install_null_g_system_for_graphics_tests(); }
	void tearDown() { Common::uninstall_null_g_system(); }

	void test_family_kerning_accepts_both_negative_encodings() {
		// A minimal FOND with one association, one bounding box and four pairs.
		byte data[104] = {};
		WRITE_BE_UINT32(data + 20, 80);
		WRITE_BE_UINT16(data + 84, 4);
		const uint16 distances[] = {0x812f, 0xfed1, 0x012f, 0};
		for (uint i = 0; i < ARRAYSIZE(distances); ++i) {
			data[86 + i * 4] = 'A';
			data[87 + i * 4] = 'V' + i;
			WRITE_BE_UINT16(data + 88 + i * 4, distances[i]);
		}
		// Encoding detection must not depend on the unreliable version field.
		for (uint version = 0; version <= 3; ++version) {
			WRITE_BE_UINT16(data + 50, version);
			Common::MemoryReadStream stream(data, sizeof(data));
			Graphics::MacFontFamily family("Synthetic");
			TS_ASSERT(family.load(stream));
			TS_ASSERT_EQUALS(family.getKerningOffset(0, 'A', 'V'), -303);
			TS_ASSERT_EQUALS(family.getKerningOffset(0, 'A', 'W'), -303);
			TS_ASSERT_EQUALS(family.getKerningOffset(0, 'A', 'X'), 303);
			TS_ASSERT_EQUALS(family.getKerningOffset(0, 'A', 'Y'), 0);
			TS_ASSERT_EQUALS(family.getKerningOffset(0, 'B', 'V'), 0);

			byte bitmap[46] = {};
			WRITE_BE_UINT16(bitmap + 2, 'A');
			WRITE_BE_UINT16(bitmap + 4, 'A');
			WRITE_BE_UINT16(bitmap + 6, 4);
			WRITE_BE_UINT16(bitmap + 8, 0xfffe);
			WRITE_BE_UINT16(bitmap + 12, 4);
			WRITE_BE_UINT16(bitmap + 14, 4);
			WRITE_BE_UINT16(bitmap + 16, 13);
			WRITE_BE_UINT16(bitmap + 18, 4);
			WRITE_BE_UINT16(bitmap + 24, 1);
			WRITE_BE_UINT16(bitmap + 36, 4);
			WRITE_BE_UINT16(bitmap + 38, 8);
			bitmap[43] = bitmap[45] = 4;
			Common::MemoryReadStream fontStream(bitmap, sizeof(bitmap));
			Graphics::MacFONTFont font;
			TS_ASSERT(font.loadFont(fontStream, &family, 12, 0));
			TS_ASSERT_EQUALS(font.getCharWidth('B'), 4);
			TS_ASSERT_EQUALS(font.getKerningOffset('A', 'V'), 0);
			Graphics::MacFONTFont *scaled = Graphics::MacFONTFont::scaleFont(&font, 24, 0);
			TS_ASSERT(scaled);
			TS_ASSERT_EQUALS(scaled->getKerningOffset('A', 'V'), -1);
			TS_ASSERT_EQUALS(scaled->getKerningOffset('A', 'X'), 1);
			delete scaled;
		}
	}

	void test_empty_editor_accepts_first_character() {
		Graphics::MacWindowManager manager(Graphics::MacGUIConstants::kWMModeNoDesktop |
										   Graphics::MacGUIConstants::kWMModeForceBuiltinFonts | Graphics::MacGUIConstants::kWMModeNoCursorOverride);
		Graphics::MacFont font(Graphics::kMacFontSystem, 12);
		Graphics::MacText text(nullptr, 0, 0, 200, 24, &manager, Common::U32String(), &font, 0, 255, 200);
		text.setEditable(true);
		text.setActive(true);
		Common::Event event;
		event.type = Common::EVENT_KEYDOWN;
		event.kbd.keycode = Common::KEYCODE_a;
		event.kbd.ascii = 'a';
		TS_ASSERT(text.processEvent(event));
		TS_ASSERT_EQUALS(text.getPlainText(), Common::U32String("a"));
		TS_ASSERT(text.draw(true));
	}

	void test_readonly_selection_after_resizing() {
		Graphics::MacWindowManager manager(Graphics::MacGUIConstants::kWMModeNoDesktop |
										   Graphics::MacGUIConstants::kWMModeForceBuiltinFonts | Graphics::MacGUIConstants::kWMModeNoCursorOverride);
		const Graphics::Font *font = FontMan.getFontByUsage(Graphics::FontManager::kConsoleFont);
		Graphics::MacText text(Common::U32String("select me"), &manager, font, 0, 255, 200, Graphics::kTextAlignLeft);
		text.setDimensions(Common::Rect(200, 24));
		text.setSelectable(true);
		Common::Event event;
		event.type = Common::EVENT_LBUTTONDOWN;
		event.mouse = Common::Point(1, 2);
		TS_ASSERT(text.processEvent(event));
		event.type = Common::EVENT_MOUSEMOVE;
		event.mouse.x = 40;
		TS_ASSERT(text.processEvent(event));
		event.type = Common::EVENT_LBUTTONUP;
		TS_ASSERT(text.processEvent(event));
		TS_ASSERT(!text.getSelection().empty());
		TS_ASSERT(text.draw(true));
		text.resize(100, 40);
		TS_ASSERT(text.draw(true));
	}

	void test_window_inset_wraps_after_inner_resize() {
		Graphics::MacWindowManager manager(Graphics::MacGUIConstants::kWMModeNoDesktop |
										   Graphics::MacGUIConstants::kWMModeForceBuiltinFonts | Graphics::MacGUIConstants::kWMModeNoCursorOverride);
		Graphics::MacFont font(Graphics::kMacFontSystem, 12);
		Graphics::MacTextWindow *window = manager.addTextWindow(&font, 0, 255, 120, Graphics::kTextAlignLeft, nullptr);
		window->resizeInner(120, 48);
		window->setTextInsetLeft(2);
		window->setEditable(false);
		const Common::U32String text("Several words wrap across this narrow text window.");
		window->appendText(text);
		const Common::U32String plainText = window->getPlainText();
		const int wideRows = window->getRowCount();
		TS_ASSERT(window->draw(true));
		for (int y = 0; y < 48; ++y) {
			TS_ASSERT_EQUALS(window->getSurface()->getPixel(0, y), (uint32)Graphics::MacGUIConstants::kColorWhite);
			TS_ASSERT_EQUALS(window->getSurface()->getPixel(1, y), (uint32)Graphics::MacGUIConstants::kColorWhite);
		}
		window->resizeInner(60, 48);
		TS_ASSERT(window->getRowCount() > wideRows);
		TS_ASSERT(window->draw(true));
		window->resizeInner(120, 48);
		TS_ASSERT_EQUALS(window->getRowCount(), wideRows);
		TS_ASSERT_EQUALS(window->getPlainText(), plainText);
		window->setTextInsetLeft(65535);
		TS_ASSERT(window->draw(true));
		window->setTextInsetLeft(2);
		TS_ASSERT_EQUALS(window->getRowCount(), wideRows);
		TS_ASSERT_EQUALS(window->getPlainText(), plainText);
	}

	void test_wrap_source_offsets_preserve_omitted_spaces() {
		const Graphics::Font *font = FontMan.getFontByUsage(Graphics::FontManager::kConsoleFont);
		Common::Array<Common::U32String> lines;
		Common::Array<bool> continuation;
		Common::Array<uint32> offsets;
		font->wordWrapText(Common::U32String("         "), font->getCharWidth(' ') * 3, lines, continuation, offsets);
		TS_ASSERT_EQUALS(lines.size(), 3U);
		TS_ASSERT_EQUALS(offsets.size(), lines.size());
		for (uint i = 0; i < offsets.size(); ++i) {
			TS_ASSERT_EQUALS(offsets[i], i * 3);
			TS_ASSERT_EQUALS(lines[i], Common::U32String("  "));
		}
	}

	void test_wrap_source_offsets_preserve_line_endings() {
		const Graphics::Font *font = FontMan.getFontByUsage(Graphics::FontManager::kConsoleFont);
		Common::Array<Common::U32String> lines;
		Common::Array<bool> continuation;
		Common::Array<uint32> offsets;
		font->wordWrapText(Common::U32String("A\r\nB\n\nC\rD"), 1000, lines, continuation, offsets);
		const uint32 expected[] = {0, 3, 5, 6, 8};
		TS_ASSERT_EQUALS(offsets.size(), ARRAYSIZE(expected));
		for (uint i = 0; i < offsets.size() && i < ARRAYSIZE(expected); ++i)
			TS_ASSERT_EQUALS(offsets[i], expected[i]);
	}

	void test_wrap_source_offsets_match_existing_layout() {
		const Graphics::Font *font = FontMan.getFontByUsage(Graphics::FontManager::kConsoleFont);
		const char *samples[] = {"", "ab  cd  ef\n\n  gh\r\nijklmno\rp", "abcdefghijklmnop", " \t  \t abc  \tdef "};
		for (const auto sample : samples) {
			Common::U32String text(sample);
			text += 0x00e9;
			text += ' ';
			text += 0x00e9;
			for (int width = 1; width < 100; width += 7) {
				Common::Array<Common::U32String> original, mapped;
				Common::Array<bool> originalContinuation, mappedContinuation;
				Common::Array<uint32> offsets;
				const int originalWidth = font->wordWrapText(text, width, original, originalContinuation);
				const int mappedWidth = font->wordWrapText(text, width, mapped, mappedContinuation, offsets);
				TS_ASSERT_EQUALS(originalWidth, mappedWidth);
				TS_ASSERT_EQUALS(original.size(), mapped.size());
				TS_ASSERT_EQUALS(mapped.size(), offsets.size());
				for (uint i = 0; i < offsets.size(); ++i) {
					TS_ASSERT_EQUALS(original[i], mapped[i]);
					TS_ASSERT_EQUALS(originalContinuation[i], mappedContinuation[i]);
					TS_ASSERT(offsets[i] <= text.size());
					if (i)
						TS_ASSERT(offsets[i] >= offsets[i - 1]);
					TS_ASSERT_EQUALS(text.substr(offsets[i], mapped[i].size()), mapped[i]);
				}
			}
		}
	}
	void test_source_lines_preserve_crlf_indices_and_end_sentinel() {
		Graphics::MacWindowManager manager(Graphics::MacGUIConstants::kWMModeNoDesktop |
										   Graphics::MacGUIConstants::kWMModeForceBuiltinFonts | Graphics::MacGUIConstants::kWMModeNoCursorOverride);
		const Graphics::Font *font = FontMan.getFontByUsage(Graphics::FontManager::kConsoleFont);
		const Common::U32String source("A\r\nB\n\nC\rD\n");
		Graphics::MacText text(source, &manager, font, 0, 255, 200, Graphics::kTextAlignLeft);
		text.setTextEditMode(true);
		Common::Array<uint32> starts;
		TS_ASSERT(text.getSourceLineStarts(source, starts));
		TS_ASSERT_EQUALS(starts.size(), 6U);
		const uint32 expected[] = {0, 3, 5, 6, 8, 10};
		for (uint i = 0; i < starts.size(); ++i)
			TS_ASSERT_EQUALS(starts[i], expected[i]);
	}

	void test_source_reflow_keeps_omitted_spaces_and_unicode_indices() {
		Graphics::MacWindowManager manager(Graphics::MacGUIConstants::kWMModeNoDesktop |
										   Graphics::MacGUIConstants::kWMModeForceBuiltinFonts | Graphics::MacGUIConstants::kWMModeNoCursorOverride);
		const Graphics::Font *font = FontMan.getFontByUsage(Graphics::FontManager::kConsoleFont);
		Common::U32String source;
		source += 0x00e9;
		source += Common::U32String("  alpha   beta  gamma\n\nlast");
		Graphics::MacText text(source, &manager, font, 0, 255, 200, Graphics::kTextAlignLeft);
		text.setTextEditMode(true);
		for (int width : {30, 60, 200, 40, 200}) {
			text.resize(width, 64);
			Common::Array<uint32> starts;
			const bool mapped = text.getSourceLineStarts(source, starts);
			TS_ASSERT(mapped);
			if (!mapped)
				continue;
			TS_ASSERT_EQUALS(starts.back(), source.size());
			TS_ASSERT_EQUALS(starts.size(), uint(text.getRowCount() + 1));
			TS_ASSERT_EQUALS(text.getText(), source);
			for (int row = 0; row < text.getRowCount(); ++row) {
				const Common::U32String line = text.getTextChunk(row, 0, row, -1, false, false);
				TS_ASSERT_EQUALS(source.substr(starts[row], line.size()), line);
			}
		}
	}

	void test_textedit_wrap_consumes_separator_spaces_without_changing_source() {
		Graphics::MacWindowManager manager(Graphics::MacGUIConstants::kWMModeNoDesktop |
										   Graphics::MacGUIConstants::kWMModeForceBuiltinFonts | Graphics::MacGUIConstants::kWMModeNoCursorOverride);
		const Graphics::Font *font = FontMan.getFontByUsage(Graphics::FontManager::kConsoleFont);
		const Common::U32String source("alpha  beta");
		const int width = font->getStringWidth("alpha ");
		Graphics::MacText text(source, &manager, font, 0, 255, 200, Graphics::kTextAlignLeft);
		text.setTextEditMode(true);
		for (int size : {width, 200, width}) {
			text.resize(size, 64);
			Common::Array<uint32> starts;
			TS_ASSERT(text.getSourceLineStarts(source, starts));
			TS_ASSERT_EQUALS(text.getText(), source);
			if (size == width) {
				TS_ASSERT_EQUALS(text.getTextChunk(1, 0, 1, -1, false, false), Common::U32String("beta"));
				TS_ASSERT_EQUALS(starts[1], 7U);
				TS_ASSERT(text.draw(true));
				Graphics::ManagedSurface expected(width, font->getFontHeight(), Graphics::PixelFormat::createFormatCLUT8());
				expected.clear(255);
				font->drawString(&expected, "alpha", 1, 0, width, 0, Graphics::kTextAlignLeft, 0, false);
				for (int y = 0; y < expected.h; ++y) {
					for (int x = 0; x < expected.w; ++x)
						TS_ASSERT_EQUALS(text.getSurface()->getPixel(x, y), expected.getPixel(x, y));
				}
			}
		}
		Graphics::MacText legacy(source, &manager, font, 0, 255, width, Graphics::kTextAlignLeft);
		TS_ASSERT_EQUALS(legacy.getTextChunk(1, 0, 1, -1, false, false), Common::U32String(" beta"));
	}

	void test_source_mapping_rejects_a_different_document_atomically() {
		Graphics::MacWindowManager manager(Graphics::MacGUIConstants::kWMModeNoDesktop |
										   Graphics::MacGUIConstants::kWMModeForceBuiltinFonts | Graphics::MacGUIConstants::kWMModeNoCursorOverride);
		const Graphics::Font *font = FontMan.getFontByUsage(Graphics::FontManager::kConsoleFont);
		Graphics::MacText text(Common::U32String("A\nB"), &manager, font, 0, 255, 200, Graphics::kTextAlignLeft);
		text.setTextEditMode(true);
		Common::Array<uint32> starts;
		starts.push_back(7);
		TS_ASSERT(!text.getSourceLineStarts(Common::U32String("A\nC"), starts));
		TS_ASSERT_EQUALS(starts.size(), 1U);
		TS_ASSERT_EQUALS(starts[0], 7U);
		TS_ASSERT(text.getSourceLineStarts(Common::U32String("A\nB"), starts));
		TS_ASSERT_EQUALS(starts.size(), 3U);
		if (starts.size() != 3)
			return;
		TS_ASSERT_EQUALS(starts[0], 0U);
		TS_ASSERT_EQUALS(starts[1], 2U);
		TS_ASSERT_EQUALS(starts[2], 3U);
	}

	void test_textedit_scroll_range_and_legacy_viewport_are_distinct() {
		Graphics::MacWindowManager manager(Graphics::MacGUIConstants::kWMModeNoDesktop |
										   Graphics::MacGUIConstants::kWMModeForceBuiltinFonts | Graphics::MacGUIConstants::kWMModeNoCursorOverride);
		Graphics::MacFont font(Graphics::kMacFontSystem, 12);
		Graphics::MacTextWindow *window = manager.addTextWindow(&font, 0, 255, 200, Graphics::kTextAlignLeft, nullptr);
		window->resizeInner(200, 32);
		window->setTextEditMode(true);
		window->setEditable(false);
		window->setAllowBlankBelow(true);
		window->appendText(Common::U32String("A\nB\nC\n\n"));
		TS_ASSERT_EQUALS(window->getRowCount(), 5);
		if (window->getRowCount() != 5)
			return;
		const int storedEnd = window->getLineY(4);
		window->restoreScrollPosition(storedEnd);
		TS_ASSERT_EQUALS(window->getScrollPosition(), storedEnd);
		TS_ASSERT(window->draw(true));
		TS_ASSERT_EQUALS(window->getRowCount(), 5);
		TS_ASSERT_EQUALS(window->getScrollPosition(), storedEnd);
		window->scrollTo(10000);
		TS_ASSERT_EQUALS(window->getScrollPosition(), window->getLineY(2));
		TS_ASSERT(window->draw(true));
	}
};
#endif
