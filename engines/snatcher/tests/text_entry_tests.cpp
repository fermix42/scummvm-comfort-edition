/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../text_entry.h"
#include <cstdlib>
static unsigned checks = 0;
#define assert(condition)                                                   \
	do {                                                                    \
		++checks;                                                           \
		if (!(condition)) {                                                 \
			std::cerr << "FAIL " << __LINE__ << ": " << #condition << "\n"; \
			std::exit(1);                                                   \
		}                                                                   \
	} while (0)
#include <iostream>
using namespace Snatcher;
static std::vector<uint8_t> source() {
	std::vector<uint8_t> b(0x8000, 0);
	for (unsigned i = 0; i < 102; ++i)
		b[0x7aac + i] = 8;
	for (unsigned i = 0; i < 54; ++i)
		b[0x114dc - 0xd400 + i] = '0';
	for (unsigned i = 0; i < 184; ++i) {
		b[0x11512 - 0xd400 + i] = 'A';
		b[0x115ca - 0xd400 + i] = uint8_t(i);
	}
	b[0x11512 - 0xd400 + 28] = 'B';
	b[0x114dc - 0xd400 + 46] = '1';
	for (unsigned i = 0; i < 10; ++i)
		b[0x11938 - 0xd400 + i] = 3;
	return b;
}
static std::vector<TextEntryChoice> choices(bool alpha) {
	std::vector<TextEntryChoice> out;
	for (unsigned i = 0; i < 9; ++i) {
		TextEntryChoice c;
		c.reference = uint16_t(100 + i);
		c.label.push_back(uint8_t((alpha ? 'A' : '0') + i));
		out.push_back(c);
	}
	return out;
}
// Synthetic animation owner acknowledges only after the input effect is observed.
static bool input(TextEntry &t, uint8_t pressed, uint8_t held, uint8_t tick, TextEntryEffects &e, std::string &error) {
	if (!t.step(pressed, held, tick, e, error))
		return false;
	if (t.awaitingKey())
		return t.resumeKey(true, e, error);
	return true;
}
int main() {
	TextEntry t;
	TextEntryEffects e;
	TextEntrySettings settings;
	std::string error;
	auto b = source();
	assert(t.loadAssets(b.data(), b.size(), error));
	auto c = choices(true);
	settings.session = 1;
	settings.limit = 2;
	assert(t.begin(c, settings, e, error) && e.view == 16 && t.gridIndex() == 27 && e.cursorX == 24 && e.cursorY == 160);
	assert(input(t, 32, 32, 1, e, error) && t.buffer()[0] == 'A' && t.cursor() == 1 && e.keyActor == 62 && e.keyRecord == 27);
	assert(input(t, 8, 8, 2, e, error) && t.gridIndex() == 28);
	assert(input(t, 32, 32, 3, e, error) && t.buffer()[1] == 'B' && t.cursor() == 1);
	assert(input(t, 32, 32, 4, e, error) && t.buffer()[1] == 'B');
	assert(input(t, 16, 16, 5, e, error) && t.buffer()[1] == 0 && t.cursor() == 1);
	assert(input(t, 32, 32, 6, e, error));
	assert(input(t, 128, 128, 7, e, error) && e.completed && e.view == 17 && t.selectedReference() == 100 && t.settings().session == 2);
	c.resize(2);
	c[0].label = {'Z'};
	c[1].label = {'A', 'B'};
	settings = t.settings();
	assert(t.begin(c, settings, e, error) && e.completed && !e.cursorHidden && e.view == -1 && t.selectedReference() == 101 && t.settings().session == 0);
	settings = TextEntrySettings();
	settings.session = 1;
	settings.phonePolicy = 255;
	assert(t.begin(choices(false), settings, e, error) && e.view == 15 && t.gridIndex() == 45);
	assert(input(t, 128, 128, 0, e, error) && !e.completed);
	for (unsigned i = 1; i <= 3; ++i)
		assert(input(t, 32, 32, uint8_t(i), e, error));
	assert(e.completed && e.cursorHidden && t.settings().session == 2 && t.settings().phonePolicy == 0);
	TextEntry unavailable;
	assert(!unavailable.begin(c, settings, e, error));
	assert(!t.loadAssets(b.data(), 20, error));
	settings = TextEntrySettings();
	settings.limit = 19;
	assert(!t.begin(choices(true), settings, e, error));
	settings.limit = 1;
	assert(t.begin(choices(true), settings, e, error));
	assert(input(t, 16, 16, 10, e, error) && t.cursor() == 0 && t.buffer()[0] == 0 && !e.completed);
	assert(input(t, 32, 32, 11, e, error) && t.cursor() == 0 && t.buffer()[0] == 'A');
	assert(input(t, 16, 16, 12, e, error) && t.buffer()[0] == 'A'); // source empty-cursor delete is a no-op even at custom limit1
	assert(input(t, 128, 128, 13, e, error) && e.completed && t.selectedReference() == 100);
	settings = TextEntrySettings();
	assert(t.begin(choices(true), settings, e, error));
	assert(input(t, 128, 128, 20, e, error) && e.completed && t.selectedReference() == 100); // empty submission source fallback; no invented cancel
	uint16_t context = 999;
	b[0x109e8 - 0xd400] = 7;
	assert(textEntryMenuContext(b.data(), b.size(), uint16_t(-72), uint16_t(-40), context, error) && context == 7);
	assert(!textEntryMenuContext(b.data(), b.size(), 100, 0, context, error) && context == 7);
	std::vector<GraphicsTransfer> transfers;
	assert(t.transfers(transfers, error) && transfers.size() == 2 && transfers[0].destination == 0 && transfers[0].decoded.size() == 8192 && transfers[1].destination == 0xec80);
	for (size_t i = 8160; i < 8192; ++i)
		assert(transfers[0].decoded[i] == 0x77);
	assert(transfers[1].decoded.size() == 512 && transfers[1].decoded[510] == 0x80 && transfers[1].decoded[511] == 0);
	// Redirects choose a real selectable source byte; borders preserve old selection.
	for (unsigned redirect = 0; redirect < 8; ++redirect) {
		auto bytes = source();
		bytes[0x11512 - 0xd400 + 28] = uint8_t(redirect);
		assert(t.loadAssets(bytes.data(), bytes.size(), error));
		assert(t.begin(choices(true), TextEntrySettings(), e, error));
		assert(input(t, 8, 8, 30, e, error));
		assert(t.gridIndex() == (redirect == 0 ? 27 : redirect == 1 || redirect == 2 ? 29
												  : redirect == 3                    ? 27
												  : redirect == 4                    ? 54
												  : redirect == 5                    ? 2
												  : redirect == 6                    ? 53
																					 : 3));
	}
	assert(t.loadAssets(b.data(), b.size(), error));
	assert(t.begin(choices(true), TextEntrySettings(), e, error));
	assert(t.step(128, 128, 40, e, error) && t.awaitingKey() && !e.completed && e.waitKeyCompletion && e.keyRecord == 108 && e.keyX == 200 && e.keyY == 192 && e.cursorHidden);
	assert(t.resumeKey(false, e, error) && t.awaitingKey() && !e.completed);
	assert(!t.step(32, 32, 41, e, error));
	assert(t.resumeKey(true, e, error) && e.completed && e.restoreKeyPosition && e.cursorHidden && e.view == 17 && !t.awaitingKey());
	assert(!t.resumeKey(true, e, error));
	TextEntry global, local;
	assert(global.loadAssets(b.data(), b.size(), error) && local.loadAssets(b.data(), b.size(), error));
	assert(global.begin(choices(true), TextEntrySettings(), e, error) && local.begin(choices(true), TextEntrySettings(), e, error));
	for (unsigned tick = 0; tick < 150; ++tick) {
		uint8_t pressed = tick == 0 ? 8 : 0;
		global.advanceHeldRepeat(pressed, 8);
		assert(global.step(pressed, 8, uint8_t(tick), e, error, true));
		assert(local.step(pressed, 8, uint8_t(tick), e, error));
		assert(global.gridIndex() == local.gridIndex());
	}
	auto numericSource = source();
	const uint8_t numericStream[] = {0xf7, 1, 0xfe, 12, 0xfb, 201, 8, '1', 0xf7, 0, 255};
	for (unsigned i = 0; i < sizeof(numericStream); ++i)
		numericSource[0x11454 - 0xd400 + i] = numericStream[i];
	numericSource[0x777c + ('1' - 32) * 8] = 128;
	numericSource[0x114dc - 0xd400 + 45] = '5';
	assert(t.loadAssets(numericSource.data(), numericSource.size(), error));
	auto numericChoices = choices(false);
	numericChoices[5].label = {'5', '5'};
	settings = TextEntrySettings();
	settings.limit = 13;
	assert(t.begin(numericChoices, settings, e, error) && t.mode() == 2 && t.gridIndex() == 45);
	assert(t.transfers(transfers, error) && ((transfers[0].decoded[57 * 32 + 1] >> 4) == 12));
	assert(input(t, 32, 32, 1, e, error) && t.cursor() == 1);
	assert(input(t, 32, 32, 2, e, error) && t.cursor() == 2);
	assert(input(t, 128, 128, 3, e, error) && t.completed() && t.selectedReference() == 105 && t.settings().session == 0);
	TextEntry numericStart;
	TextEntryEffects numericEffects;
	TextEntrySettings numericSettings;
	numericSettings.limit = 13;
	assert(numericStart.loadAssets(b.data(), b.size(), error) && numericStart.begin(choices(false), numericSettings, numericEffects, error));
	assert(numericStart.step(128, 128, 10, numericEffects, error) && numericEffects.waitKeyCompletion && numericEffects.keyActor == -1 && numericEffects.keyRecord == -1 && !numericEffects.cursorHidden);
	assert(numericStart.resumeKey(false, numericEffects, error) && numericStart.awaitingKey());
	assert(numericStart.resumeKey(true, numericEffects, error) && numericEffects.completed && numericEffects.cursorHidden);
	// Mouse changes selection only; source activation still owns edits and barriers.
	auto mouseBytes = source();
	const unsigned alphaOffset = 0x11512 - 0xd400;
	for (unsigned i = 0; i < 184; ++i)
		mouseBytes[alphaOffset + i] = 1;
	for (unsigned i = 0; i < 26; ++i)
		mouseBytes[alphaOffset + (i < 13 ? 27 + 2 * i : 79 + 2 * (i - 13))] = uint8_t('A' + i);
	mouseBytes[alphaOffset + 131] = '-';
	mouseBytes[alphaOffset + 133] = '.';
	mouseBytes[alphaOffset + 135] = '\'';
	mouseBytes[alphaOffset + 139] = 9;
	mouseBytes[alphaOffset + 146] = ' ';
	mouseBytes[alphaOffset + 153] = 8;
	TextEntry mouse;
	assert(mouse.loadAssets(mouseBytes.data(), mouseBytes.size(), error));
	assert(mouse.begin(choices(true), TextEntrySettings(), e, error));
	auto targets = mouse.mouseTargets();
	assert(targets.size() == 32);
	// Every pixel of the visible key faces, including the formerly dead lower
	// and right halves, must resolve uniquely to that key. Edges are half-open.
	for (unsigned key = 0; key < 32; ++key) {
		unsigned id;
		int x, y, w = 16;
		if (key < 26) {
			id = key < 13 ? 27 + 2 * key : 79 + 2 * (key - 13);
			x = 24 + 16 * int(key % 13);
			y = key < 13 ? 160 : 176;
		} else {
			const unsigned ids[] = {131, 133, 135, 139, 146, 153};
			const int xs[] = {24, 40, 56, 72, 120, 184};
			const int widths[] = {16, 16, 16, 48, 64, 48};
			id = ids[key - 26];
			x = xs[key - 26];
			w = widths[key - 26];
			y = 192;
		}
		for (int py = y; py < y + 16; ++py)
			for (int px = x; px < x + w; ++px) {
				assert(mouse.mouseSelect(px, py, e, error) && mouse.gridIndex() == id);
				unsigned hits = 0;
				for (const auto &target : targets)
					if (target.rect.contains(px, py))
						++hits;
				assert(hits == 1);
			}
	}
	assert(!mouse.mouseSelect(23, 160, e, error));
	assert(!mouse.mouseSelect(232, 160, e, error));
	assert(!mouse.mouseSelect(24, 159, e, error));
	assert(!mouse.mouseSelect(24, 208, e, error));
	assert(mouse.mouseSelect(55, 175, e, error) && mouse.gridIndex() == 29 && mouse.buffer()[0] == 0);
	assert(e.cursorX == 40 && e.cursorY == 160);
	assert(mouse.step(32, 32, 1, e, error) && mouse.buffer()[0] == 'B');
	assert(mouse.mouseSelect(119, 207, e, error) && mouse.gridIndex() == 139);
	assert(mouse.step(32, 0, 2, e, error) && mouse.buffer()[0] == 0);
	assert(mouse.mouseSelect(231, 207, e, error) && mouse.gridIndex() == 153);
	assert(mouse.step(32, 0, 3, e, error) && mouse.awaitingKey() && !mouse.completed());
	assert(mouse.mouseTargets().empty() && !mouse.mouseSelect(32, 160, e, error));
	assert(mouse.resumeKey(true, e, error) && mouse.completed() && mouse.mouseTargets().empty());
	TextEntry phone;
	assert(phone.loadAssets(mouseBytes.data(), mouseBytes.size(), error));
	settings = TextEntrySettings();
	settings.phonePolicy = 255;
	assert(phone.begin(choices(false), settings, e, error));
	assert(phone.mouseSelect(200, 143, e, error) && phone.gridIndex() == 1 && phone.buffer()[0] == 0);
	assert(phone.step(32, 0, 1, e, error) && phone.buffer()[0] == '0');
	// Report the source blink barrier without changing original key ownership.
	TextEntry blink;
	assert(blink.loadAssets(b.data(), b.size(), error) && blink.begin(choices(true), TextEntrySettings(), e, error));
	assert(blink.step(0, 0, 0, e, error) && !e.inputDeferred);
	assert(blink.step(32, 0, 32, e, error) && e.inputDeferred && blink.buffer()[0] == 0);
	assert(blink.step(0, 0, 33, e, error) && !e.inputDeferred && blink.buffer()[0] == 0);
	assert(blink.step(32, 0, 34, e, error) && !e.inputDeferred && blink.buffer()[0] == 'A');
	// Plain numeric answers need visible mouse Submit; phone auto-submit and
	// alphabetic source END retain their original separate completion semantics.
	TextEntry numericMouse;
	assert(numericMouse.loadAssets(b.data(), b.size(), error));
	settings = TextEntrySettings();
	assert(numericMouse.begin(choices(false), settings, e, error));
	auto numericTargets = numericMouse.mouseTargets();
	assert(numericTargets.back().id == kTextEntryMouseSubmit && numericTargets.back().rect.contains(24, 192) && !numericTargets.back().rect.contains(88, 192));
	assert(numericMouse.mouseActionMask(kTextEntryMouseSubmit) == 128 && numericMouse.mouseActionMask(45) == 32 && numericMouse.mouseActionMask(999) == 0);
	assert(!numericMouse.mouseSelect(40, 200, e, error) && numericMouse.gridIndex() == 45);
	assert(numericMouse.step(numericMouse.mouseActionMask(kTextEntryMouseSubmit), 0, 1, e, error) && numericMouse.awaitingKey() && !numericMouse.mouseActionMask(kTextEntryMouseSubmit));
	assert(numericMouse.resumeKey(true, e, error) && numericMouse.completed());
	settings = TextEntrySettings();
	settings.phonePolicy = 255;
	assert(numericMouse.begin(choices(false), settings, e, error) && !numericMouse.mouseActionMask(kTextEntryMouseSubmit));
	assert(numericMouse.begin(choices(true), TextEntrySettings(), e, error) && !numericMouse.mouseActionMask(kTextEntryMouseSubmit));
	// Only a completed, exact alphabetic code qualifies; typing alone is inert.
	for (const char *code : {"KONAMI", "KONAM", "KONAMIX", "KONAMI ", "AKONAMI"}) {
		TextEntry cheat;
		assert(cheat.loadAssets(mouseBytes.data(), mouseBytes.size(), error) && cheat.begin(choices(true), TextEntrySettings(), e, error));
		unsigned tick = 1;
		for (const char *c = code; *c; ++c) {
			int n = *c - 'A';
			int x = *c == ' ' ? 124 : 24 + 16 * (n % 13), y = *c == ' ' ? 196 : n < 13 ? 164
																					   : 180;
			assert(cheat.mouseSelect(x, y, e, error) && input(cheat, 32, 0, uint8_t(tick++), e, error));
		}
		assert(!cheat.submittedKonami());
		assert(input(cheat, 128, 0, uint8_t(tick), e, error) && cheat.completed());
		assert(cheat.submittedKonami() == (std::string(code) == "KONAMI"));
	}
	assert(!numericMouse.submittedKonami());
	std::cout << "text-entry contracts passed: " << checks << " checks\n";
}
