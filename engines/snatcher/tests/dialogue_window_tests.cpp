/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../dialogue_window.h"
#include "../mouse_input.h"
#include "../scene_renderer.h"
#include <cstdio>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>
namespace {
unsigned checks = 0;
void check(bool v, const char *s) {
	++checks;
	if (!v) {
		std::fprintf(stderr, "FAIL: %s\n", s);
		throw std::runtime_error(s);
	}
}
std::vector<uint8_t> bytes(const char *p) {
	std::ifstream f(p, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
} // namespace

namespace {
std::vector<uint8_t> syntheticAssets() {
	std::vector<uint8_t> b(0xa800, 0);
	for (unsigned i = 0; i < 102; ++i)
		b[0x7aac + i] = 2;
	b[0x777c + ('A' - 32) * 8] = 0x80;
	b[0x777c + ('B' - 32) * 8] = 0x40;
	for (unsigned i = 0; i < 6; ++i)
		b[0x777c + (0x80 + i - 32) * 8] = uint8_t(0x80u >> (i % 3));
	const unsigned r = 0xecb6 - 0xd400;
	const uint8_t record[] = {0x41, 0, 0, 1, 0x77, 0xa4, 0xbc, 0xe0, 0, 0, 3, 0x20};
	for (unsigned i = 0; i < 12; ++i)
		b[r + i] = record[i];
	auto zeroBlock = [&b](size_t at, unsigned count) {b[at++]=uint8_t(count>>8);b[at++]=uint8_t(count);std::vector<std::vector<uint8_t> > tokens;tokens.push_back(std::vector<uint8_t>(1,0));unsigned remaining=count-1;while(remaining){unsigned n=remaining>33?33:remaining;if(n<3)throw std::runtime_error("test compressed count");std::vector<uint8_t> token;token.push_back(uint8_t(n-3));token.push_back(1);tokens.push_back(token);remaining-=n;}tokens.push_back(std::vector<uint8_t>(1,0x1f));for(size_t i=0;i<tokens.size();i+=8){uint8_t flags=0;for(size_t n=i;n<tokens.size()&&n<i+8;++n)if(n)flags|=uint8_t(1u<<(n-i));b[at++]=flags;for(size_t n=i;n<tokens.size()&&n<i+8;++n)for(uint8_t value:tokens[n])b[at++]=value;} };
	zeroBlock(0xa3a4, 800);
	zeroBlock(0xa4f8, 512);
	const unsigned cr = 0xecc4 - 0xd400;
	const uint8_t cursor[] = {0x11, 0, 0, 1, 0x78, 0xf8, 0xde, 0, 0, 0, 2, 0};
	for (unsigned i = 0; i < 12; ++i)
		b[cr + i] = cursor[i];
	const unsigned geometry = 0xecd2 - 0xd400;
	b[geometry + 1] = 2; // one all-zero8x8piece at relative frame2
	const unsigned table = 0x13552 - 0xd400;
	for (unsigned i = 0; i < 48; ++i) {
		b[table + i * 2] = 0;
		b[table + i * 2 + 1] = 96;
	}
	b[table + 96] = 0x32;
	b[table + 97] = 'A';
	b[table + 98] = 0xff;
	const unsigned prompt = 0x1387c - 0xd400;
	for (unsigned variant = 0; variant < 3; ++variant) {
		unsigned start = prompt + variant * 24;
		b[start + 6] = 0xee;
		b[start + 7] = 0x3a;
		b[start + 16] = 0xee;
		b[start + 17] = 0x7a;
	}
	b[0x1391c - 0xd400 + 1] = 12;
	b[0x1391c - 0xd400 + 3] = 4;
	return b;
}
uint8_t pixel(const std::vector<uint8_t> &b, unsigned x, unsigned y) {
	size_t at = ((y / 8) * 32 + x / 8) * 32 + (y & 7) * 4 + (x & 7) / 2;
	return (x & 1) ? b[at] & 15 : b[at] >> 4;
}
void focused() {
	using namespace Snatcher;
	std::string e;
	DialogueWindow w;
	std::vector<uint8_t> assets = syntheticAssets();
	check(w.loadAssets(assets.data(), assets.size(), e), "owned synthetic format assets");
	DialogueLayout unknown, layout = freshModuleDialogueLayout();
	const uint8_t lines[] = {'A', 'B', 0xf2, 'A', 0xff};
	check(!w.begin(lines, sizeof(lines), 0, 0, unknown, e), "unknown inherited layout explicitly rejects");
	check(w.begin(lines, sizeof(lines), 0, 0, layout, e), "source no-speaker line entry");
	for (unsigned i = 0; i < 100 && !w.waiting(); ++i)
		check(w.tick(false, e), "finite line update");
	check(w.waiting() && w.textEnded(), "linebreak advances then actual terminator");
	check(pixel(w.patterns(), 24, 0) == 1 && pixel(w.patterns(), 27, 0) == 1 && pixel(w.patterns(), 24, 9) == 1, "proportional glyph pixels and9pixel line pitch");
	std::vector<uint8_t> prior = w.patterns();
	check(!w.begin(lines, sizeof(lines) - 1, 0, 0, layout, e) && w.patterns() == prior, "failed unterminated entry preserves old page");
	check(!w.begin(lines, sizeof(lines), 0, 49, layout, e) && w.patterns() == prior, "out-of-directory speaker rejects transactionally");
	check(w.acknowledge(e) && w.tick(false, e) && w.finished() && !w.active(), "terminal input ends owned dialogue");
	check(!w.acknowledge(e), "duplicate acknowledgement rejected");
	check(w.begin(lines, sizeof(lines), 0, 2, layout, e), "speaker name through directory");
	for (unsigned i = 0; i < 100 && !w.waiting(); ++i)
		check(w.tick(false, e), "named line update");
	check(pixel(w.patterns(), 16, 0) == 2 && pixel(w.patterns(), 24, 9) == 1, "speaker header color remains separate from body");
	const uint8_t paused[] = {'A', 0xf6, 'B', 0xff};
	check(w.begin(paused, sizeof(paused), 0, 0, layout, e), "source explicit text pause");
	for (unsigned i = 0; i < 100 && !w.waiting(); ++i)
		check(w.tick(false, e), "pause page update");
	check(!w.textEnded() && w.waiting() && w.revealedGlyphs() == 1, "pause retains unconsumed source");
	check(w.acknowledge(e) && !w.waiting(), "page input resumes remaining text");
	for (unsigned i = 0; i < 100 && !w.waiting(); ++i)
		check(w.tick(false, e), "second page update");
	check(w.waiting() && w.textEnded() && w.revealedGlyphs() == 2, "continuation consumes one remaining glyph");
	layout.fixedWidth = true;
	const uint8_t ab[] = {'A', 'B', 0xff};
	check(w.begin(ab, sizeof(ab), 0, 0, layout, e), "fixed width owner");
	for (unsigned i = 0; i < 100 && !w.waiting(); ++i)
		check(w.tick(false, e), "fixed width update");
	check(pixel(w.patterns(), 24, 0) == 1 && pixel(w.patterns(), 34, 0) == 1, "fixed9 advance independent of proportional width");
	const uint8_t contextual[] = {0xec, 0xff};
	check(!w.begin(contextual, sizeof(contextual), 0, 0, layout, e), "unowned contextual substitution rejects");
	layout.substitutionKnown = true;
	layout.substitution = 0;
	check(w.begin(contextual, sizeof(contextual), 0, 0, layout, e), "owned controller substitution");
	for (unsigned i = 0; i < 100 && !w.waiting(); ++i)
		check(w.tick(false, e), "contextual glyph update");
	check(w.revealedGlyphs() == 1, "contextual action produces one original glyph");
	std::vector<uint8_t> menuSource(0x3900, 0xff);
	menuSource[0x3800] = 'A';
	menuSource[0x380a] = 'B';
	std::vector<uint16_t> refs = {0, 10};
	layout.fixedWidth = false;
	check(w.beginMenu(menuSource.data(), menuSource.size(), refs, 1, layout, e), "identity-keyed original menu");
	check(pixel(w.patterns(), 16, 0) == 4 && pixel(w.patterns(), 17, 9) == 1, "selected row white and inactive row cyan");
	std::vector<PlacedPiece> cursor;
	check(w.menuPieces(cursor, e) && cursor.size() == 1 && cursor[0].x == 16 && cursor[0].y == 152, "original cursor row pitch");
	check(!w.acknowledge(e), "dialogue acknowledgement cannot select menu");
	std::vector<uint16_t> tooMany(9, 0);
	prior = w.patterns();
	check(!w.beginMenu(menuSource.data(), menuSource.size(), tooMany, 0, layout, e) && w.patterns() == prior, "beyond two source pages retains owner");
	check(!w.beginMenu(menuSource.data(), menuSource.size(), refs, 2, layout, e), "menu selection outside identity list rejected");
	std::vector<uint16_t> paged(8, 0);
	for (unsigned selected = 0; selected < 8; ++selected) {
		check(w.beginMenu(menuSource.data(), menuSource.size(), paged, selected, layout, e) && w.menuPieces(cursor, e), "original two-page standard menu");
		unsigned row = selected < 6 ? selected : selected - 5;
		check(cursor[0].y == 143 + int(row) * 9, "page cursor skips source arrow rows");
	}
	check(pixel(w.patterns(), 124, 0) == 1 && pixel(w.patterns(), 125, 0) == 4 && pixel(w.patterns(), 126, 0) == 5, "page arrow color planes overlay at original sharedx124");
	layout.variant = 1;
	paged.resize(8);
	for (unsigned selected = 0; selected < 8; ++selected) {
		check(w.beginMenu(menuSource.data(), menuSource.size(), paged, selected, layout, e) && w.menuPieces(cursor, e), "original two-page alternate menu");
		unsigned row = selected < 5 ? selected : selected - 4;
		check(cursor[0].y == 159 + int(row) * 9, "alternate source page cursor mapping");
	}
	check(w.beginMenu(menuSource.data(), menuSource.size(), paged, 0, layout, e) && pixel(w.patterns(), 124, 45) == 1 && pixel(w.patterns(), 125, 45) == 4 && pixel(w.patterns(), 126, 45) == 5, "alternate down arrow uses source row45 and overlay");
	layout.variant = 0;
	std::fill(menuSource.begin() + 0x3800, menuSource.begin() + 0x3820, uint8_t('A'));
	menuSource[0x3820] = 0xff;
	check(w.beginMenu(menuSource.data(), menuSource.size(), std::vector<uint16_t>(1, 0), 0, layout, e), "bounded32glyph label owns terminator");
	prior = w.patterns();
	menuSource[0x3820] = 'A';
	check(!w.beginMenu(menuSource.data(), menuSource.size(), std::vector<uint16_t>(1, 0), 0, layout, e) && w.patterns() == prior, "unterminated33byte label does not invent inherited tail");
	w.cancel();
	check(!w.active() && !w.waiting() && !w.finished(), "cancel removes pending input ownership");
	std::vector<GraphicsTransfer> out;
	check(!w.transfers(out, e) && out.empty(), "cancelled owner does not fabricate allocations");
}
} // namespace
void fastRevealContracts() {
	using namespace Snatcher;
	std::string e;
	auto assets = syntheticAssets();
	auto layout = freshModuleDialogueLayout();
	DialogueWindow normal, fast;
	const uint8_t line[] = {'A', 'B', 'A', 0xff};
	check(normal.loadAssets(assets.data(), assets.size(), e) && fast.loadAssets(assets.data(), assets.size(), e), "fast reveal format assets");
	check(normal.begin(line, sizeof(line), 0, 0, layout, e) && fast.begin(line, sizeof(line), 0, 0, layout, e), "fast reveal actual body delay producer");
	for (unsigned i = 0; i < 2; ++i)
		check(normal.tick(false, e) && fast.tick(false, e), "same source prefix before confirm");
	check(normal.revealedGlyphs() == 1 && fast.revealedGlyphs() == 1, "source delay1 reveals one glyph after delay command");
	auto before = fast.patterns();
	check(fast.tick(true, e, true) && fast.patterns() == before && fast.revealedGlyphs() == 1, "paused confirm does not mutate reveal owner");
	check(fast.tick(false, e, true) && fast.revealedGlyphs() == 3 && !fast.waiting() && !fast.finished(), "confirm clears future delay but does not force page or completion");
	check(normal.tick(false, e) && normal.revealedGlyphs() == 2, "ordinary cadence remains one glyph");
	for (unsigned i = 0; i < 12 && !normal.waiting(); ++i)
		check(normal.tick(false, e), "ordinary reveal reaches input boundary");
	check(fast.tick(false, e) && fast.waiting() && normal.waiting() && fast.patterns() == normal.patterns(), "fast and ordinary reveal publish identical final pixels");
	check(fast.tick(false, e, true) && fast.waiting() && !fast.finished(), "fast pulse is not page acknowledgement");
	check(fast.acknowledge(e) && fast.tick(false, e) && fast.finished(), "actual input still owns terminal completion");
	const uint8_t pages[] = {'A', 'B', 0xf6, 'A', 'B', 0xff};
	check(fast.begin(pages, sizeof(pages), 0, 0, layout, e), "source explicit pause resets reveal context");
	for (unsigned i = 0; i < 3; ++i)
		check(fast.tick(false, e, i == 2), "first paused page fast reveal");
	for (unsigned i = 0; i < 12 && !fast.waiting(); ++i)
		check(fast.tick(false, e), "explicit pause remains a page boundary");
	check(fast.waiting() && !fast.textEnded() && fast.revealedGlyphs() == 2, "fast reveal cannot consume source pause");
	check(fast.acknowledge(e), "real input continues paused page");
	for (unsigned i = 0; i < 4; ++i)
		check(fast.tick(false, e), "clear reopen and next source delay producer");
	check(fast.revealedGlyphs() == 2, "next body FC1 reinstates its own delay after fast page");
	check(fast.tick(false, e) && fast.revealedGlyphs() == 3, "next page resumes original glyph cadence");
}
void fastRevealAssets(const std::vector<uint8_t> &assets, const std::vector<uint8_t> &source, size_t at, uint16_t speaker) {
	using namespace Snatcher;
	std::string e;
	DialogueWindow normal, fast;
	auto layout = freshModuleDialogueLayout();
	check(normal.loadAssets(assets.data(), assets.size(), e) && fast.loadAssets(assets.data(), assets.size(), e), "original fast fixture assets");
	check(normal.begin(source.data(), source.size(), at, speaker, layout, e) && fast.begin(source.data(), source.size(), at, speaker, layout, e), "original fast fixture source");
	unsigned prefix = speaker % 256 > 1 ? 4 : 2;
	for (unsigned i = 0; i < prefix; ++i)
		check(normal.tick(false, e) && fast.tick(false, e), "real source body prefix");
	check(!normal.waiting() && !fast.waiting() && normal.patterns() == fast.patterns(), "same actual source state before semantic confirm");
	check(fast.tick(false, e, true), "actual source confirm pulse");
	unsigned fastTicks = 1, normalTicks = 0;
	while (!fast.waiting() && fastTicks < 4096) {
		check(fast.tick(false, e), "actual fast owner updates");
		++fastTicks;
	}
	while (!normal.waiting() && normalTicks < 4096) {
		check(normal.tick(false, e), "actual ordinary owner updates");
		++normalTicks;
	}
	std::vector<GraphicsTransfer> a, b;
	check(normal.waiting() && fast.waiting() && !fast.finished() && fastTicks < normalTicks, "actual confirm accelerates without invented completion");
	check(normal.transfers(a, e) && fast.transfers(b, e) && a.size() == b.size(), "actual text allocations publish");
	for (size_t i = 0; i < a.size(); ++i)
		check(a[i].destination == b[i].destination && a[i].decoded == b[i].decoded, "complete actual allocation bytes equal at waiting boundary");
	check(normal.cursor() == fast.cursor() && normal.revealedGlyphs() == fast.revealedGlyphs() && normal.textEnded() == fast.textEnded(), "actual source continuation unchanged");
	std::printf("fast original fixture: prefix=%u fast_updates=%u ordinary_updates=%u glyphs=%zu; no image/reference/gameplay\n", prefix, fastTicks, normalTicks, fast.revealedGlyphs());
}
void continuationContracts() {
	using namespace Snatcher;
	std::string e;
	DialogueWindow w;
	auto assets = syntheticAssets();
	auto layout = freshModuleDialogueLayout();
	check(w.loadAssets(assets.data(), assets.size(), e), "continuation assets");
	const uint8_t automatic[] = {0xf4, 'A', 0xf6, 'B', 0xff};
	check(w.begin(automatic, sizeof(automatic), 0, 0, layout, e), "F4 source marker accepted");
	for (unsigned i = 0; i < 100 && !w.waiting(); ++i)
		check(w.tick(false, e), "automatic first page reveal");
	check(w.waiting() && w.mode() == 2 && !w.textEnded(), "F4 owns prompt mode before page end");
	auto patterns = w.patterns();
	for (unsigned i = 0; i < 40; ++i)
		check(w.tick(true, e) && w.waiting() && w.patterns() == patterns, "paused prompt does not advance");
	for (unsigned i = 0; i < 12; ++i)
		check(w.tick(false, e) && w.waiting(), "original first prompt frame duration");
	check(w.tick(false, e) && !w.waiting() && !w.finished() && w.takeViewAction() == kDialogueCloseView, "source final prompt frame schedules close");
	check(w.takeViewAction() == kDialogueNoViewAction && w.tick(false, e) && w.tick(false, e) && w.takeViewAction() == kDialogueReopenView, "source clear then reopen phases");
	for (unsigned i = 0; i < 100 && !w.waiting(); ++i)
		check(w.tick(false, e), "automatic continuation reveal");
	check(w.waiting() && w.textEnded() && w.mode() == 2 && w.revealedGlyphs() == 2, "mode persists across automatic pages");
	for (unsigned i = 0; i < 30 && !w.finished(); ++i)
		check(w.tick(false, e), "automatic terminal continuation");
	check(w.finished() && w.takeViewAction() == kDialogueCloseView, "terminal automatic owner ends exactly once");
	const uint8_t text[] = {'A', 0xff};
	for (unsigned mode = 0; mode < 4; ++mode)
		for (unsigned speaker = 0; speaker < 2; ++speaker) {
			check(w.begin(text, sizeof(text), 0, uint16_t(mode * 256 + speaker), layout, e), "high mode independently owned");
			for (unsigned i = 0; i < 100 && !w.waiting(); ++i)
				check(w.tick(false, e), "highmode reveal");
			for (unsigned i = 0; i < 40 && !w.finished(); ++i)
				check(w.tick(false, e), "highmode prompt updates");
			check(w.finished() == (mode != 0 && speaker == 0), "special speaker suppresses automatic prompt");
			if (!w.finished())
				check(w.acknowledge(e) && w.tick(false, e) && w.finished(), "manual acknowledgement remains owned");
		}
}
void mouseRevealContracts() {
	using namespace Snatcher;
	std::string error;
	DialogueWindow window;
	auto assets = syntheticAssets();
	auto layout = freshModuleDialogueLayout();
	check(!window.revealing(), "inactive window cannot expose reveal input");
	check(window.loadAssets(assets.data(), assets.size(), error), "mouse reveal assets");
	const uint8_t text[] = {'A', 'B', 'A', 0xff};
	check(window.begin(text, sizeof(text), 0, 0, layout, error) && window.revealing(), "active nonmenu source reveal owns click");
	check(window.tick(false, error) && window.tick(false, error) && window.revealedGlyphs() == 1, "source delay prefix before mouse confirm");
	MouseInput mouse;
	MouseContext context;
	context.kind = kMouseDialogue;
	context.generation = 1;
	context.ready = true;
	context.targets.push_back(MouseTarget(MouseRect(0, 0, 256, 224), 0));
	check(mouse.handle(context, MouseEvent(kMouseLeftDown, 20, 20)).kind == kMouseActivate, "fresh reveal click publishes semantic confirm");
	check(window.tick(false, error, true) && window.revealedGlyphs() == 3 && !window.waiting(), "mouse pulse accelerates without acknowledgement");
	check(window.tick(false, error) && window.waiting() && !window.revealing(), "waiting boundary is no longer reveal input");
	check(mouse.handle(context, MouseEvent(kMouseLeftDown, 20, 20)).kind == kMouseNoAction && !window.finished(), "held reveal click cannot acknowledge new waiting boundary");
	check(mouse.handle(context, MouseEvent(kMouseLeftUp, 20, 20)).kind == kMouseNoAction, "release does not acknowledge");
	check(mouse.handle(context, MouseEvent(kMouseLeftDown, 20, 20)).kind == kMouseActivate && window.acknowledge(error), "separate fresh click acknowledges source page");
	check(!window.revealing() && window.tick(false, error) && window.finished(), "close transition cannot expose reveal input");
	std::vector<uint8_t> menu(0x3802, 0xff);
	menu[0x3800] = 'A';
	check(window.beginMenu(menu.data(), menu.size(), std::vector<uint16_t>(1, 0), 0, layout, error) && window.active() && !window.revealing(), "active menu never leaks dialogue reveal context");
	window.cancel();
	check(!window.revealing(), "cancel releases reveal owner");
	std::printf("mouse reveal integration: %u checks,0 failures; no gameplay interaction\n", checks);
}
int main(int argc, char **argv) {
	using namespace Snatcher;
	if (argc == 2 && std::string(argv[1]) == "--mouse-reveal") {
		mouseRevealContracts();
		return 0;
	}
	focused();
	continuationContracts();
	fastRevealContracts();
	if (argc == 6 && std::string(argv[1]) == "--fast-reveal-assets") {
		fastRevealAssets(bytes(argv[2]), bytes(argv[3]), size_t(std::stoul(argv[4])), uint16_t(std::stoul(argv[5])));
		std::printf("dialogue fast original: %u checks,0 failures\n", checks);
		return 0;
	}
	std::string e;
	DialogueWindow w;
	DialogueLayout config = freshModuleDialogueLayout();
	uint8_t text[] = {0x41, 0xff};
	check(!w.begin(text, 2, 0, 0, config, e), "unowned original assets reject");
	check(!w.tick(false, e) || !w.active(), "inactive update has no activation");
	if (argc == 1) {
		std::printf("dialogue window: %u checks,0 failures; original fixture NOT RUN\n", checks);
		return 0;
	}
	if (argc == 4 && std::string(argv[1]) == "--corpus") {
		std::vector<uint8_t> sub = bytes(argv[2]);
		check(w.loadAssets(sub.data(), sub.size(), e), "original corpus source assets");
		std::ifstream in(argv[3]);
		std::string id, path;
		size_t offset;
		unsigned speaker;
		size_t accepted = 0, rejected = 0, voice = 0, total = 0;
		while (in >> id >> path >> offset >> speaker) {
			++total;
			std::vector<uint8_t> data = bytes(path.c_str());
			bool ok = w.begin(data.data(), data.size(), offset, uint16_t(speaker), config, e);
			for (unsigned tick = 0; ok && !w.waiting() && tick < 4096; ++tick)
				ok = w.tick(false, e);
			ok = ok && w.waiting();
			if (ok) {
				++accepted;
				if (w.mode() == 2)
					++voice;
			} else {
				++rejected;
				std::printf("unsupported\t%s\t%s\n", id.c_str(), e.c_str());
			}
		}
		std::printf("dialogue corpus: %zu entries, %zu first pages generated, %zu unsupported, %zu automatic prompt-mode first pages\n", total, accepted, rejected, voice);
		return in.bad() ? 3 : 0;
	}
	if (argc != 5 && argc != 11)
		return 2;
	std::vector<uint8_t> sub = bytes(argv[1]), scenario = bytes(argv[2]);
	check(w.loadAssets(sub.data(), sub.size(), e), "original font speaker and prompt data load");
	bool menu = std::string(argv[3]).find("menu:") == 0;
	if (menu) {
		std::vector<uint16_t> identities;
		std::string rest = std::string(argv[3]).substr(5);
		while (!rest.empty()) {
			size_t comma = rest.find(',');
			identities.push_back(uint16_t(std::stoul(rest.substr(0, comma))));
			if (comma == std::string::npos)
				break;
			rest.erase(0, comma + 1);
		}
		check(w.beginMenu(scenario.data(), scenario.size(), identities, unsigned(std::stoul(argv[4])), config, e), "original command identity menu");
	} else
		check(w.begin(scenario.data(), scenario.size(), 0x3800 + std::stoul(argv[3]), uint16_t(std::stoul(argv[4])), config, e), "original source dialogue entry");
	size_t ticks = 0;
	for (; ticks < 4000 && !w.waiting(); ++ticks)
		check(w.tick(false, e), "deterministic original glyph update");
	check(w.waiting() && !w.finished(), "page waits for actual input");
	std::vector<uint8_t> frozen = w.patterns();
	check(w.tick(true, e) && w.patterns() == frozen, "pause preserves text state");
	check(w.tick(false, e), "first source prompt phase");
	std::vector<GraphicsTransfer> packets;
	check(w.transfers(packets, e) && packets.size() == (menu ? 4u : 3u) && packets[0].decoded.size() == 8192 && packets[1].decoded.size() == 512, "owned allocations export");
	if (!menu) {
		check(w.acknowledge(e), "actual acknowledgement accepted");
		if (w.textEnded())
			check(w.tick(false, e), "source terminal producer phase");
		check(w.finished() == w.textEnded(), "terminal state is distinct from reveal");
	} else
		check(!w.acknowledge(e), "menu choice belongs to command owner");
	std::printf("dialogue window: %u checks,0 failures; reveal_ticks=%zu glyphs=%zu\n", checks, ticks, w.revealedGlyphs());
	if (argc == 11) {
		std::vector<uint8_t> resource = bytes(argv[5]), paletteBytes = bytes(argv[7]);
		SceneAssets assets;
		check(parseSceneAssets(resource.data(), resource.size(), unsigned(std::stoul(argv[6])), 4 * 1024 * 1024, assets, e) == kSceneAssetsReady, "original desk asset packet");
		SceneRenderer renderer;
		SceneLayout layout;
		layout.width = 256;
		layout.height = 224;
		layout.columns = 32;
		layout.rows = 64;
		SceneViewBand band;
		band.firstRow = menu ? 137 : 144;
		band.sourceY[0] = band.sourceY[1] = 256;
		layout.viewBands.push_back(band);
		check(renderer.configure(layout, e) && renderer.establishSceneReset(kSceneTallLayout, e), "explicit observed source view fixture");
		for (const GraphicsTransfer &t : assets.transfers)
			check(renderer.applyTransfer(t, e), "resource allocations");
		for (const GraphicsTransfer &t : packets)
			check(renderer.applyTransfer(t, e), "native owned dialogue allocations");
		std::vector<PlacedPiece> drawList;
		if (menu)
			check(w.menuPieces(drawList, e), "native original menu cursor geometry");
		std::ifstream in(argv[9]);
		std::string kind;
		while (in >> kind) {
			if (kind != "actor")
				return 3;
			unsigned table, frame, style, paletteOverride;
			int x, y;
			if (!(in >> table >> frame >> x >> y >> style >> paletteOverride))
				return 3;
			std::vector<FramePiece> geometry;
			std::vector<PlacedPiece> pieces;
			FramePlacement p;
			p.x = x;
			p.y = y;
			p.flipX = (style & 1) != 0;
			p.flipY = (style & 2) != 0;
			p.overridePalette = (paletteOverride & 128) != 0;
			p.palette = paletteOverride & 3;
			check(readFrameGeometry(resource.data(), resource.size(), table, frame, 4096, geometry, e) && placeFrame(geometry, p, 4096, pieces, e), "explicit original actor state");
			drawList.insert(drawList.end(), pieces.begin(), pieces.end());
		}
		std::vector<uint16_t> palette;
		for (size_t i = 0; i < paletteBytes.size(); i += 2)
			palette.push_back(uint16_t(uint16_t(paletteBytes[i]) << 8 | paletteBytes[i + 1]));
		SceneImage image;
		check(renderer.setPalette(palette, 0, e) && renderer.render(drawList, kSceneReferenceRGB565, image, e), "generalized full frame compose");
		std::ofstream out(argv[8], std::ios::binary);
		out.write(reinterpret_cast<const char *>(image.rgb.data()), image.rgb.size());
		std::ofstream patterns(argv[10], std::ios::binary);
		patterns.write(reinterpret_cast<const char *>(packets[0].decoded.data()), packets[0].decoded.size());
		check(bool(out) && bool(patterns), "private native image export");
	}
	return 0;
}
