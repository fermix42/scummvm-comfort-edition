/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../scene_state.h"
#include <cstdio>
#include <algorithm>
#include <stdexcept>
#include <fstream>
#include <iterator>
namespace {
unsigned checks;
void check(bool b, const char *why) {
	++checks;
	if (!b)
		throw std::runtime_error(why);
}
void w(std::vector<uint8_t> &b, size_t at, unsigned v) {
	b[at] = uint8_t(v >> 8);
	b[at + 1] = uint8_t(v);
}
void l(std::vector<uint8_t> &b, size_t at, unsigned v) {
	w(b, at, v >> 16);
	w(b, at + 2, v);
}
struct Source : Snatcher::SceneStateSource {
	std::vector<uint8_t> bytes, system;
	unsigned sceneReads = 0, systemReads = 0;
	bool loadSystemResource(std::vector<uint8_t> &out, std::string &error) override {
		++systemReads;
		if (system.empty()) {
			error = "unowned system resource";
			return false;
		}
		out = system;
		return true;
	}
	bool loadSceneResource(uint16_t id, std::vector<uint8_t> &out, std::string &e) override {
		++sceneReads;
		if (id != 22) {
			e = "unknown source";
			return false;
		}
		out = bytes;
		return true;
	}
};
} // namespace
void fastRevealState(const char *subPath) {
	using namespace Snatcher;
	std::ifstream in(subPath, std::ios::binary);
	std::vector<uint8_t> sub((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	std::string error;
	DialogueWindow live, restored;
	const uint8_t line[] = {'A', 'B', 'C', 'D', 0xf6, 'A', 0xff};
	check(live.loadAssets(sub.data(), sub.size(), error) && live.begin(line, sizeof(line), 0, 0, freshModuleDialogueLayout(), error), "source-owned reveal fixture");
	for (unsigned i = 0; i < 2; ++i)
		check(live.tick(false, error), "source-produced mid-reveal prefix");
	std::vector<uint8_t> packet;
	check(SceneStateCodec::encodeDialogue(live, packet, error) && SceneStateCodec::decodeDialogue(packet, sub, restored, error), "actual codec restores mid-reveal owner");
	check(live.tick(false, error, true) && restored.tick(false, error, true), "matching semantic confirm after restore");
	std::vector<uint8_t> a, b;
	check(SceneStateCodec::encodeDialogue(live, a, error) && SceneStateCodec::encodeDialogue(restored, b, error) && a == b, "fast reveal state byte exact after restore");
	check(live.revealedGlyphs() == 4 && !live.waiting() && !live.finished(), "restored pulse does not invent page completion");
	check(live.tick(false, error) && restored.tick(false, error) && live.waiting() && restored.waiting(), "restored source pause remains real input barrier");
	check(live.acknowledge(error) && restored.acknowledge(error), "actual continuation acknowledgement");
	auto drainViews = [&]() {for(;;){DialogueViewAction a=live.takeViewAction(),b=restored.takeViewAction();check(a==b,"same actual source view publication");if(a==kDialogueNoViewAction)break;} };
	drainViews();
	for (unsigned i = 0; i < 12; ++i) {
		check(live.tick(false, error) && restored.tick(false, error), "restored continued source update");
		drainViews();
		check(SceneStateCodec::encodeDialogue(live, a, error) && SceneStateCodec::encodeDialogue(restored, b, error) && a == b, "future source delay/page state exact");
	}
}
int main(int argc, char **argv) {
	using namespace Snatcher;
	try {
		if (argc == 3 && std::string(argv[1]) == "--fast-reveal-state") {
			fastRevealState(argv[2]);
			std::printf("dialogue fast state: %u checks passed\n", checks);
			return 0;
		}
		std::string error;
		Source source;
		source.bytes.assign(4096, 0);
		auto &b = source.bytes;
		l(b, 0, 0x28008);
		l(b, 4, 0x28020);
		w(b, 32, 2);
		b[34] = 2;
		b[35] = 12;
		b[36] = 29;
		w(b, 38, 3);
		w(b, 40, 4);
		l(b, 42, 0x28080);
		w(b, 46, 512 - 48);
		b[48] = 0x80;
		for (unsigned i = 0; i < 128; ++i)
			w(b, 128 + i * 2, 272);
		w(b, 406, 1);
		b[512] = 0;
		b[515] = 3;
		b[516] = 0x82;
		w(b, 518, 0);
		SceneRuntime scene;
		SceneLayout layout;
		layout.width = layout.height = 16;
		layout.columns = layout.rows = 32;
		layout.planeEnabled[0] = layout.planeEnabled[1] = false;
		check(scene.configure(layout, error), "layout");
		scene.establishBlankAssets();
		check(scene.setPalette(std::vector<uint16_t>(128, 0), 0, error) && scene.setTransferChannel(0, error), "palette/cache ownership");
		scene.establishFreshModuleDialogueContext();
		scene.establishFreshAnimationClock();
		scene.establishSceneFlags(0);
		check(scene.install(22, b, 0, error) && scene.tick(false, error), "actual actor resource fixture");
		NativeSaveSection section;
		check(SceneStateCodec::encode(scene, section, error), error.c_str());
		SceneRuntime restored;
		source.sceneReads = 0;
		check(SceneStateCodec::decode(section, source, restored, error), error.c_str());
		check(source.sceneReads == 1, "one verified scene source reload shared by current asset and retained actor");
		check(restored.animation(29)->remaining == scene.animation(29)->remaining && restored.animation(29)->recordIndex == scene.animation(29)->recordIndex, "inflight actor duration preserved");
		for (unsigned i = 0; i < 30; ++i) {
			check(scene.tick(false, error) && restored.tick(false, error), "continued native actor");
			check(scene.animation(29)->remaining == restored.animation(29)->remaining && scene.animation(29)->recordIndex == restored.animation(29)->recordIndex, "loop continuation exact");
		}
		check(scene.requestVisualCommand(3, error), "source persistent secondary line-scroll owner starts");
		for (unsigned i = 0; i < 19; ++i)
			check(scene.beginFrame(false, error, int(i)), "line-scroll clock advances independently of actor coordinator");
		NativeSaveSection scrolling;
		check(SceneStateCodec::encode(scene, scrolling, error) && SceneStateCodec::decode(scrolling, source, restored, error), "line-scroll semantic fields source-bound restore");
		for (unsigned i = 19; i < 39; ++i) {
			check(scene.beginFrame(false, error, int(i)) && restored.beginFrame(false, error, int(i)), "line-scroll restored global cadence");
			NativeSaveSection a, b;
			check(SceneStateCodec::encode(scene, a, error) && SceneStateCodec::encode(restored, b, error) && a.bytes == b.bytes, "line-scroll save continuation is byte-exact native ownership");
		}
		NativeSaveSection before;
		check(SceneStateCodec::encode(restored, before, error), "snapshot before corruption");
		for (size_t n = 0; n < section.bytes.size(); n += 97) {
			NativeSaveSection bad = section;
			bad.bytes.resize(n);
			check(!SceneStateCodec::decode(bad, source, restored, error), "truncation rejected");
		}
		NativeSaveSection after;
		check(SceneStateCodec::encode(restored, after, error) && before.bytes == after.bytes, "failed load leaves scene unchanged");
		SceneRuntime settled = restored;
		SceneActorPatch stopped;
		stopped.fields = SceneActorPatch::kFlags | SceneActorPatch::kRecord;
		stopped.flags = 3;
		stopped.record = 0xffff;
		check(settled.patchActor(29, stopped, error), "source settled actor flags3 wrappingcursor");
		NativeSaveSection settlement;
		check(SceneStateCodec::encode(settled, settlement, error) && SceneStateCodec::decode(settlement, source, settled, error), "settled FFFF cursor snapshot restores without fake retirement");
		SceneActorView settledView;
		check(settled.updateObjects(false, error) && settled.inspectActor(29, settledView, error) && settledView.active && settledView.flags == 3 && settledView.record == 0xffff, "actual pause/render flags preserve restored wrappingcursor");
		source.bytes[513] ^= 1;
		check(!SceneStateCodec::decode(section, source, restored, error), "wrong resource bytes rejected");
		if (argc == 2) {
			std::ifstream input(argv[1], std::ios::binary);
			source.system.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
			check(bool(input) && !source.system.empty(), "private source system fixture");
			source.bytes = b;
			source.bytes[513] ^= 1;
			SceneRuntime overlay = scene;
			SceneLayout full = layout;
			full.width = 256;
			full.height = 224;
			full.columns = 32;
			full.rows = 64;
			full.planeEnabled[0] = full.planeEnabled[1] = true;
			check(overlay.configure(full, error), "full native system fixture layout");
			overlay.establishFreshMusicContext();
			overlay.setMusicSuppressed(true);
			overlay.setSoundContext(false, 0);
			check(overlay.loadSharedGraphicsEffects(source.system.data(), source.system.size(), error) && overlay.installSystemPresentation(source.system, 9, 0, error), error.c_str());
			for (unsigned tick = 0; tick < 100; ++tick) {
				check(overlay.tick(false, error), error.c_str());
				if (overlay.transferBusy())
					check(overlay.commitTransfers(error), "system transfer commit");
				overlay.takeEffects();
				overlay.takeMusicCommands();
			}
			check(overlay.systemActor(1), "system source actor ownership");
			NativeSaveSection systemSave;
			check(SceneStateCodec::encode(overlay, systemSave, error), error.c_str());
			SceneRuntime loadedSystem;
			check(SceneStateCodec::decode(systemSave, source, loadedSystem, error) && loadedSystem.systemActor(1), error.c_str());
			DialogueWindow w, copy;
			const uint8_t line[] = {'A', 'B', 'C', 'D', 0xff};
			check(w.loadAssets(source.system.data(), source.system.size(), error) && w.begin(line, sizeof(line), 0, 0, freshModuleDialogueLayout(), error), "original-font dialogue owner");
			for (unsigned i = 0; i < 2; ++i)
				check(w.tick(false, error), "mid-reveal update");
			check(SceneStateCodec::dialogueAssociation(w, std::vector<uint8_t>(line, line + sizeof(line)), 0, 0, false) && !SceneStateCodec::dialogueAssociation(w, std::vector<uint8_t>(line, line + sizeof(line)), 0, 1, false), "dialogue continuation binds exact original text/speaker owner");
			std::vector<uint8_t> payload;
			check(SceneStateCodec::encodeDialogue(w, payload, error) && SceneStateCodec::decodeDialogue(payload, source.system, copy, error), "mid-reveal snapshot restore");
			for (unsigned i = 0; i < 100; ++i) {
				check(w.tick(false, error) && copy.tick(false, error), "dialogue continuation updates");
				check(w.patterns() == copy.patterns() && w.cursor() == copy.cursor() && w.revealedGlyphs() == copy.revealedGlyphs() && w.waiting() == copy.waiting(), "dialogue continuation exact");
			}
			for (size_t n = 0; n < payload.size(); n += 61) {
				auto truncated = payload;
				truncated.resize(n);
				check(!SceneStateCodec::decodeDialogue(truncated, source.system, copy, error), "dialogue payload truncation rejected");
			}
			std::vector<uint8_t> menu(0x3900, 0xff);
			menu[0x3800] = 'A';
			menu[0x380a] = 'B';
			check(w.beginMenu(menu.data(), menu.size(), std::vector<uint16_t>{0, 10}, 1, freshModuleDialogueLayout(), error), "source menu owner");
			check(SceneStateCodec::menuAssociation(w, 1, false) && !SceneStateCodec::menuAssociation(w, 1, true) && !SceneStateCodec::menuAssociation(w, 0, false), "menu waits through command owner, not dialogue acknowledgement");
			check(SceneStateCodec::encodeDialogue(w, payload, error) && SceneStateCodec::decodeDialogue(payload, source.system, copy, error) && SceneStateCodec::menuAssociation(copy, 1, false), "restored menu association");
		}
		Source terminalSource;
		terminalSource.bytes = source.bytes;
		terminalSource.bytes[512] = 0x80;
		terminalSource.bytes[513] = terminalSource.bytes[514] = terminalSource.bytes[515] = 0;
		SceneRuntime terminalScene;
		check(terminalScene.configure(layout, error), "terminal persistence layout");
		terminalScene.establishBlankAssets();
		terminalScene.establishFreshAnimationClock();
		terminalScene.establishFreshModuleDialogueContext();
		terminalScene.establishSceneFlags(0);
		check(terminalScene.setPalette(std::vector<uint16_t>(128, 0), 0, error) && terminalScene.setTransferChannel(0, error) && terminalScene.install(22, terminalSource.bytes, 0, error) && terminalScene.tick(false, error), "real terminal source establishes clear provenance");
		NativeSaveSection terminalSave;
		check(SceneStateCodec::encode(terminalScene, terminalSave, error) && terminalSave.bytes[3] == 'T', "SNST versions the shared font mode with retained graphics publication owners");
		SceneRuntime restoredTerminal;
		SceneActorView clearedView;
		check(SceneStateCodec::decode(terminalSave, terminalSource, restoredTerminal, error) && restoredTerminal.inspectActor(29, clearedView, error) && clearedView.cleared && clearedView.phaseKnown && !clearedView.owned && clearedView.phase == 0 && clearedView.record == 0 && clearedView.remaining == 0, "cleared provenance survives asset-verified semantic reconstruction");
		check(restoredTerminal.inspectActor(30, clearedView, error) && !clearedView.cleared && !clearedView.phaseKnown, "uninitialized sibling stays unknown after restore");
		Source selfSource = terminalSource;
		selfSource.bytes[512] = 0x95;
		selfSource.bytes[513] = 29;
		SceneRuntime selfScene;
		check(selfScene.configure(layout, error), "self95 snapshot layout");
		selfScene.establishBlankAssets();
		selfScene.establishFreshAnimationClock();
		selfScene.establishFreshModuleDialogueContext();
		selfScene.establishSceneFlags(0);
		check(selfScene.setPalette(std::vector<uint16_t>(128, 0), 0, error) && selfScene.setTransferChannel(0, error) && selfScene.install(22, selfSource.bytes, 0, error) && selfScene.tick(false, error), "self95 source-owned semantic retirement");
		NativeSaveSection selfSave, selfAgain;
		SceneRuntime selfLoaded;
		check(SceneStateCodec::encode(selfScene, selfSave, error) && SceneStateCodec::decode(selfSave, selfSource, selfLoaded, error) && selfLoaded.inspectActor(29, clearedView, error) && clearedView.cleared && !clearedView.owned && !clearedView.active && clearedView.record == 1 && clearedView.remaining == 0, "inactive self95 semantic state roundtrips without low-page artifact");
		check(SceneStateCodec::encode(selfLoaded, selfAgain, error) && selfSave.bytes == selfAgain.bytes, "self95 existing scene schema roundtrip is byte exact");
		check(selfScene.tick(false, error) && selfLoaded.tick(false, error) && SceneStateCodec::encode(selfScene, selfSave, error) && SceneStateCodec::encode(selfLoaded, selfAgain, error) && selfSave.bytes == selfAgain.bytes, "inactive self95 future continuation remains byte exact");
		NativeSaveSection futureScene = terminalSave;
		futureScene.bytes[3] = 'U';
		check(!SceneStateCodec::decode(futureScene, terminalSource, restoredTerminal, error) && restoredTerminal.inspectActor(29, clearedView, error) && clearedView.cleared, "future scene schema rejected transactionally");
		SceneRuntime phone = terminalScene;
		SceneLayout tall = layout;
		tall.width = 256;
		tall.height = 224;
		tall.columns = 32;
		tall.rows = 64;
		std::vector<uint16_t> phoneColors(128, 0x222);
		for (unsigned i = 80; i < 128; ++i)
			phoneColors[i] = 0x444;
		check(phone.configure(tall, error) && phone.setPalette(phoneColors, 0, error) && phone.requestVisualCommand(0x1c, error) && phone.beginFrame(false, error) && phone.beginFrame(false, error), "actual1C publisher establishes safe persistent displayed history");
		NativeSaveSection phoneSave;
		SceneRuntime loadedPhone;
		check(SceneStateCodec::encode(phone, phoneSave, error) && SceneStateCodec::decode(phoneSave, terminalSource, loadedPhone, error) && loadedPhone.displayedPaletteKnown() && loadedPhone.displayedPaletteColors() == phone.displayedPaletteColors(), "SNSH retains final displayed48 colors independently of computed primary");
		SceneImage phoneImage, loadedImage;
		check(phone.render(kSceneRGB888, phoneImage, error) && loadedPhone.render(kSceneRGB888, loadedImage, error) && phoneImage.rgb == loadedImage.rgb, "saved frame baseline and ordered lower publication reproduce exactRGB");
		check(phone.requestVisualCommand(0xfe, error) && loadedPhone.requestVisualCommand(0xfe, error) && phone.beginFrame(false, error) && loadedPhone.beginFrame(false, error) && phone.displayedPaletteColors() == loadedPhone.displayedPaletteColors() && loadedPhone.displayedPaletteColors()[16] == 0x444, "both restored histories retain lower colors through real cleanup");
		SceneRuntime latchPixels = phone;
		SceneLayout latchLayout = tall;
		latchLayout.planeEnabled[0] = true;
		latchLayout.planeEnabled[1] = false;
		GraphicsTransfer retainedTile;
		retainedTile.destination = 32;
		retainedTile.decoded.assign(32, 0x11);
		check(latchPixels.configure(latchLayout, error) && latchPixels.applyTransfer(retainedTile, error) && latchPixels.fillPlaneCells(0, 0, 0, 32, 64, 0x2001, error), "actual retained-palette pixel fixture");
		SceneImage latchImage;
		check(latchPixels.render(kSceneRGB888, latchImage, error) && latchImage.rgb[0] == 68 && latchImage.rgb[1] == 68 && latchImage.rgb[2] == 68, "post-phone pixels use physically retained444 rather than computed222");
		check(phone.requestPalettePublication(255, error) && loadedPhone.requestPalettePublication(255, error) && phone.beginFrame(false, error) && loadedPhone.beginFrame(false, error) && loadedPhone.displayedPaletteColors()[16] == 0x222, "future primary dirty produces equal restored continuation");
		NativeSaveSection legacyPalette = terminalSave;
		check(legacyPalette.bytes.size() > 280, "versioned baseline owns explicit appended publisher fields");
		legacyPalette.bytes[3] = 'G';
		const size_t phonePublicationBytes = 9;
		const size_t emptyEnvironmentHistoryBytes = 2 + 1 + 1 + 8 + 64 + 4;
		legacyPalette.bytes.resize(legacyPalette.bytes.size() - 24 - 280 - emptyEnvironmentHistoryBytes - phonePublicationBytes - 1033);
		SceneRuntime legacyPhone;
		check(SceneStateCodec::decode(legacyPalette, terminalSource, legacyPhone, error) && !legacyPhone.displayedPaletteKnown(), "legacySNSG does not invent physical displayed history");
		check(!legacyPhone.requestVisualCommand(0x1c, error) && legacyPhone.setPalette(phoneColors, 0, error) && legacyPhone.requestVisualCommand(0x1c, error), "newphone rejects unknownlegacyhistory until a real supplied publication owner");
		NativeSaveSection badLatch = terminalSave;
		badLatch.bytes[badLatch.bytes.size() - 24 - 276 - emptyEnvironmentHistoryBytes - phonePublicationBytes - 1033] = 0x10;
		check(!SceneStateCodec::decode(badLatch, terminalSource, loadedPhone, error), "malformed displayed palette cannot bypass semanticcolor validation");
		SceneRuntime pending = terminalScene;
		check(pending.configure(tall, error) && pending.requestVisualCommand(0x1c, error) && pending.requestVisualCommand(0x1d, error), "mailbox last requested phone wins before worker acceptance");
		uint8_t pendingCommand = 0, acceptedCommand = 0;
		check(pending.pendingPhoneRequest(pendingCommand) && pendingCommand == 0x1d && pending.visualCommand(acceptedCommand) && acceptedCommand != 0x1d, "diagnostic command remains accepted rather than requested");
		check(pending.beginFrame(true, error) && pending.pendingPhoneRequest(pendingCommand), "paused frame does not consume phone mailbox");
		check(!pending.requestVisualCommand(0x34, error) && pending.pendingPhoneRequest(pendingCommand) && pendingCommand == 0x1d, "invalid unrelated request preserves pending phone transactionally");
		NativeSaveSection pendingSave;
		SceneRuntime resumedPending;
		check(SceneStateCodec::encode(pending, pendingSave, error) && SceneStateCodec::decode(pendingSave, terminalSource, resumedPending, error) && resumedPending.pendingPhoneRequest(pendingCommand) && pendingCommand == 0x1d, "SNSJ preserves pending request separately from accepted computation");
		for (unsigned i = 0; i < 3; ++i) {
			check(pending.beginFrame(false, error) && resumedPending.beginFrame(false, error), "pending phone resumes at actual worker publication boundary");
			check(pending.phoneVisualState().mode == resumedPending.phoneVisualState().mode && pending.phoneVisualState().offset == resumedPending.phoneVisualState().offset && pending.phoneFramePublication().tag == resumedPending.phoneFramePublication().tag && pending.phoneFramePublication().upperBY == resumedPending.phoneFramePublication().upperBY, "pending and physical phone histories continue exactly");
		}
		check(pending.phoneFramePublication().upperBY == 88 && pending.phoneVisualState().offset == 80, "upper publication precedes current computation");
		for (unsigned field = 0; field < 7; ++field) {
			NativeSaveSection malformed = pendingSave;
			malformed.bytes[malformed.bytes.size() - 24 - 1035 + field] = 0xff;
			check(!SceneStateCodec::decode(malformed, terminalSource, resumedPending, error), "malformed appended phone publication rejected");
		}
		SceneRuntime cancelled = terminalScene;
		check(cancelled.configure(tall, error) && cancelled.requestVisualCommand(0x1c, error) && cancelled.requestVisualCommand(0x0d, error) && !cancelled.pendingPhoneRequest(pendingCommand), "ordinary primary replacement cancels unaccepted phone request");
		SceneRuntime literalPhone = terminalScene;
		SceneLayout visiblePhone = tall;
		visiblePhone.planeEnabled[1] = true;
		GraphicsTransfer phoneTiles;
		phoneTiles.destination = 32;
		phoneTiles.decoded.assign(64, 0x11);
		for (unsigned i = 32; i < 64; ++i)
			phoneTiles.decoded[i] = 0x22;
		std::vector<uint16_t> distinctColors(128, 0);
		distinctColors[1] = 0x00e;
		distinctColors[2] = 0xe00;
		check(literalPhone.configure(visiblePhone, error) && literalPhone.setPalette(distinctColors, 0, error) && literalPhone.applyTransfer(phoneTiles, error) && literalPhone.fillPlaneCells(1, 0, 0, 32, 64, 1, error) && literalPhone.fillPlaneCells(1, 0, 0, 32, 12, 2, error) && literalPhone.requestVisualCommand(0x17, error), "legacy literal phone setup with distinguishable source rows");
		for (unsigned i = 0; i < 8; ++i)
			check(literalPhone.beginFrame(false, error), "legacy stable phone computation");
		SceneLayout literal = literalPhone.framePresentationLayout();
		check(literalPhone.configure(literal, error), "old schema literal phone layout fixture");
		NativeSaveSection literalSave;
		check(SceneStateCodec::encode(literalPhone, literalSave, error), "literal phone fixture encode");
		literalSave.bytes[3] = 'I';
		literalSave.bytes.resize(literalSave.bytes.size() - 24 - 1042);
		SceneRuntime literalLoaded;
		check(SceneStateCodec::decode(literalSave, terminalSource, literalLoaded, error) && !literalLoaded.phoneFramePublication().known, "SNSI has no invented prior physical program");
		SceneImage literalBefore, literalAfter;
		check(literalPhone.render(kSceneRGB888, literalBefore, error) && literalLoaded.render(kSceneRGB888, literalAfter, error) && literalBefore.rgb == literalAfter.rgb, "legacy first RGB retains literal stored layout");
		check(literalLoaded.beginFrame(false, error) && literalLoaded.framePresentationLayout().sourceY[1] == 96 && literalLoaded.render(kSceneRGB888, literalAfter, error) && literalBefore.rgb == literalAfter.rgb, "legacy stable phone next frame replaces rather than doubles source offset");
		check(literalLoaded.requestVisualCommand(0xfe, error) && literalLoaded.beginFrame(false, error) && literalLoaded.phoneVisualState().mode == 0, "stable legacy17 real cleanup preserves this frame physical publication");
		SceneLayout zeroLiteral = literalLoaded.framePresentationLayout();
		check(literalLoaded.configure(zeroLiteral, error) && SceneStateCodec::encode(literalLoaded, literalSave, error), "legacy zero computed owner can retain literal physical frame");
		literalSave.bytes[3] = 'I';
		literalSave.bytes.resize(literalSave.bytes.size() - 24 - 1042);
		SceneRuntime zeroLoaded;
		check(SceneStateCodec::decode(literalSave, terminalSource, zeroLoaded, error) && literalLoaded.render(kSceneRGB888, literalBefore, error) && zeroLoaded.render(kSceneRGB888, literalAfter, error) && literalBefore.rgb == literalAfter.rgb, "legacy mode0 first RGB preserves stored physical frame without invented history");
		check(zeroLoaded.beginFrame(false, error) && zeroLoaded.render(kSceneRGB888, literalAfter, error) && literalBefore.rgb == literalAfter.rgb, "legacy mode0 delegate does not invent an ordinary base on future frame");
		check(zeroLoaded.requestVisualCommand(0x0f, error) && (zeroLoaded.presentationLayout().sourceY[1] != zeroLiteral.sourceY[1] || zeroLoaded.presentationLayout().viewBands.size() != zeroLiteral.viewBands.size()), "real dialogue producer establishes ordinary layout after legacy literal fallback");
		Source environmentSource = terminalSource;
		environmentSource.system.assign(0xf322 - 0xd400, 0);
		auto &sub = environmentSource.system;
		w(sub, 0xeede - 0xd400, 0xfff0);
		w(sub, 0xeee0 - 0xd400, 0x1e);
		w(sub, 0xeee2 - 0xd400, 0x1e);
		for (unsigned mode = 3; mode <= 9; ++mode)
			w(sub, 0xeede - 0xd400 + mode * 2, 0x1fc);
		sub[0xeef8 - 0xd400 + 2] = 1;
		sub[0xf08a - 0xd400 + 2] = 255;
		sub[0xf08e - 0xd400 + 2] = 255;
		SceneRuntime environment = terminalScene;
		check(environment.loadEnvironmentTables(sub.data(), sub.size(), error), "authored environmental table fixture");
		PlacedPiece seed = {100, 100, 8, 8, 0};
		check(environment.setMenuCursorPieces(std::vector<PlacedPiece>(64, seed), error) && environment.commitEnvironmentFrame(0, error) && environment.beginFrame(false, error) && environment.commitEnvironmentFrame(0, error), "menu task activation then actual complete native submission establishes previous slots");
		environment.clearMenuCursor();
		check(environment.setEnvironmentMode(2, error) && environment.commitEnvironmentFrame(1, error), "source mode2 uses real preceding submission");
		NativeSaveSection environmentSave;
		SceneRuntime restoredEnvironment;
		check(SceneStateCodec::encode(environment, environmentSave, error) && SceneStateCodec::decode(environmentSave, environmentSource, restoredEnvironment, error) && restoredEnvironment.environmentMode() == 2, error.c_str());
		SceneImage beforeImage, afterImage;
		check(environment.render(kSceneRGB888, beforeImage, error) && environment.render(kSceneRGB888, afterImage, error) && beforeImage.rgb == afterImage.rgb, "repeated screenshot does not advance environmental history");
		for (unsigned frame = 2; frame < 18; ++frame) {
			check(environment.commitEnvironmentFrame(uint8_t(frame), error) && restoredEnvironment.commitEnvironmentFrame(uint8_t(frame), error), "restored environmental owner has exact future submissions");
			NativeSaveSection left, right;
			check(SceneStateCodec::encode(environment, left, error) && SceneStateCodec::encode(restoredEnvironment, right, error) && left.bytes == right.bytes, "all native environmental fields and future history stay byte exact");
		}
		EnvironmentVisualTables retained;
		sub[0xf092 - 0xd400] ^= 1;
		check(!SceneStateCodec::decode(environmentSave, environmentSource, restoredEnvironment, error) && restoredEnvironment.environmentMode() == 2, "foreign environmental tables rejected without live-owner replacement");
		SceneRuntime freezePending = terminalScene;
		check(freezePending.configure(tall, error) && freezePending.requestVisualCommand(0x1c, error) && freezePending.requestVisualCommand(0xfd, error) && freezePending.pendingPhoneRequest(pendingCommand) && pendingCommand == 0x1c && freezePending.secondaryScrollFrozen(), "FD retains independent pending phone mailbox");
		SceneRuntime memoScene = terminalScene;
		check(memoScene.configure(tall, error) && memoScene.requestVisualCommand(3, error) && memoScene.requestVisualCommand(0xfd, error) && memoScene.requestVisualCommand(3, error) && memoScene.secondaryScrollFrozen(), "duplicate before first initialization retains frozen memo");
		check(memoScene.requestVisualCommand(4, error) && !memoScene.secondaryScrollFrozen(), "different pre-initialization request restarts secondary owner");
		SceneRuntime frozen = terminalScene;
		check(frozen.configure(tall, error) && frozen.requestVisualCommand(3, error), "secondary producer starts independently");
		for (unsigned i = 0; i < 19; ++i)
			check(frozen.beginFrame(false, error, int(i)), "secondary source cadence before freeze");
		uint8_t primaryBefore = 0, primaryAfter = 0;
		check(frozen.visualCommand(primaryBefore) && frozen.requestVisualCommand(0xfd, error) && frozen.secondaryScrollFrozen() && frozen.visualCommand(primaryAfter) && primaryBefore == primaryAfter, "FD freezes secondary without replacing primary");
		NativeSaveSection freezeSave, freezeAfter;
		check(SceneStateCodec::encode(frozen, freezeSave, error), "SNSK encodes frozen source table");
		for (unsigned i = 19; i < 39; ++i)
			check(frozen.beginFrame(false, error, int(i)), "frozen workers retain source history");
		check(SceneStateCodec::encode(frozen, freezeAfter, error) && freezeSave.bytes == freezeAfter.bytes, "frozen counters and published offsets remain byte exact");
		SceneRuntime freezeLoaded;
		check(SceneStateCodec::decode(freezeSave, terminalSource, freezeLoaded, error) && freezeLoaded.secondaryScrollFrozen(), "SNSK restores independent secondary freeze");
		check(freezeLoaded.requestVisualCommand(0xfe, error) && freezeLoaded.secondaryScrollFrozen(), "primary FE preserves secondary freeze");
		check(freezeLoaded.requestVisualCommand(1, error) && freezeLoaded.secondaryScrollFrozen(), "primary absolute request preserves freeze");
		check(freezeLoaded.requestVisualCommand(3, error) && !freezeLoaded.secondaryScrollFrozen() && freezeLoaded.beginFrame(false, error, 40), "initialized memo cleared so same-mode new request restarts frozen producer");
		check(freezeLoaded.requestVisualCommand(0xfd, error) && freezeLoaded.requestVisualCommand(4, error) && !freezeLoaded.secondaryScrollFrozen(), "changed secondary request replaces freeze");
		check(freezeLoaded.requestVisualCommand(0xfd, error) && freezeLoaded.requestVisualCommand(0xff, error) && !freezeLoaded.secondaryScrollFrozen(), "global FF clears secondary freeze");
		NativeSaveSection legacyFreeze = freezeSave;
		legacyFreeze.bytes[3] = 'J';
		legacyFreeze.bytes.resize(legacyFreeze.bytes.size() - 24 - 1035);
		check(SceneStateCodec::decode(legacyFreeze, terminalSource, freezeLoaded, error) && !freezeLoaded.secondaryScrollFrozen(), "legacy SNSJ has no successful native freeze producer");
		NativeSaveSection corruptFreeze = freezeSave;
		corruptFreeze.bytes[corruptFreeze.bytes.size() - 24 - 1035] = 2;
		check(!SceneStateCodec::decode(corruptFreeze, terminalSource, freezeLoaded, error) && !freezeLoaded.secondaryScrollFrozen(), "invalid freeze bool rejected transactionally");
		corruptFreeze = freezeSave;
		corruptFreeze.bytes[corruptFreeze.bytes.size() - 24 - 1034] = 7;
		check(!SceneStateCodec::decode(corruptFreeze, terminalSource, freezeLoaded, error), "invalid secondary memo rejected");
		std::printf("scene state: %u checks,0 failures\n", checks);
		return 0;
	} catch (const std::exception &e) {
		std::fprintf(stderr, "scene state failure: %s\n", e.what());
		return 1;
	}
}
