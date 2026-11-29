/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../scene_runtime.h"
#include "../runtime.h"
#include <cstdio>
#include <stdexcept>
#include <fstream>
#include <iterator>
#include <cstdlib>
#include <algorithm>
namespace {
unsigned checks;
// Establish completed dependent copies through real Main/worker boundaries;
// setup does not advance unrelated actors.
bool finishTransfers(Snatcher::SceneRuntime &scene, std::string &error) {
	if (!scene.commitTransfers(error))
		return false;
	for (unsigned i = 0; scene.transferBusy() && i < 32; ++i)
		if (!scene.beginFrame(false, error) || !scene.commitTransfers(error))
			return false;
	return !scene.transferBusy();
}
void check(bool value, const char *message) {
	++checks;
	if (!value) {
		std::fprintf(stderr, "FAILED: %s\n", message);
		throw std::runtime_error(message);
	}
}
void word(std::vector<uint8_t> &data, size_t at, unsigned value) {
	data[at] = uint8_t(value >> 8);
	data[at + 1] = uint8_t(value);
}
void longWord(std::vector<uint8_t> &data, size_t at, unsigned value) {
	word(data, at, value >> 16);
	word(data, at + 2, value);
}
struct Actor {
	unsigned id, flags;
	int x, y;
	std::vector<uint8_t> sequence;
};
std::vector<uint8_t> scene(const std::vector<Actor> &actors, bool linked = false) {
	std::vector<uint8_t> data(4096, 0);
	longWord(data, 0, 0x28008);
	longWord(data, 4, 0x28020);
	word(data, 32, 2);
	data[34] = 2;
	data[35] = uint8_t(actors.size() * 12);
	size_t at = 36;
	for (size_t i = 0; i < actors.size(); ++i) {
		const Actor &a = actors[i];
		data[at] = uint8_t(a.id);
		data[at + 1] = uint8_t(a.flags);
		word(data, at + 2, unsigned(a.x));
		word(data, at + 4, unsigned(a.y));
		longWord(data, at + 6, 0x28080);
		word(data, at + 10, unsigned(512 + i * 128 - (at + 12)));
		for (size_t j = 0; j < a.sequence.size(); ++j)
			data[512 + i * 128 + j] = a.sequence[j];
		at += 12;
	}
	if (linked) {
		data[at++] = 3;
		data[at++] = 2;
		data[at++] = uint8_t(actors[0].id);
		data[at++] = uint8_t(actors[1].id);
	}
	data[at] = 0x80;
	for (unsigned i = 0; i < 128; ++i)
		word(data, 128 + i * 2, 272);
	word(data, 400, 0);
	word(data, 402, 0);
	word(data, 404, 0);
	word(data, 406, 1);
	word(data, 408, 0);
	return data;
}
void addTransfer(std::vector<uint8_t> &data, size_t listEnd) {
	data[listEnd] = 1;
	data[listEnd + 1] = 10;
	longWord(data, listEnd + 2, 0x28400);
	word(data, listEnd + 6, 0);
	word(data, listEnd + 8, 32);
	word(data, listEnd + 10, 0xffff);
	data[listEnd + 12] = 0x80;
	word(data, 1024, 32);
	size_t at = 1026;
	for (unsigned group = 0; group < 4; ++group) {
		data[at++] = 0;
		for (unsigned i = 0; i < 8; ++i)
			data[at++] = 0x11;
	}
	data[at++] = 1;
	data[at] = 0x1f;
}
struct Random : Snatcher::NarrativeRandomSource {
	unsigned calls;
	uint16_t draw;
	Random() : calls(0), draw(0) {}
	bool next(uint16_t &value, std::string &) {
		++calls;
		value = draw;
		return true;
	}
};
void queuedPreparationContracts() {
	using namespace Snatcher;
	std::string error;
	for (unsigned flags : {0u, 128u, 2u}) {
		SceneRuntime runtime;
		SceneLayout layout;
		layout.width = layout.height = 16;
		layout.columns = layout.rows = 64;
		layout.planeEnabled[1] = false;
		check(runtime.configure(layout, error) && runtime.establishFreshPalette(error) && runtime.setTransferChannel(0, error), "queue0F source owners");
		runtime.establishBlankAssets();
		runtime.establishFreshAnimationClock();
		runtime.establishSceneFlags(uint8_t(flags));
		auto data = scene({Actor{1, 3, 0, 0, {0, 0, 0, 100}}});
		addTransfer(data, 48);
		check(runtime.install(9, data, 0, error) && finishTransfers(runtime, error) && !runtime.palettePosted(), "actual dependent packet resets palette-posted owner");
		auto colors = runtime.computedPaletteColors();
		colors[16] = 0xeee;
		check(runtime.setPalette(colors, 0, error) && runtime.fillPlaneCells(0, 0, 0, 64, 64, 1, error), "nonblank colors and names before preparation");
		SceneGraphicsTask task;
		task.flags = 1;
		GraphicsTransfer copy;
		copy.destination = 32;
		copy.decoded.assign(32, 0x22);
		task.transfers.push_back(copy);
		task.stagingOffsets.push_back(0);
		task.copyLengths.push_back(32);
		task.stagingSources.push_back(copy.decoded);
		check(runtime.queueGraphicsTasks({task}, error), "unconsumed queue survives only palette-only retry");
		SceneResourcePreparation job;
		bool ready = true;
		check(runtime.advanceResourcePreparation(job, ready, error) && !ready, "initial queue0F visit cannot acknowledge itself");
		if (!(flags & 0x7f)) {
			check(job.stage == SceneResourcePreparation::kPrepare && runtime.palettePosted() && !runtime.blankingPending() && runtime.actor(1)->active && runtime.pendingGraphicsTasks() == 1, "F560 retry preserves actors, patterns and queue ownership");
			check(runtime.computedPaletteColors()[16] == 0, "palette-only retry executes the qualified color clear");
			bool admitted = false;
			check(runtime.advanceCoordinatorClock(error, &admitted) && admitted, "palette prepass does not invent a coordinator hold");
			check(runtime.advanceResourcePreparation(job, ready, error) && !ready, "next accepted queue visit issues replacement");
		}
		check(job.stage == SceneResourcePreparation::kWaitForReplacement && !runtime.actor(1)->active && !runtime.pendingGraphicsTasks(), "F5E8 owns retirement and queued-program cancellation");
		SceneImage image;
		check(runtime.render(kSceneRGB888, image, error) && image.indexed[0] == 1, "replacement retains names at the call");
		if (!(flags & 2)) {
			bool admitted = true;
			check(runtime.blankingPending() && runtime.advanceCoordinatorClock(error, &admitted) && !admitted, "new blank request suppresses the current coordinator");
			check(runtime.advanceResourcePreparation(job, ready, error) && !ready, "unpublished request cannot be acknowledged");
			check(runtime.commitTransfers(error) && runtime.advanceResourcePreparation(job, ready, error) && !ready, "posted request still owns completion");
			check(runtime.commitTransfers(error), "Sub posts the name-blank request");
			check(runtime.beginFrame(false, error) && runtime.render(kSceneRGB888, image, error) && image.indexed[0] == 0, "Main actually clears the first name allocation");
			check(runtime.advanceResourcePreparation(job, ready, error) && !ready, "Main publication does not substitute for Sub acknowledgement");
			check(runtime.commitTransfers(error), "Sub acknowledges published clear");
		} else
			check(!runtime.blankingPending(), "bit1 suppresses blanking but retains queue acknowledgement");
		check(runtime.advanceResourcePreparation(job, ready, error) && ready && job.stage == SceneResourcePreparation::kPrepared, "next accepted queue visit acknowledges replacement");
		check(runtime.advanceResourcePreparation(job, ready, error) && ready && !runtime.blankingPending(), "completed preparation cannot issue replacement again during a load retry");
		// Queue20 calls F7F0 directly; D6F6's transfer gate is not inside it.
		auto restoredData = scene({Actor{1, 0, 0, 0, {0x86, 0, 0, 1, 0, 0, 0, 100}}});
		addTransfer(restoredData, 48);
		check(runtime.install(9, restoredData, 0, error) && runtime.transferBusy(), "bookmark queue20 installs real pending graphics");
		std::array<uint8_t, 64> summary;
		summary.fill(0);
		summary[1] = uint8_t(128 | 12 | 16 | 32);
		const uint16_t remaining = runtime.animation(1)->remaining;
		check(runtime.updateObjects(false, error) && runtime.animation(1)->remaining == remaining, "ordinary actor worker still respects dependent graphics hold");
		check(runtime.queueAbsolutePlanePosition(0, 17, -9, error), "pending scroll belongs to later ordinary worker");
		const auto scrollBefore = runtime.scroll();
		auto invalid = summary;
		invalid[63] = 1;
		check(!runtime.initializeBookmarkedActors(invalid, error) && runtime.animation(1)->remaining == remaining, "invalid compact summary cannot execute the direct actor visit");
		const auto clock = runtime.animationClock();
		check(runtime.initializeBookmarkedActors(summary, error) && runtime.transferBusy() && runtime.actor(1)->flags == 0 && runtime.actor(1)->phase == 12 && runtime.actor(1)->completionFlags == 1 && runtime.animation(1)->recordIndex == 1 && runtime.animation(1)->remaining == 100 && runtime.animation(1)->x16 == 65536, "direct queue20 actor visit bypasses transfer gate then restores compact controls");
		check(runtime.animationClock().sourceTicks == clock.sourceTicks && runtime.scroll().positions[0].x16 == scrollBefore.positions[0].x16 && runtime.scroll().pending[0].x16 == scrollBefore.pending[0].x16, "direct actor visit advances neither coordinator nor queued scroll");
		std::array<uint8_t, 64> restored;
		runtime.captureActorBookmark(restored);
		check(restored[1] == summary[1], "queue20 compact summary includes catchup ownership");
		check(runtime.updateObjects(false, error) && runtime.scroll().positions[0].x16 == 17 * 65536 && runtime.animation(1)->remaining == 100, "later ordinary worker owns one scroll update while actors stay held");
		check(finishTransfers(runtime, error) && runtime.actor(1)->phase == 12, "Main copy completion does not overwrite restored actor controls");
		auto withoutCopies = scene({Actor{1, 0, 0, 0, {0x86, 0, 0, 1, 0, 0, 0, 100}}});
		check(runtime.install(9, withoutCopies, 0, error) && !runtime.transferBusy() && runtime.initializeBookmarkedActors(summary, error) && runtime.animation(1)->remaining == 100 && runtime.animation(1)->x16 == 65536, "queue20 actor visit also runs without a dependent transfer");
		check(runtime.updateObjects(false, error) && runtime.animation(1)->remaining == 99 && runtime.animation(1)->x16 == 2 * 65536, "unheld ordinary caller owns its separate subsequent actor visit");
	}
}
void coordinatorAdmissionContracts() {
	using namespace Snatcher;
	std::string error;
	SceneRuntime runtime;
	bool admitted = true;
	check(!runtime.advanceCoordinatorClock(error, &admitted) && !admitted, "unknown coordinator clock cannot produce a stale admitted result");
	SceneLayout layout;
	layout.width = layout.height = 16;
	layout.columns = layout.rows = 64;
	check(runtime.configure(layout, error) && runtime.establishFreshPalette(error) && runtime.setTransferChannel(0, error), "coordinator graphics ownership setup");
	runtime.establishFreshAnimationClock();
	runtime.establishSceneFlags(0);
	runtime.setAnimationClock(65534);
	auto data = scene({Actor{1, 3, 0, 0, {0, 0, 0, 1}}});
	addTransfer(data, 48);
	check(runtime.install(9, data, 0, error) && runtime.transferBusy(), "coordinator fixture has a real dependent transfer");
	check(runtime.advanceCoordinatorClock(error, &admitted) && !admitted && runtime.animationClock().sourceTicks == 65534, "dependent transfer prevents coordinator admission");
	check(runtime.commitTransfers(error) && runtime.transferBusy(), "completed copy still owns its Main publication boundary");
	check(runtime.advanceCoordinatorClock(error, &admitted) && !admitted && runtime.animationClock().sourceTicks == 65534, "posted copy does not release coordinator early");
	check(finishTransfers(runtime, error) && runtime.advanceCoordinatorClock(error, &admitted) && admitted && runtime.animationClock().sourceTicks == 65535, "actual completed publication releases exactly one coordinator visit");
	check(runtime.prepareResourceChange(error) && runtime.resourceChangePending(), "source resource blanking handshake owns a separate gate");
	check(runtime.advanceCoordinatorClock(error, &admitted) && !admitted && runtime.animationClock().sourceTicks == 65535, "blanking handshake also holds the coordinator clock");
	data = scene({Actor{1, 3, 0, 0, {0, 0, 0, 1}}});
	check(runtime.install(9, data, 0, error) && !runtime.resourceChangePending(), "new presentation settles the blanking handshake");
	check(runtime.advanceCoordinatorClock(error, &admitted) && admitted && runtime.animationClock().sourceTicks == 0, "admitted visit wraps the source word after both gates clear");
}
} // namespace
void resourceBlankingContracts() {
	using namespace Snatcher;
	std::string e;
	SceneRuntime s;
	SceneLayout layout;
	layout.width = layout.height = 16;
	layout.columns = layout.rows = 64;
	layout.planeEnabled[1] = false;
	std::vector<uint16_t> colors(128, 0);
	colors[1] = 0xeee;
	check(s.configure(layout, e) && s.establishSceneReset(kSceneSquareLayout, e) && s.establishFreshPalette(e) && s.setPalette(colors, 0, e) && s.setTransferChannel(0, e), "resource blanking source owners");
	auto data = scene({Actor{1, 3, 0, 0, {0, 0, 0, 100}}});
	check(s.install(9, data, 0, e), "resource blanking actual packet");
	GraphicsTransfer pattern;
	pattern.destination = 0x1000;
	pattern.decoded.assign(32, 0x11);
	check(s.applyTransfer(pattern, e), "preexisting retained pattern");
	GraphicsTransfer names;
	names.decoded.resize(8192);
	for (unsigned i = 0; i < 4096; ++i) {
		names.decoded[i * 2] = 0;
		names.decoded[i * 2 + 1] = 128;
	}
	names.destination = 0xc000;
	check(s.applyTransfer(names, e), "primary full name allocation");
	names.destination = 0xe000;
	check(s.applyTransfer(names, e), "secondary full name allocation");
	SceneImage image;
	check(s.render(kSceneRGB888, image, e) && image.indexed[0] == 1, "original mapped pattern actually renders");
	s.establishSceneFlags(2);
	check(s.prepareResourceChange(e) && !s.resourceChangePending() && s.render(kSceneRGB888, image, e) && image.indexed[0] == 1, "source bit1 preserves actual name pixels");
	s.establishSceneFlags(0);
	check(s.prepareResourceChange(e) && s.resourceChangePending() && s.render(kSceneRGB888, image, e) && image.indexed[0] == 0, "ordinary resource blanking removes stale top map pixels");
	layout.sourceY[0] = 256;
	check(s.configure(layout, e) && s.render(kSceneRGB888, image, e) && image.indexed[0] == 1, "second4KB name tail and low pattern data survive");
	layout.planeEnabled[0] = false;
	layout.planeEnabled[1] = true;
	layout.sourceY[0] = 0;
	layout.sourceY[1] = 256;
	check(s.configure(layout, e) && s.render(kSceneRGB888, image, e) && image.indexed[0] == 1, "other map tail survives independently");
	layout.sourceY[1] = 0;
	check(s.configure(layout, e) && s.render(kSceneRGB888, image, e) && image.indexed[0] == 0, "both original source map allocations were blanked");
}
void actorAdapterContracts() {
	using namespace Snatcher;
	std::string e;
	SceneRuntime s;
	auto data = scene({Actor{21, 0, 11, 22, {1, 0, 0, 3, 0x80, 0, 0, 0}}, Actor{26, 0, 33, 44, {2, 0, 0, 7, 0x80, 0, 0, 0}}});
	check(s.install(9, data, 0, e), "adapter real resource installation");
	SceneActorView a, b;
	check(s.inspectActor(21, a, e) && a.owned && a.record == 0xffff && a.remaining == 0 && a.markersKnown && a.markers[0] == 1, "adapter source initial record/marker owner");
	SceneActorPatch p;
	p.fields = SceneActorPatch::kActive | SceneActorPatch::kFlags | SceneActorPatch::kRecord | SceneActorPatch::kRemaining;
	p.active = false;
	p.flags = 3;
	p.record = 0xffff;
	p.remaining = 0xffff;
	check(s.patchActor(48, p, e) && s.inspectActor(48, a, e) && !a.owned && !a.active && a.flags == 3, "inactive unowned cleanup retains semantic control without invented assets");
	p.active = true;
	check(!s.patchActor(48, p, e), "cannot activate missing graphics owner");
	check(s.copyActorTemplate(21, 26, e) && s.inspectActor(21, a, e) && a.markers[0] == 2 && a.x == 11 && a.y == 22 && a.record == 0xffff, "template source replacement preserves position/cursor");
	p.fields = SceneActorPatch::kRecord | SceneActorPatch::kRemaining | SceneActorPatch::kX;
	p.record = 0xffff;
	p.remaining = 1;
	p.x = -32768;
	check(s.patchActor(21, p, e) && s.inspectActor(21, a, e) && a.x == -32768, "source wrapping record and signed coordinate patch");
	check(s.updateObjects(false, e) && s.inspectActor(21, a, e) && a.record == 0 && a.remaining == 7, "FFFF record advances through original sixteen-bit wrap");
	SceneActorView before = a;
	p.fields = SceneActorPatch::kRecord;
	p.record = 0xfffe;
	check(!s.patchActor(21, p, e) && s.inspectActor(21, b, e) && b.record == before.record, "invalid record mutation transactional");
}
void clearedActorContracts() {
	using namespace Snatcher;
	std::string error;
	SceneRuntime sceneRuntime;
	SceneActorView view;
	check(sceneRuntime.inspectActor(36, view, error) && !view.owned && !view.cleared && !view.phaseKnown, "virgin missing actor is not a known source clear");
	auto bytes = scene({Actor{36, 0, 20, 30, {0x80, 0, 0, 0, 0x97, 0, 0, 0}}});
	check(sceneRuntime.install(23, bytes, 0, error), "actual terminal actor asset owner");
	SceneActorPatch phase;
	phase.fields = SceneActorPatch::kPhase;
	phase.phase = 0x17;
	check(sceneRuntime.patchActor(36, phase, error) && sceneRuntime.inspectActor(36, view, error) && view.owned && view.phaseKnown && view.phase == 0x17 && view.markersKnown, "typed scene phase is the actual actor byte before terminal");
	check(sceneRuntime.updateObjects(false, error) && sceneRuntime.inspectActor(36, view, error) && !view.owned && !view.active && !view.markersKnown && view.cleared && view.phaseKnown && view.phase == 0 && view.record == 0 && view.remaining == 0, "actual80 full clear deletes assets and publishes known cleared phase/record");
	check(sceneRuntime.inspectActor(35, view, error) && !view.cleared && !view.phaseKnown, "clearing one source actor cannot qualify an unknown sibling");
	check(sceneRuntime.install(23, bytes, 0, error) && sceneRuntime.inspectActor(36, view, error) && view.owned && !view.cleared, "real source initialization replaces cleared provenance");
	check(sceneRuntime.updateObjects(false, error), "reinitialized terminal executes its actual clear before replacement");
	auto templateBytes = scene({Actor{26, 0, 33, 44, {2, 0, 0, 7, 0x80, 0, 0, 0}}});
	check(sceneRuntime.install(23, templateBytes, 0, error), "actual replacement template asset owner");
	check(!sceneRuntime.copyActorTemplate(35, 26, error), "template copy cannot invent a never-established destination");
	check(sceneRuntime.copyActorTemplate(36, 26, error) && sceneRuntime.inspectActor(36, view, error) && view.owned && !view.cleared && view.markersKnown && view.markers[0] == 2 && view.record == 0 && view.x == 0 && view.y == 0, "real template copy rebinds a source-cleared slot while preserving its actual zeroed destination fields");
	SceneActorPatch live;
	live.fields = SceneActorPatch::kActive | SceneActorPatch::kRecord | SceneActorPatch::kRemaining;
	live.active = true;
	live.record = 0xffff;
	live.remaining = 0;
	check(sceneRuntime.patchActor(36, live, error) && sceneRuntime.updateObjects(false, error) && sceneRuntime.inspectActor(36, view, error) && view.active && view.record == 0 && view.remaining == 7, "source activation uses the newly rebound template without retaining deleted animation");
}
void pcmOverlayContracts() {
	using namespace Snatcher;
	std::string error;
	SceneRuntime runtime;
	SceneLayout layout;
	layout.width = layout.height = 16;
	layout.columns = layout.rows = 32;
	layout.planeEnabled[0] = layout.planeEnabled[1] = false;
	std::vector<uint8_t> data(4096, 0);
	longWord(data, 0, 0x28008);
	longWord(data, 4, 0x28020);
	word(data, 32, 4);
	word(data, 34, 20);
	data[36] = data[52] = 2;
	data[37] = data[53] = 12;
	data[38] = 31;
	data[39] = 1;
	longWord(data, 44, 0x28080);
	word(data, 48, 512 - 50);
	data[50] = 0x80;
	data[54] = 8;
	longWord(data, 60, 0x28080);
	word(data, 64, 600 - 66);
	data[66] = 0x80;
	data[512] = 0;
	data[515] = 1;
	data[516] = 0x98;
	data[520] = 1;
	data[523] = 255;
	data[524] = 0x81;
	data[525] = 2;
	data[600] = 0xa9;
	data[604] = 0x97;
	data[607] = 24;
	data[608] = 0x94;
	data[609] = 31;
	data[612] = 0x80;
	check(runtime.configure(layout, error) && runtime.establishSceneReset(kSceneTallLayout, error) && runtime.setPalette(std::vector<uint16_t>(128, 0), 0, error) && runtime.setTransferChannel(2, error) && runtime.install(22, data, 0, error), "owned primary presentation with authored paused director");
	runtime.setSoundContext(false, 0);
	check(runtime.installOverlay(22, data, 1, error), "same-resource authored PCM-linked actor overlay");
	uint16_t resource;
	unsigned sceneIndex;
	check(runtime.resourceIdentity(resource, sceneIndex) && resource == 22 && sceneIndex == 0 && runtime.assets().actors.size() == 1, "overlay preserves primary resource/scene/cache identity");
	check(runtime.updateObjects(false, error) && (runtime.actor(31)->flags & 1) && runtime.animation(8)->recordIndex == 0, "cue cannot advance before actual stream-start bit");
	runtime.setSoundContext(false, 2);
	check(runtime.updateObjects(false, error) && runtime.animation(8)->recordIndex == 1 && runtime.animation(8)->remaining == 24 && (runtime.actor(31)->flags & 1), "actual start signal enters authored24-update hidden delay");
	for (unsigned i = 0; i < 23; ++i)
		check(runtime.updateObjects(false, error) && (runtime.actor(31)->flags & 1), "source cue holds director until its own real countdown");
	SceneActorView cue;
	check(runtime.updateObjects(false, error) && runtime.inspectActor(8, cue, error) && cue.cleared && !cue.owned && !(runtime.actor(31)->flags & 1) && runtime.actor(31)->active, "source94 activates director and actual80 clears cue owner");
	check(runtime.updateObjects(false, error) && (runtime.actor(31)->completionFlags & 2) && runtime.actorAction(31, 3, error) == kActorActionApplied, "real director98 releases the actual scene waiter without forced completion");
	auto changed = data;
	changed[700] ^= 1;
	check(!runtime.installOverlay(22, changed, 1, error), "same-ID modified overlay bytes reject source identity mismatch");
	check(!runtime.installOverlay(23, data, 1, error) && runtime.resourceIdentity(resource, sceneIndex) && resource == 22 && sceneIndex == 0, "foreign-resource overlay rejects transactionally");
	SceneRuntime transferred;
	addTransfer(data, 66);
	check(transferred.configure(layout, error) && transferred.establishSceneReset(kSceneTallLayout, error) && transferred.setPalette(std::vector<uint16_t>(128, 0), 0, error) && transferred.setTransferChannel(0, error) && transferred.install(22, data, 0, error), "adjacent overlay transfer fixture has actual primary ownership");
	check(transferred.installOverlay(22, data, 1, error) && transferred.transferBusy(), "PCM overlay leaves actual graphics publication pending");
	check(!transferred.installOverlay(22, data, 1, error) && transferred.transferBusy(), "next overlay cannot pass an unpublished graphics owner");
	check(finishTransfers(transferred, error) && !transferred.transferBusy() && transferred.installOverlay(22, data, 1, error) && transferred.transferBusy(), "next authored request admits only after real transfer commit");
}
void pcmPrerollContracts() {
	using namespace Snatcher;
	SceneRuntime runtime;
	std::string error;
	runtime.establishFreshAnimationClock();
	runtime.setSoundContext(false, 0);
	const auto bytes = scene({Actor{8, 0, 56, 24, {5, 0, 0, 12, 0xac, 0, 0, 0, 0xa9, 0, 0, 0, 8, 0, 0, 40}}});
	check(runtime.install(0, bytes, 0, error), "actual scene installs PCM visual lead-in");
	const auto actors = runtime.assets().actors;
	check(!runtime.pcmVisualStartReady(actors), "new visual cannot admit sound before its first actor update");
	for (unsigned i = 0; i < 12; ++i)
		check(runtime.tick(false, error) && !runtime.pcmVisualStartReady(actors), "source initial pose is retained before stream-start");
	check(runtime.tick(false, error) && runtime.pcmVisualStartReady(actors) && runtime.animation(8)->recordIndex == 2, "scene A9 wait admits sound without an invented timer");
	runtime.setSoundContext(false, 2);
	check(runtime.tick(false, error) && runtime.animation(8)->recordIndex == 3, "real stream-start activity releases the visual wait");
	// The paired portrait must be restored before caption teardown. This models
	// the authored 12-update pre-roll, 150-update sneeze and ~152-update audio.
	const auto paired = scene({Actor{8, 0, 120, 80, {5, 0, 0, 12, 0xac, 0, 0, 0, 0xa9, 0, 0, 0, 0x96, 18, 0, 0, 8, 0, 0, 40, 0, 0, 0, 6, 8, 0, 0, 32, 0, 0, 0, 6, 8, 0, 0, 26, 9, 0, 0, 40, 0x94, 18, 0, 0, 0x93, 0, 0, 0, 5, 0, 0, 12}}, Actor{18, 0, 56, 24, {0, 0, 0, 240, 0x81, 0, 0, 0}}});
	SceneRuntime early;
	early.establishFreshAnimationClock();
	early.setSoundContext(false, 2);
	check(early.install(0, paired, 0, error), "early audio reference scene");
	for (unsigned i = 0; i < 152; ++i)
		check(early.tick(false, error), "early-audio reference update");
	early.deactivateCaptionActors();
	check(!early.actor(8)->active && (early.actor(18)->flags & 2), "audio leading the visual reproduces orphaned hidden portrait at caption cleanup");
	SceneRuntime aligned;
	aligned.establishFreshAnimationClock();
	aligned.setSoundContext(false, 0);
	check(aligned.install(0, paired, 0, error), "aligned stream scene");
	const auto alignedActors = aligned.assets().actors;
	for (unsigned i = 0; i < 13; ++i)
		check(aligned.tick(false, error), "actual lead-in advances without playing audio");
	check(aligned.pcmVisualStartReady(alignedActors), "paired scene reaches actual stream-start boundary");
	aligned.setSoundContext(false, 2);
	for (unsigned i = 0; i < 152; ++i)
		check(aligned.tick(false, error), "aligned audio visual update");
	aligned.deactivateCaptionActors();
	check(!aligned.actor(8)->active && !(aligned.actor(18)->flags & 2), "caption cleanup after aligned audio retains the restored portrait");
}
void captionRoleContracts() {
	using namespace Snatcher;
	SceneRuntime runtime;
	std::string error;
	std::vector<uint8_t> bytes(4096, 0);
	longWord(bytes, 0, 0x28008);
	longWord(bytes, 4, 0x28020);
	word(bytes, 32, 2);
	bytes[34] = 2;
	bytes[35] = 144;
	for (unsigned i = 4; i <= 15; ++i) {
		unsigned at = 36 + (i - 4) * 12, sequence = 1024 + (i - 4) * 128;
		bytes[at] = uint8_t(i);
		bytes[at + 1] = 1;
		word(bytes, at + 2, 10 * i);
		word(bytes, at + 4, 2 * i);
		longWord(bytes, at + 6, 0x28200);
		word(bytes, at + 10, sequence - (at + 12));
		bytes[sequence + 3] = 100;
	}
	bytes[180] = 0x80;
	check(runtime.install(22, bytes, 0, error), "actual initialized caption and neighboring actor roles");
	SceneActorPatch patch;
	patch.fields = SceneActorPatch::kPhase;
	patch.phase = 0x17;
	for (unsigned i = 4; i <= 15; ++i)
		check(runtime.patchActor(i, patch, error), "caption fixture retains explicit source actor phase");
	check(runtime.reserveActor(6, true, error), "caption active word includes actual high-byte reserved ownership");
	std::vector<SceneActorView> before(16);
	for (unsigned i = 4; i <= 15; ++i)
		check(runtime.inspectActor(i, before[i], error), "source role metadata before semantic cleanup");
	runtime.deactivateCaptionActors();
	for (unsigned i = 5; i < 15; ++i) {
		SceneActorView view;
		check(runtime.inspectActor(i, view, error) && view.owned && !view.cleared && !view.active && !runtime.actor(i)->reserved && view.phaseKnown && view.phase == before[i].phase && view.flags == before[i].flags && view.record == before[i].record && view.remaining == before[i].remaining && view.resource == before[i].resource && view.sequence == before[i].sequence && view.x == before[i].x && view.y == before[i].y, "caption cleanup clears actual firstword without deleting or resetting source fields");
	}
	check(runtime.actor(4)->active && runtime.actor(15)->active, "caption role loop excludes adjacent arbitrary actor owners");
	check(runtime.install(22, bytes, 0, error) && runtime.actor(6)->active && !runtime.actor(6)->reserved, "real subsequent initializer can reuse source-cleared caption active word");
}
void displayedPublisherContracts() {
	using namespace Snatcher;
	std::string error;
	SceneRuntime runtime;
	SceneLayout tall;
	tall.width = 256;
	tall.height = 224;
	tall.columns = 32;
	tall.rows = 64;
	tall.planeEnabled[0] = tall.planeEnabled[1] = false;
	std::vector<uint8_t> main(0x15b0, 0);
	word(main, 0x15a2, 0x9010);
	word(main, 0x15a4, 0x9001);
	word(main, 0x15a8, 0x8238);
	word(main, 0x15aa, 0x8406);
	word(main, 0x158c, 0x8c00);
	std::vector<uint16_t> colors(128, 0x222);
	for (unsigned i = 80; i < 128; ++i)
		colors[i] = 0x444;
	check(runtime.configure(tall, error) && runtime.establishSceneReset(kSceneTallLayout, error) && runtime.setPalette(colors, 0, error), "actual displayed64 owner established independently of source128");
	runtime.establishBlankAssets();
	runtime.establishFreshModuleDialogueContext();
	check(runtime.requestVisualCommand(0x1c, error) && runtime.beginFrame(false, error) && !runtime.visualControllerBusy(), "source1C starts actual palette and vertical publication");
	check(runtime.displayedPaletteColors()[16] == 0x222 && runtime.phoneFramePublication().tag == 0, "new1C accepted after prior physical publication without invented sameframe palette IRQ");
	check(runtime.beginFrame(false, error), "next real1C frame publishes actual phone IRQ family");
	check(runtime.displayedPaletteColors()[15] == 0x222 && runtime.displayedPaletteColors()[16] == 0x444 && runtime.displayedPaletteColors()[63] == 0x444, "lower48 publication retains first16 displayed text colors");
	SceneImage first, again;
	check(runtime.render(kSceneRGB888, first, error) && runtime.render(kSceneRGB888, again, error) && first.rgb == again.rgb && runtime.displayedPaletteColors()[16] == 0x444, "render queries do not advance or erase retained displayed history");
	check(runtime.requestVisualCommand(0xfe, error) && runtime.beginFrame(false, error) && runtime.displayedPaletteColors()[16] == 0x444, "phone cleanup does not fabricate primary dirty or palette restoration");
	check(runtime.requestPalettePublication(255, error) && runtime.beginFrame(false, error) && runtime.displayedPaletteColors()[16] == 0x222, "actual FF primary publication replaces retained lower colors");
	check(runtime.requestVisualCommand(0x1d, error), "source1D transition accepts owned palette history");
	for (unsigned i = 0; i < 9; ++i)
		check(runtime.beginFrame(false, error), "source1D close has bounded authored8pixel phases");
	uint8_t visual;
	check(runtime.visualCommand(visual) && visual == 0 && !runtime.visualControllerBusy() && runtime.displayedPaletteColors()[16] == 0x444, "source1D full geometry cleanup retains actual palette latch");
	check(!runtime.requestGameLayout(1, error) && runtime.presentationLayout().columns == 32, "unknown layout presets reject before changing native layout");
	check(runtime.loadGameLayoutPresets(main.data(), main.size(), error) && runtime.requestGameLayout(1, error) && runtime.beginFrame(true, error) && runtime.presentationLayout().rows == 64, "controller8 source request survives pause before Main publication");
	check(runtime.beginFrame(false, error) && runtime.presentationLayout().columns == 64 && runtime.presentationLayout().rows == 32 && runtime.displayedPaletteKnown() && runtime.displayedPaletteColors() == std::vector<uint16_t>(64, 0) && runtime.computedPaletteColors() == colors, "wide controller reset clears displayed output but preserves computed source palette");
	check(runtime.requestGameLayout(0xff, error) && runtime.requestGameLayout(0, error) && runtime.beginFrame(false, error) && runtime.presentationLayout().columns == 32 && runtime.presentationLayout().rows == 64, "zero emits no layout request and does not cancel pending tall request");
	check(runtime.setAlternatePalette(true, std::vector<uint16_t>(64, 0x666), error) && runtime.beginFrame(false, error) && runtime.displayedPaletteColors()[0] == 0x666, "actual alternate palette owner publishes source colors");
	check(runtime.setAlternatePalette(false, {}, error) && runtime.beginFrame(false, error) && runtime.displayedPaletteColors()[0] == 0x222, "alternate owner release posts real primary dirty");
}
void applicationResetContracts() {
	using namespace Snatcher;
	std::string error;
	SceneRuntime runtime;
	SceneLayout layout;
	layout.width = layout.height = 16;
	layout.columns = layout.rows = 64;
	layout.planeEnabled[1] = false;
	std::vector<uint16_t> colors(128, 0x222);
	colors[1] = 0xeee;
	auto data = scene({Actor{0, 0, 11, 22, {0, 0, 0, 100}}, Actor{2, 0, 33, 44, {0x9b, 2, 0, 0, 0, 0, 0, 100}}, Actor{63, 3, 55, 66, {0, 0, 0, 100}}});
	check(runtime.configure(layout, error) && runtime.establishSceneReset(kSceneSquareLayout, error) && runtime.establishFreshPalette(error) && runtime.setPalette(colors, 0, error) && runtime.setTransferChannel(0, error) && runtime.install(9, data, 0, error), "application reset actual actor0, persistent and reserved source slots");
	check(runtime.updateObjects(false, error) && runtime.reserveActor(63, true, error) && (runtime.actor(2)->completionFlags & 1), "source9B establishes persistent actor before application reset");
	runtime.establishBlankAssets();
	GraphicsTransfer pattern;
	pattern.destination = 0x1000;
	pattern.decoded.assign(32, 0x11);
	GraphicsTransfer names;
	names.destination = 0xe000;
	names.decoded.resize(8192);
	for (unsigned i = 0; i < 4096; ++i)
		word(names.decoded, i * 2, 128);
	check(runtime.applyTransfer(pattern, error) && runtime.applyTransfer(names, error), "application reset retained pattern and name cache owners");
	check(runtime.queueAbsolutePlanePosition(0, 17, -9, error), "application reset retains queued scroll ownership");
	std::vector<uint8_t> environment(0xf322 - 0xd400, 0);
	word(environment, 0xeede - 0xd400, 0xfff0);
	word(environment, 0xeee0 - 0xd400, 0x1e);
	word(environment, 0xeee2 - 0xd400, 0x1e);
	for (unsigned i = 3; i <= 9; ++i)
		word(environment, 0xeede - 0xd400 + i * 2, 0x1fc);
	SceneRuntime ordinary = runtime;
	ordinary.establishSceneFlags(2);
	check(ordinary.prepareResourceChange(error) && ordinary.actor(0)->active && ordinary.actor(2)->active && !ordinary.actor(63)->active, "ordinary preparation retains actor0 and source persistent actor");
	SceneImage before, after;
	check(runtime.render(kSceneRGB888, before, error), "application reset retained asset raster has established owners");
	check(before.indexed[0] == 1, "retained source name and pattern render before application reset");
	const ScrollSnapshot scroll = runtime.scroll();
	check(runtime.loadEnvironmentTables(environment.data(), environment.size(), error) && runtime.setEnvironmentMode(1, error), "application reset established environmental mode remains separate");
	check(runtime.resetApplicationPresentation(error) && runtime.computedPaletteColors() == colors, "posted F560 early return preserves computed palette");
	for (unsigned i = 0; i < 64; ++i) {
		SceneActorView view;
		check(runtime.inspectActor(i, view, error) && view.cleared && view.phaseKnown && !view.owned && !view.active && !runtime.actor(i)->reserved && view.phase == 0 && view.flags == 0 && view.completionFlags == 0 && view.record == 0 && view.remaining == 0 && !runtime.animation(i), "EEB6 publishes all64 known zeroed records including0 and persistent/reserved slots");
	}
	check(runtime.scroll().pending[0].x16 == scroll.pending[0].x16 && runtime.scroll().pending[0].y16 == scroll.pending[0].y16 && runtime.scroll().nextMode == scroll.nextMode && runtime.environmentMode() == 1, "application reset preserves pending scroll and environmental owner");
	check(runtime.setEnvironmentMode(0, error) && runtime.render(kSceneRGB888, after, error) && before.indexed == after.indexed, "application reset retains decoded patterns and names rather than resource blanking");
	// A genuine family1 transfer clears the posted flag; no test-only owner setter.
	SceneRuntime unposted;
	addTransfer(data, 72);
	check(unposted.configure(layout, error) && unposted.establishSceneReset(kSceneSquareLayout, error) && unposted.establishFreshPalette(error) && unposted.setPalette(colors, 0, error) && unposted.setTransferChannel(0, error) && unposted.install(9, data, 0, error) && finishTransfers(unposted, error), "source transfer creates known nonposted palette state");
	check(unposted.resetApplicationPresentation(error), "nonposted application palette reset accepts established policy");
	for (unsigned i = 0; i < 128; ++i)
		check(unposted.computedPaletteColors()[i] == ((i >= 16 && i < 64) || i >= 80 ? 0 : colors[i]), "F560 preserves both first16 palettes and clears exactly source suffixes");
	SceneRuntime fresh;
	auto freshData = data;
	freshData[512] = 0xae;
	freshData[513] = freshData[514] = freshData[515] = 0;
	freshData[516] = 0;
	freshData[517] = freshData[518] = 0;
	freshData[519] = 100;
	check(fresh.configure(layout, error) && fresh.establishFreshPalette(error) && fresh.setPalette(colors, 0, error) && fresh.setTransferChannel(0, error) && fresh.install(9, freshData, 0, error) && finishTransfers(fresh, error) && fresh.updateObjects(false, error) && fresh.resetApplicationPresentation(error), "actual AE producer requests complete primary palette reset");
	for (unsigned i = 0; i < 128; ++i)
		check(fresh.computedPaletteColors()[i] == (i < 64 || i >= 80 ? 0 : colors[i]), "AE policy clears primary first16 while retaining secondary first16");
	SceneRuntime unknown;
	check(unknown.install(9, scene({Actor{0, 0, 11, 22, {0, 0, 0, 100}}}), 0, error), "unknown palette fixture has actual actor owner");
	SceneActorView original, unchanged;
	check(unknown.inspectActor(0, original, error) && !unknown.resetApplicationPresentation(error) && error.find("publication owner") != std::string::npos && unknown.inspectActor(0, unchanged, error) && unchanged.owned && unchanged.active && unchanged.x == original.x && unchanged.record == original.record, "unknown inherited publication rejects before clearing actors");
	SceneRuntime postedUnknownPolicy;
	check(postedUnknownPolicy.setPalette(colors, 0, error) && postedUnknownPolicy.install(9, scene({Actor{0, 0, 11, 22, {0xa4, 0, 0, 0, 0, 0, 0, 100}}}), 0, error) && postedUnknownPolicy.updateObjects(false, error) && postedUnknownPolicy.resetApplicationPresentation(error) && postedUnknownPolicy.computedPaletteColors() == colors && !postedUnknownPolicy.actor(0)->active, "actual A4 posted producer permits F560 early return without inventing an unused inherited palette policy");
	SceneRuntime unknownPolicy;
	check(unknownPolicy.setPalette(colors, 0, error) && unknownPolicy.setTransferChannel(0, error) && unknownPolicy.install(9, data, 0, error) && finishTransfers(unknownPolicy, error) && !unknownPolicy.resetApplicationPresentation(error) && error.find("policy") != std::string::npos && unknownPolicy.actor(0)->active && unknownPolicy.computedPaletteColors() == colors, "known nonposted flag cannot invent inherited reset policy and rejects transactionally");
}
void applicationFadeContracts() {
	using namespace Snatcher;
	std::string error;
	SceneRuntime runtime;
	SceneLayout layout;
	layout.width = layout.height = 16;
	layout.columns = layout.rows = 32;
	layout.planeEnabled[0] = layout.planeEnabled[1] = false;
	std::vector<uint16_t> colors(128, 0);
	colors[1] = 14;
	check(runtime.configure(layout, error) && runtime.setPalette(colors, 0, error), "application fade original color owner");
	runtime.establishBlankAssets();
	auto data = scene({Actor{1, 0, 0, 0, {0, 0, 0, 100}}, Actor{2, 2, 0, 0, {0, 0, 0, 100}}});
	GraphicsTransfer tile;
	tile.destination = 32;
	tile.decoded.assign(32, 0x11);
	check(runtime.install(31, data, 0, error) && runtime.applyTransfer(tile, error), "application fade real visible and hidden actors");
	PaletteEffect cycling;
	cycling.type = 6;
	cycling.byteOffset = 2;
	cycling.countMinusOne = 0;
	cycling.frames = {{14}};
	check(runtime.queuePaletteEffect(cycling, error), "previous palette job");
	PaletteEffect fade;
	fade.type = 3;
	fade.delay = 5;
	fade.countMinusOne = 63;
	check(runtime.beginApplicationFade(fade, error) && runtime.actor(1)->flags == 1 && runtime.actor(2)->flags == 3, "application pause preserves the independent render flag");
	SceneImage image;
	check(runtime.render(kSceneRGB888, image, error) && image.rgb[0] == 238, "source fade setup retains visible actors and palette until actual worker update");
	check(runtime.tick(true, error) && runtime.computedPaletteColors()[1] == 14, "paused fade does not invent a worker update");
	for (unsigned frame = 0; frame < 48; ++frame)
		check(runtime.tick(false, error), "source application fade worker");
	check(runtime.computedPaletteColors()[1] == 0 && runtime.render(kSceneRGB888, image, error) && image.rgb[0] == 0 && runtime.animation(1)->remaining == 0, "real palette fade supersedes cycling while animation stays paused");
}
void replacementTransferContracts() {
	using namespace Snatcher;
	std::string error;
	SceneRuntime runtime;
	SceneLayout layout;
	layout.width = layout.height = 16;
	layout.columns = layout.rows = 32;
	layout.planeEnabled[0] = layout.planeEnabled[1] = false;
	std::vector<uint16_t> palette(128, 0);
	palette[1] = 0xeee;
	palette[2] = 0x222;
	check(runtime.configure(layout, error) && runtime.setPalette(palette, 0, error) && runtime.setTransferChannel(0, error), "replacement transfer fixture owners");
	runtime.establishBlankAssets();
	auto data = scene({Actor{1, 0, 0, 0, {0, 0, 0, 100}}});
	addTransfer(data, 48);
	addTransfer(data, 60);
	// The first request targets the visible tile; the final request targets tile2.
	// Publishing both would incorrectly expose the first request's white pixels.
	word(data, 68, 64);
	check(runtime.install(31, data, 0, error) && runtime.transferBusy() && finishTransfers(runtime, error), "source last transfer request commits without rejecting a valid multi-command packet");
	SceneImage image;
	check(runtime.render(kSceneRGB888, image, error) && image.indexed[0] == 0, "superseded graphics request never reaches the compositor");
	// The last request was actually published, rather than both being discarded.
	word(data, 406, 2);
	check(runtime.install(31, data, 0, error) && finishTransfers(runtime, error) && runtime.render(kSceneRGB888, image, error) && image.indexed[0] == 1, "final graphics request publishes its own destination");
}
void flashlightCommandWindowContracts() {
	using namespace Snatcher;
	std::string error;
	SceneRuntime runtime;
	SceneLayout layout;
	layout.width = 256;
	layout.height = 224;
	layout.columns = 32;
	layout.rows = 64;
	check(runtime.configure(layout, error) && runtime.establishSceneReset(kSceneTallLayout, error) && runtime.establishFreshPalette(error), "flashlight command-window publication owners");
	runtime.establishFreshModuleDialogueContext();
	check(runtime.requestVisualCommand(13, error), "actual command window opens");
	for (unsigned i = 0; i < 12; ++i)
		check(runtime.tick(false, error), "command window reaches its authored stable split");
	const int positions[][2] = {{-28, -62}, {32, -16}, {0, -40}};
	for (const auto &point : positions) {
		check(runtime.queueAbsolutePlanePosition(0, int16_t(point[0]), int16_t(point[1]), error) && runtime.tick(false, error) && runtime.tick(false, error), "flashlight source pan publishes through ordinary worker");
		SceneLayout frame = runtime.framePresentationLayout();
		SceneViewBand menu;
		for (unsigned p = 0; p < 2; ++p) {
			menu.sourceX[p] = frame.sourceX[p];
			menu.sourceY[p] = frame.sourceY[p];
		}
		for (const auto &band : frame.viewBands)
			if (band.firstRow <= 144)
				menu = band;
		check(frame.sourceX[0] == -point[0], "upper flashlight plane follows the actual pointer position");
		check(menu.sourceX[0] == 0 && menu.sourceX[1] == 0 && menu.sourceY[0] == 256 && menu.sourceY[1] == 256, "lower command window retains its own fixed X and font-map Y while flashlight moves");
	}
	check(runtime.queueAbsolutePlanePosition(0, 25, -47, error) && runtime.tick(false, error) && runtime.tick(false, error), "off-center flashlight before Look and alternate captions");
	check(runtime.queueAbsolutePlanePosition(0, 25, -47, error) && runtime.queueAbsolutePlanePosition(1, 11, 0, error) && runtime.tick(false, error) && runtime.tick(false, error), "publish both source positions through their shared absolute mailbox before alternate text windows");
	const unsigned modes[][3] = {{15, 144, 256}, {20, 160, 240}, {21, 72, 328}, {22, 168, 232}, {18, 160, 240}};
	for (const auto &mode : modes) {
		check(runtime.requestVisualCommand(uint16_t(mode[0]), error), "enter actual dialogue or alternate text-window program");
		for (unsigned i = 0; i < 12; ++i)
			check(runtime.tick(false, error), "text-window publication settles");
		SceneLayout frame = runtime.framePresentationLayout();
		SceneViewBand caption;
		for (unsigned p = 0; p < 2; ++p) {
			caption.sourceX[p] = frame.sourceX[p];
			caption.sourceY[p] = frame.sourceY[p];
		}
		for (const auto &band : frame.viewBands)
			if (band.firstRow <= mode[1])
				caption = band;
		check(frame.sourceX[0] == -25 && caption.sourceX[0] == 0 && caption.sourceY[0] == int(mode[2]), "Look and alternate captions keep font X fixed while upper flashlight remains panned");
		check(caption.sourceX[1] == (mode[0] == 15 ? 0 : -11), "ordinary dialogue fixes both font planes while alternate captions preserve background pan");
	}
}
void absolutePlanePublicationContracts() {
	using namespace Snatcher;
	std::string e;
	SceneRuntime s;
	SceneLayout l;
	l.width = 256;
	l.height = 224;
	l.columns = 32;
	l.rows = 64;
	check(s.configure(l, e), "absolute plane layout");
	s.establishFreshModuleDialogueContext();
	{
		SceneRuntime restored;
		check(restored.configure(l, e), "animation publication reset layout");
		restored.establishFreshModuleDialogueContext();
		check(restored.requestVisualCommand(7, e), "title disables Main scroll publication");
		for (unsigned i = 0; i < 8; ++i)
			check(restored.beginFrame(false, e), "finish title publication initialization");
		auto producer = scene({Actor{1, 0, 0, 0, {0x8d, 1, 0xff, 0xa8, 0, 0, 0, 100}}});
		check(restored.install(10, producer, 0, e) && restored.tick(false, e), "animation posts absolute planeB producer");
		check(restored.scroll().positions[1].y16 == -88 * 65536 && restored.framePresentationLayout().sourceY[1] == 0, "Main retains old sampling while the worker computes the new position");
		check(restored.tick(false, e) && restored.tick(false, e), "secondary mailbox and next Main publication advance normally");
		check(restored.scroll().positions[1].y16 == -88 * 65536 && restored.framePresentationLayout().sourceY[1] == 88, "animation re-enables Main publication after title without replacing primary view");
	}
	auto d = scene({Actor{1, 0, 0, 0, {0x8e, 0, 1, 0, 0x8f, 0, 0xff, 0x80, 0x8e, 1, 2, 0, 0x8f, 1, 0, 0x40, 0, 0, 0, 100}}});
	check(s.install(1, d, 0, e) && s.tick(false, e), "authored two-plane velocity setup");
	check(s.requestVisualCommand(13, e), "primary0D owner before secondary publication");
	for (unsigned i = 0; i < 6; ++i)
		check(s.beginFrame(false, e), "settle primary0D before secondary publication");
	const SceneLayout before = s.presentationLayout();
	check(!before.viewBands.empty(), "actual primary view band available for preservation");
	check(s.queueScrollPosition(1, kScrollX, 23, e) && s.queueScrollPosition(1, kScrollY, -9, e), "independent planeB pending request");
	check(s.queueAbsolutePlanePosition(0, 17, -40, e), "secondary absolute two-axis publication");
	const ScrollSnapshot queued = s.scroll();
	check(queued.pending[1].x16 == 23 * 65536 && queued.pending[1].y16 == -9 * 65536 && queued.velocities[1].x16 == 2 * 65536 && queued.velocities[1].y16 == 16384, "secondary preserves planeB pending and velocity");
	check(!s.queueAbsolutePlanePosition(2, 99, 99, e) && s.scroll().pending[0].x16 == 17 * 65536 && s.scroll().pending[0].y16 == -40 * 65536 && s.scroll().nextMode == kScrollAbsolute, "invalid plane leaves entire publication transactional");
	uint8_t visual = 0;
	check(s.visualCommand(visual) && visual == 13 && s.presentationLayout().viewBands.size() == before.viewBands.size() && s.presentationLayout().viewBands[0].firstRow == before.viewBands[0].firstRow && s.presentationLayout().viewBands[0].sourceY[0] == before.viewBands[0].sourceY[0] && s.presentationLayout().viewBands[0].sourceY[1] == before.viewBands[0].sourceY[1] && s.presentationLayout().sourceX[1] == before.sourceX[1] && s.presentationLayout().sourceY[1] == before.sourceY[1], "secondary preserves primary0D bands and planeB base layout");
	check(s.updateObjects(false, e) && s.scroll().positions[0].x16 == 18 * 65536 && s.scroll().positions[0].y16 == -40 * 65536 - 32768 && s.scroll().positions[1].x16 == 25 * 65536 && s.scroll().positions[1].y16 == -9 * 65536 + 16384, "global absolute tick applies both authored velocities to pending positions");
	check(s.updateObjects(false, e) && s.scroll().positions[0].x16 == 19 * 65536 && s.scroll().positions[1].x16 == 27 * 65536, "absolute marker consumes once then returns relative");
}
void selfRetirementContracts() {
	using namespace Snatcher;
	std::string e;
	SceneRuntime runtime;
	SceneLayout layout;
	layout.width = layout.height = 16;
	layout.columns = layout.rows = 32;
	layout.planeEnabled[0] = layout.planeEnabled[1] = false;
	std::vector<uint16_t> colors(128, 0);
	colors[1] = 0xeee;
	Random random;
	check(runtime.configure(layout, e) && runtime.setPalette(colors, 0, e) && runtime.setTransferChannel(0, e), "self95 fixture has real graphics/palette owners");
	runtime.establishBlankAssets();
	runtime.establishFreshAnimationClock();
	runtime.establishSceneFlags(0);
	runtime.setRandomSource(&random);
	auto data = scene({Actor{5, 0, 0, 0, {0x98, 0, 0, 0, 0x8c, 0, 0, 12, 0x8a, 0, 1, 0, 0x95, 5, 0, 0, 0x9b, 77, 0, 0, 1, 1, 0, 3}}, Actor{6, 0, 0, 0, {0, 0, 0, 1, 1, 0, 0, 1, 2, 0, 0, 1, 0x80, 0, 0, 0}}});
	data[768] = 2;
	longWord(data, 770, 0x28000 + 960);
	word(data, 774, 32);
	word(data, 776, 0);
	word(data, 778, 32);
	word(data, 780, 0xffff);
	for (unsigned i = 0; i < 32; ++i)
		data[960 + i] = 0x11;
	check(runtime.install(22, data, 0, e) && runtime.tick(false, e), "self95 with earlier independent graphics and scroll producers completes normally");
	SceneActorView retired, later;
	uint8_t sceneFlags = 255;
	check(runtime.inspectActor(5, retired, e) && retired.cleared && !retired.owned && !retired.active && retired.phaseKnown && retired.phase == 0 && retired.flags == 0 && retired.completionFlags == 0 && retired.record == 1 && retired.remaining == 0, "self95 keeps inactive semantic clear plus post-clear record increment without BIOS duration");
	check(runtime.inspectActor(6, later, e) && later.owned && later.active && later.record == 0 && runtime.sceneFlags(sceneFlags) && sceneFlags == 0 && random.calls == 0, "outer actor pass continues but following self95 program does not run");
	check(runtime.scroll().positions[0].x16 == 12 * 65536 && runtime.pendingGraphicsTasks() == 0, "already queued scroll and raw graphics transfer survive producer self retirement");
	check(runtime.pendingGraphicsCopies() == 1 && runtime.beginFrame(false, e), "Main consumes completed graphics after producer retirement");
	SceneImage image;
	check(runtime.render(kSceneRGB888, image, e) && std::find(image.indexed.begin(), image.indexed.end(), uint8_t(1)) != image.indexed.end(), "queued producer graphics really publish to surviving actor pixels");
	check(runtime.actorAction(5, 3, e) == kActorActionApplied && runtime.actor(5)->completionFlags == 0, "inactive action wait completes without fabricated completion marker");
	check(runtime.copyActorTemplate(5, 6, e) && runtime.inspectActor(5, retired, e) && retired.record == 1 && retired.remaining == later.remaining && !retired.active, "later typed template preserves post-clear record and overwrites dormant duration");
	SceneActorPatch activate;
	activate.fields = SceneActorPatch::kActive;
	activate.active = true;
	check(runtime.patchActor(5, activate, e) && runtime.tick(false, e) && runtime.animation(5)->recordIndex == 2, "later template activation uses preserved next-record chronology");
	auto replacement = scene({Actor{5, 0, 3, 4, {3, 0, 0, 7}}});
	check(runtime.install(22, replacement, 0, e) && runtime.tick(false, e) && runtime.inspectActor(5, retired, e) && retired.active && retired.record == 0 && retired.remaining == 7 && !retired.cleared, "normal initializer replaces retired counters and graphics ownership");
	SceneRuntime other;
	check(other.configure(layout, e) && other.setPalette(colors, 0, e) && other.setTransferChannel(0, e), "other95 fixture owners");
	other.establishBlankAssets();
	other.establishSceneFlags(0);
	auto two = scene({Actor{1, 0, 0, 0, {0x95, 2, 0, 0, 0, 0, 0, 2}}, Actor{2, 0, 0, 0, {0x9b, 77, 0, 0, 0, 0, 0, 2}}});
	check(other.install(22, two, 0, e) && other.tick(false, e) && other.actor(1)->active && !other.actor(2)->active && other.animation(1)->recordIndex == 1 && other.inspectActor(2, retired, e) && retired.record == 0 && retired.remaining == 0 && other.sceneFlags(sceneFlags) && sceneFlags == 0, "other-target95 retains full-zero clear and continues caller before later actor turn");
}
void creditsPaletteContracts() {
	using namespace Snatcher;
	std::string error;
	SceneLayout layout;
	layout.width = 256;
	layout.height = 224;
	layout.columns = 32;
	layout.rows = 64;
	layout.planeEnabled[0] = layout.planeEnabled[1] = false;
	layout.backdrop = 32;
	std::vector<uint16_t> colors(128, 0);
	colors[32] = 0x00e;
	auto initialize = [&](SceneRuntime &r, unsigned resource) {if(!r.configure(layout,error)||!r.setPalette(colors,0,error))return false;r.establishBlankAssets();r.establishFreshModuleDialogueContext();return r.install(resource,scene({Actor{1,0,0,0,{0xa4,0,0,0,0,0,0,100}}}),0,error)&&r.tick(false,error)&&r.requestPalettePublication(1,error)&&r.beginFrame(false,error); };
	auto fullRed = [&](SceneRuntime &r) {SceneImage image;if(!r.render(kSceneRGB888,image,error))return false;for(size_t i=0;i<image.rgb.size();i+=3)if(image.rgb[i]!=238||image.rgb[i+1]||image.rgb[i+2])return false;return true; };
	SceneRuntime credits;
	check(initialize(credits, 52) && !fullRed(credits), "old continuous policy masks lower credits primary colors");
	check(credits.beginCreditsPresentation(error) && credits.palettePublicationPending() && credits.palettePublicationMode() == 1, "credits entry posts original FF palette request before Main consumption");
	check(credits.beginFrame(true, error) && credits.palettePublicationPending(), "paused credits entry retains pending publication");
	check(credits.beginFrame(false, error) && credits.palettePublicationMode() == 0 && fullRed(credits), "credits source FF restores primary palette across full display");
	SceneRuntime old;
	check(initialize(old, 52), "affected credits save fixture");
	const auto computed = old.computedPaletteColors();
	const auto record = old.animation(1)->recordIndex;
	bool repaired = false;
	check(old.recoverCreditsPalette(repaired, error) && repaired && old.palettePublicationMode() == 0 && fullRed(old) && old.computedPaletteColors() == computed && old.animation(1)->recordIndex == record, "credits recovery restores displayed colors without advancing animations or computed palettes");
	repaired = true;
	check(old.recoverCreditsPalette(repaired, error) && !repaired && fullRed(old), "correct credits palette recovery is idempotent");
	SceneRuntime other;
	check(initialize(other, 51), "noncredits continuous fixture");
	repaired = true;
	check(other.recoverCreditsPalette(repaired, error) && !repaired && other.palettePublicationMode() == 1 && !fullRed(other), "credits recovery preserves other scenes and normal lower publication");
}
void layoutPalettePublicationContracts() {
	using namespace Snatcher;
	std::string error;
	SceneLayout tall;
	tall.width = 256;
	tall.height = 224;
	tall.columns = 32;
	tall.rows = 64;
	tall.planeEnabled[0] = tall.planeEnabled[1] = false;
	std::vector<uint8_t> main(0x15b0, 0);
	word(main, 0x15a2, 0x9010);
	word(main, 0x15a4, 0x9001);
	word(main, 0x15a8, 0x8238);
	word(main, 0x15aa, 0x8406);
	word(main, 0x158c, 0x8c00);
	std::vector<uint16_t> gray(128, 0x222);
	auto initialize = [&](SceneRuntime &runtime) { return runtime.configure(tall, error) && runtime.establishSceneReset(kSceneTallLayout, error) && runtime.loadGameLayoutPresets(main.data(), main.size(), error) && runtime.setPalette(gray, 0, error); };
	auto exactFrame = [&](SceneRuntime &runtime, uint8_t r, uint8_t g, uint8_t b) {SceneImage image;if(!runtime.render(kSceneReferenceRGB565,image,error))return false;std::vector<uint8_t> expected(256*224*3);for(size_t i=0;i<256*224;++i){expected[i*3]=r;expected[i*3+1]=g;expected[i*3+2]=b;}return image.width==256&&image.height==224&&image.indexed==std::vector<uint8_t>(256*224,0)&&image.rgb==expected; };
	SceneRuntime continuous;
	check(initialize(continuous) && continuous.requestPalettePublication(1, error) && continuous.beginFrame(false, error) && exactFrame(continuous, 32, 32, 32), "continuous palette fixture owns exact full canonical gray frame");
	check(continuous.requestGameLayout(1, error) && continuous.beginFrame(true, error) && continuous.presentationLayout().columns == 32 && exactFrame(continuous, 32, 32, 32), "paused layout request retains prior displayed frame and geometry");
	check(continuous.beginFrame(false, error) && continuous.presentationLayout().columns == 64 && continuous.displayedPaletteColors() == std::vector<uint16_t>(64, 0) && exactFrame(continuous, 0, 0, 0), "layout reset follows continuous palette upload and wins complete current frame");
	check(continuous.computedPaletteColors() == gray && continuous.pendingPaletteColors() == gray && continuous.visiblePaletteColors() == gray, "display reset does not clear any inherited source palette stage");
	check(continuous.beginFrame(false, error) && exactFrame(continuous, 32, 32, 32), "next actual continuous publication restores exact source palette");
	SceneRuntime once;
	check(initialize(once) && once.requestPalettePublication(255, error) && once.requestGameLayout(1, error) && once.beginFrame(false, error) && exactFrame(once, 0, 0, 0), "one-time upload precedes layout reset instead of repainting it");
	check(once.beginFrame(false, error) && exactFrame(once, 0, 0, 0), "no pending or continuous source publication means no invented restoration");
	check(once.requestPalettePublication(255, error) && once.beginFrame(false, error) && exactFrame(once, 32, 32, 32), "later explicit one-time publication owns restoration");
	SceneRuntime dirty;
	check(initialize(dirty), "dirty palette fixture has source owners");
	PaletteEffect effect;
	effect.type = 1;
	effect.byteOffset = 0;
	effect.countMinusOne = 63;
	effect.frames.push_back(std::vector<uint16_t>(64, 0x444));
	check(dirty.queuePaletteEffect(effect, error) && dirty.updateObjects(false, error) && dirty.requestGameLayout(1, error) && dirty.beginFrame(false, error) && exactFrame(dirty, 0, 0, 0), "new computed palette remains staged while reset owns first displayed frame");
	check(dirty.computedPaletteColors()[0] == 0x444 && dirty.pendingPaletteColors()[0] == 0x444 && dirty.visiblePaletteColors()[0] == 0x222, "transition keeps exact computed pending visible stage age");
	check(dirty.beginFrame(false, error) && exactFrame(dirty, 65, 68, 65), "next posted primary stage publishes exact new canonical colors");
}
void animationVisibilityContracts() {
	using namespace Snatcher;
	std::string error;
	SceneRuntime runtime;
	SceneLayout layout;
	SceneImage image;
	layout.width = layout.height = 16;
	layout.columns = layout.rows = 32;
	layout.planeEnabled[0] = layout.planeEnabled[1] = false;
	std::vector<uint16_t> colors(128, 0);
	colors[1] = 14;
	check(runtime.configure(layout, error) && runtime.setPalette(colors, 0, error), "visibility explicit geometry and palette");
	runtime.establishBlankAssets();
	runtime.setSoundContext(false, 0);
	GraphicsTransfer tile;
	tile.destination = 32;
	tile.decoded.assign(32, 0x11);
	auto bytes = scene({Actor{1, 0, 3, 4, {0, 0, 0, 1, 0x97, 0, 0, 1, 0xa9, 0, 0, 0, 0, 0, 0, 3}}});
	check(runtime.install(31, bytes, 0, error) && runtime.applyTransfer(tile, error), "visibility retained frame and actual stream wait owner");
	std::vector<uint8_t> visible(256, 0), blank(256, 0);
	for (unsigned y = 4; y < 12; ++y)
		for (unsigned x = 3; x < 11; ++x)
			visible[y * 16 + x] = 1;
	check(runtime.updateObjects(false, error) && runtime.render(kSceneRGB888, image, error) && image.indexed == visible, "visible record exact full fixture raster");
	check(runtime.updateObjects(false, error) && runtime.animation(1)->hidden && runtime.render(kSceneRGB888, image, error) && image.indexed == blank, "97 exact full hidden raster");
	check(runtime.updateObjects(false, error) && runtime.animation(1)->recordIndex == 2 && !runtime.animation(1)->hidden && runtime.render(kSceneRGB888, image, error) && image.indexed == visible, "A9 blocked entry reveals retained frame without changing record");
	check(runtime.updateObjects(false, error) && runtime.animation(1)->recordIndex == 2 && !runtime.animation(1)->hidden && runtime.render(kSceneRGB888, image, error) && image.indexed == visible, "A9 retry retains exact visible pixels while stream has not started");
	runtime.setSoundContext(false, 2);
	check(runtime.updateObjects(false, error) && runtime.animation(1)->recordIndex == 3 && runtime.animation(1)->remaining == 3, "actual stream start resumes authored frame");
	SceneActorPatch flags;
	flags.fields = SceneActorPatch::kFlags;
	flags.flags = 2;
	check(runtime.patchActor(1, flags, error) && runtime.render(kSceneRGB888, image, error) && image.indexed == blank, "external actor hide affects normal held frame before update");
	check(runtime.updateObjects(false, error) && runtime.animation(1)->remaining == 2 && !runtime.animation(1)->hidden && runtime.render(kSceneRGB888, image, error) && image.indexed == visible, "normal held record clears external hide on its actual update");
	bytes = scene({Actor{1, 0, 3, 4, {0, 0, 0, 1, 0x97, 0, 0, 3, 0, 0, 0, 2}}});
	check(runtime.install(32, bytes, 0, error) && runtime.updateObjects(false, error) && runtime.updateObjects(false, error) && runtime.animation(1)->hidden, "second visibility owner reaches timed97");
	flags.flags = 0;
	check(runtime.patchActor(1, flags, error) && runtime.updateObjects(false, error) && runtime.animation(1)->recordIndex == 1 && runtime.animation(1)->remaining == 2 && !runtime.animation(1)->hidden && runtime.render(kSceneRGB888, image, error) && image.indexed == visible, "held97 preserves an external show instead of forcing hidden again");
	bytes = scene({Actor{1, 0, 3, 4, {0x97, 0, 0, 1, 0xa9, 0, 0, 0, 0, 0, 0, 3}}});
	runtime.setSoundContext(false, 0);
	check(runtime.install(33, bytes, 0, error) && runtime.updateObjects(false, error) && runtime.updateObjects(false, error) && !runtime.animation(1)->hidden && runtime.render(kSceneRGB888, image, error) && image.indexed == blank, "97-first wait cannot invent a cached frame pointer");
	runtime.setSoundContext(false, 2);
	check(runtime.updateObjects(false, error) && runtime.render(kSceneRGB888, image, error) && image.indexed == visible, "first actual visible record establishes formerly absent frame");
	// Two actual frame owners: frame0 uses red tile1; frame1 uses blue tile2.
	colors[2] = 0xe00;
	check(runtime.setPalette(colors, 0, error), "publication distinct source colors");
	tile.destination = 64;
	tile.decoded.assign(32, 0x22);
	check(runtime.applyTransfer(tile, error), "publication distinct pattern owner");
	runtime.setAnimationCadenceMask(true, 0);
	bytes = scene({Actor{1, 0, 3, 4, {0xac, 0, 0, 0, 1, 0, 0, 1, 0x97, 0, 0, 3, 0, 0, 0, 2}}});
	word(bytes, 130, 282);
	word(bytes, 410, 0);
	word(bytes, 412, 0);
	word(bytes, 414, 0);
	word(bytes, 416, 2);
	word(bytes, 418, 0);
	check(runtime.install(34, bytes, 0, error) && runtime.updateObjects(false, error, 2) && runtime.animation(1)->recordIndex == 2, "catch-up reaches final97 after intermediate frame1");
	flags.flags = 0;
	check(runtime.patchActor(1, flags, error) && runtime.updateObjects(false, error) && runtime.render(kSceneRGB888, image, error) && image.indexed == blank, "intermediate catch-up frame never creates a published pointer");
	// Publish a real frame0, then repeat the same catch-up from its control.
	check(runtime.selectActorRecord(1, 3, 1, error) && runtime.updateObjects(false, error) && runtime.render(kSceneRGB888, image, error) && image.indexed == visible, "paused final visible record publishes before the motion pause test");
	SceneActorPatch cursor;
	cursor.fields = SceneActorPatch::kRecord | SceneActorPatch::kRemaining | SceneActorPatch::kFlags;
	cursor.record = 0;
	cursor.remaining = 0;
	cursor.flags = 0;
	check(runtime.patchActor(1, cursor, error) && runtime.updateObjects(false, error, 2) && runtime.animation(1)->recordIndex == 2, "second catch-up has an existing distinct frame0 pointer");
	check(runtime.patchActor(1, flags, error) && runtime.updateObjects(false, error) && runtime.render(kSceneReferenceRGB565, image, error) && image.indexed == visible, "final97 retains frame0 rather than intermediate frame1");
	std::vector<uint8_t> canonical(768, 0);
	for (unsigned y = 4; y < 12; ++y)
		for (unsigned x = 3; x < 11; ++x)
			canonical[(y * 16 + x) * 3] = 238;
	check(image.rgb == canonical, "retained final publication exact full canonical RGB565-expanded pixels");
	bytes = scene({Actor{1, 0, 3, 4, {0, 0, 0, 1, 0x97, 0, 0, 7, 0, 0, 0, 2}}});
	check(runtime.install(35, bytes, 0, error) && runtime.updateObjects(false, error) && runtime.updateObjects(false, error) && runtime.animation(1)->hidden, "public flag owner reaches timed hidden hold");
	check(runtime.setActorFlags(1, 0, error) && runtime.updateObjects(false, error) && runtime.animation(1)->remaining == 6 && !runtime.animation(1)->hidden && runtime.render(kSceneReferenceRGB565, image, error) && image.indexed == visible && image.rgb == canonical, "public show remains authoritative during held97 with exact full pixels");
	check(runtime.setActorFlags(1, 2, error) && runtime.updateObjects(false, error) && runtime.animation(1)->remaining == 5 && runtime.animation(1)->hidden && runtime.render(kSceneReferenceRGB565, image, error) && image.indexed == blank && image.rgb == std::vector<uint8_t>(768, 0), "public hide remains authoritative during held97 with exact full pixels");
	check(runtime.selectActorRecord(1, 1, 0, error) && runtime.updateObjects(false, error) && runtime.animation(1)->remaining == 4 && !runtime.animation(1)->hidden && runtime.render(kSceneReferenceRGB565, image, error) && image.rgb == canonical, "record-selection flag replacement is not undone by held97 shadow");
	check(runtime.actorAction(1, 2, error) == kActorActionApplied && runtime.updateObjects(false, error) && runtime.animation(1)->remaining == 4 && runtime.render(kSceneReferenceRGB565, image, error) && image.indexed == blank, "pause-hide action affects rendering without consuming a hold update");
	check(runtime.actorAction(1, 0, error) == kActorActionApplied && runtime.updateObjects(false, error) && runtime.animation(1)->remaining == 3 && runtime.animation(1)->hidden && runtime.render(kSceneReferenceRGB565, image, error) && image.indexed == blank, "resume preserves actual actor hidden bit on held97");
}
int runSceneRuntimeTests() {
	using namespace Snatcher;
	checks = 0;
	queuedPreparationContracts();
	coordinatorAdmissionContracts();
	layoutPalettePublicationContracts();
	creditsPaletteContracts();
	animationVisibilityContracts();
	selfRetirementContracts();
	applicationResetContracts();
	flashlightCommandWindowContracts();
	absolutePlanePublicationContracts();
	actorAdapterContracts();
	resourceBlankingContracts();
	replacementTransferContracts();
	clearedActorContracts();
	pcmOverlayContracts();
	pcmPrerollContracts();
	displayedPublisherContracts();
	captionRoleContracts();
	applicationFadeContracts();
	std::string error;
	SceneRuntime runtime;
	SceneImage image;
	check(!runtime.render(kSceneRGB888, image, error) && error.find("layout") != std::string::npos, "no invented initial scene layout");
	SceneLayout layout;
	layout.width = layout.height = 16;
	layout.columns = layout.rows = 32;
	layout.planeEnabled[0] = layout.planeEnabled[1] = false;
	check(runtime.configure(layout, error) && !runtime.render(kSceneRGB888, image, error) && error.find("palette") != std::string::npos, "known geometry does not invent palette inheritance");
	std::vector<uint16_t> palette(128, 0);
	palette[1] = 14;
	check(runtime.setPalette(palette, 0, error), "explicit fixture palette owner");
	runtime.establishBlankAssets();
	GraphicsTransfer pattern;
	pattern.destination = 32;
	pattern.delay = 0;
	pattern.decoded.assign(32, 0x11);
	check(runtime.applyTransfer(pattern, error), "explicit semantic pattern allocation");
	std::vector<uint8_t> data = scene({Actor{29, 0, 3, 4, {0, 0, 0, 1, 0x98, 0, 0, 0, 0, 0, 0, 2, 0x80, 0, 0, 0}}});
	check(runtime.install(22, data, 0, error) && runtime.actor(29)->active && !runtime.transferBusy(), "resource-driven actor installation");
	check(runtime.render(kSceneRGB888, image, error) && image.indexed[4 * 16 + 3] == 1 && image.rgb[(4 * 16 + 3) * 3] == 238, "initial asset frame rendered at native actor coordinates");
	check(runtime.actorAction(29, 3, error) == kActorActionWaiting, "actor wait does not complete because assets loaded");
	check(runtime.tick(true, error) && runtime.animation(29)->remaining == 0, "global pause does not advance actor");
	check(runtime.tick(false, error) && runtime.actorAction(29, 3, error) == kActorActionWaiting, "first timed frame retains actor wait");
	check(runtime.tick(false, error) && runtime.actorAction(29, 3, error) == kActorActionApplied && runtime.actorAction(29, 3, error) == kActorActionWaiting, "98 completion marker is consumed exactly once");
	check(runtime.tick(false, error) && runtime.tick(false, error) && !runtime.actor(29)->active && runtime.actorAction(29, 3, error) == kActorActionApplied, "80 terminal retires actor independently of marker");
	data = scene({Actor{1, 1, 3, 4, {0, 0, 0, 1, 0x98, 0, 0, 0, 0, 0, 0, 1}}});
	check(runtime.install(23, data, 0, error) && runtime.tick(false, error) && runtime.animation(1)->remaining == 0, "source pause flag blocks sequence update");
	check(runtime.actorAction(1, 0, error) == kActorActionApplied && runtime.tick(false, error) && runtime.animation(1)->remaining == 1, "source resume action enables original sequence");
	std::vector<uint8_t> invalid = data;
	invalid[0] = 0xff;
	check(!runtime.install(99, invalid, 0, error) && runtime.actor(1)->active && runtime.animation(1)->remaining == 1, "failed scene installation leaves existing objects intact");
	runtime.reset();
	data = scene({Actor{1, 0, 3, 4, {0x86, 0, 0, 1, 0, 0, 0, 2, 0x80, 0, 0, 0}}, Actor{2, 0, 10, 4, {0, 0, 0, 3, 0x80, 0, 0, 0}}}, true);
	check(runtime.install(24, data, 0, error) && runtime.tick(false, error), "linked actor installation and velocity command");
	check(runtime.animation(1)->x16 == 4 * 65536 && runtime.animation(2)->x16 == 11 * 65536, "parent effective velocity reaches linked child in final motion pass");
	check(runtime.tick(false, error) && runtime.animation(1)->x16 == 5 * 65536 && runtime.animation(2)->x16 == 12 * 65536, "effective velocity advances once per coordinator update");
	runtime.reset();
	data = scene({Actor{1, 0, 3, 4, {0x84, 0, 0, 8, 0, 0, 0, 1}}, Actor{2, 0, 10, 4, {0, 0, 0, 2}}}, true);
	check(runtime.install(25, data, 0, error) && runtime.tick(false, error) && runtime.animation(1)->x16 == 8 * 65536 && runtime.animation(2)->x16 == 15 * 65536, "absolute parent position propagates same delta to linked child");
	runtime.reset();
	data = scene({Actor{1, 0, 0, 0, {0x96, 2, 0, 0, 0, 0, 0, 1}}, Actor{2, 0, 0, 0, {0, 0, 0, 1}}});
	check(runtime.install(26, data, 0, error) && runtime.tick(false, error) && runtime.actor(2)->flags == 3 && runtime.animation(2)->remaining == 0, "earlier actor can pause-hide later actor before its update");
	runtime.reset();
	data = scene({Actor{1, 0, 0, 0, {0x9f, 5, 0, 0, 0, 0, 0, 1}}});
	check(runtime.install(27, data, 0, error) && !runtime.tick(false, error) && error.find("suppression") != std::string::npos, "unknown sound owner never becomes silent no-op");
	runtime.reset();
	runtime.setSoundContext(false, 0);
	check(runtime.install(27, data, 0, error) && runtime.tick(false, error) && runtime.takeEffects() == std::vector<uint16_t>(1, 5) && runtime.takeEffects().empty(), "known source sound activity emits owned effect exactly once");
	runtime.reset();
	data = scene({Actor{1, 0, 0, 0, {0, 1, 2, 5, 0x80, 0, 0, 0}}});
	check(runtime.install(28, data, 0, error) && !runtime.tick(false, error) && error.find("RNG") != std::string::npos, "random actor duration requires shared owner");
	runtime.reset();
	Random random;
	random.draw = 0xffff;
	runtime.setRandomSource(&random);
	check(runtime.install(28, data, 0, error) && runtime.tick(false, error) && random.calls == 1 && runtime.animation(1)->remaining == 4, "random duration uses one shared-owner draw at record entry");
	check(runtime.tick(false, error) && random.calls == 1, "random duration is not redrawn on countdown tick");
	runtime.reset();
	data = scene({Actor{1, 0, 0, 0, {0xa2, 0, 0, 0, 0x98, 0, 0, 0, 0, 0, 0, 1}}});
	check(runtime.install(29, data, 0, error) && runtime.tick(false, error) && runtime.actorAction(1, 3, error) == kActorActionApplied, "A2 passes only after actual pending transfer ownership clear");
	runtime.reset();
	check(runtime.establishFreshPalette(error), "source fresh palette establishes primary and secondary suffix only");
	runtime.setPaletteSuppressed(false);
	data = scene({Actor{1, 0, 0, 0, {0x88, 0, 2, 0, 0, 0, 0, 1}}});
	data[1024] = 3;
	data[1025] = 0;
	data[1026] = 128;
	data[1027] = 0;
	check(runtime.install(30, data, 0, error) && !runtime.tick(false, error) && error.find("inherited color") != std::string::npos, "fresh reset preserves unknown secondary first16 colors");
	runtime.reset();
	check(runtime.setPalette(palette, 0, error), "explicit full palette can establish fixture secondary colors");
	runtime.setPaletteSuppressed(false);
	check(runtime.install(30, data, 0, error) && runtime.tick(false, error), "known inherited colors permit palette effect update");
	runtime.reset();
	data = scene({Actor{1, 0, 0, 0, {0, 0, 0, 1, 0x98, 0, 0, 0, 0, 0, 0, 1}}});
	addTransfer(data, 48);
	check(runtime.install(31, data, 0, error) && runtime.transferBusy() && runtime.tick(false, error) && runtime.animation(1)->remaining == 0, "decoded transfer ownership stalls actor updates until actual commit");
	check(!runtime.commitTransfers(error) && error.find("policy") != std::string::npos, "unknown inherited staging channel is not defaulted");
	check(runtime.setTransferChannel(0, error) && runtime.commitTransfers(error) && runtime.transferBusy(), "worker consumes the current controller9 policy rather than an invented request-time latch");
	check(!runtime.install(31, data, 0, error) && error.find("previous transfer") != std::string::npos, "pending asset ownership is not silently overwritten by another installation");
	runtime.reset();
	check(runtime.setTransferChannel(0, error) && runtime.install(31, data, 0, error) && finishTransfers(runtime, error) && !runtime.transferBusy() && runtime.tick(false, error) && runtime.animation(1)->remaining == 1, "source-established channel enables decoded allocation and actor update");
	runtime.reset();
	check(runtime.setPalette(palette, 0, error), "fixture initializes computed/pending/visible palette stages");
	runtime.setPaletteSuppressed(false);
	data = scene({Actor{1, 0, 0, 0, {0x88, 0, 2, 0, 0, 0, 0, 100}}});
	data[1024] = 10;
	data[1025] = 0;
	data[1026] = 2;
	data[1027] = 0;
	check(runtime.install(32, data, 0, error) && runtime.tick(false, error) && runtime.computedPaletteColors()[1] == 0 && runtime.pendingPaletteColors()[1] == 14 && runtime.visiblePaletteColors()[1] == 14, "source CPU palette change does not bypass Main pending/display ownership");
	check(runtime.tick(true, error) && runtime.pendingPaletteColors()[1] == 14 && runtime.visiblePaletteColors()[1] == 14, "paused logical update does not publish palette stages");
	check(runtime.tick(false, error) && runtime.pendingPaletteColors()[1] == 0 && runtime.visiblePaletteColors()[1] == 14, "Main pending copy follows visible publication");
	check(runtime.tick(false, error) && runtime.visiblePaletteColors()[1] == 0, "computed palette reaches display through both owned publication stages");
	runtime.reset();
	check(runtime.establishFreshPalette(error) && runtime.computedPaletteKnown()[0] && runtime.pendingPaletteKnown()[80] && !runtime.visiblePaletteKnown()[64], "source fresh palette retains unknown ownership independently in display stages");
	runtime.reset();
	check(!runtime.prepareResourceChange(error) && error.find("scene flag") != std::string::npos, "unknown resource-reset scene flags never default to zero");
	check(runtime.establishFreshPalette(error), "source palette reset policy established");
	runtime.establishSceneFlags(0);
	data = scene({Actor{0, 0, 0, 0, {0, 0, 0, 100}}, Actor{1, 0, 0, 0, {0x9b, 0, 0, 0, 0xa3, 0, 0, 0, 0, 0, 0, 100}}, Actor{2, 0, 0, 0, {0, 0, 0, 100}}});
	check(runtime.install(34, data, 0, error) && runtime.tick(false, error) && (runtime.actor(1)->completionFlags & 1) && runtime.textPaletteRequested(), "source9B preserves its actor and A3 requests original text palette");
	check(!runtime.prepareResourceChange(error) && runtime.actor(2)->active, "unknown text palette blocks resource reset transactionally");
	std::vector<uint16_t> textColors(8, 0x222);
	check(runtime.setTextPalette(textColors, error) && runtime.prepareResourceChange(error) && runtime.actor(0)->active && runtime.actor(1)->active && !runtime.actor(2)->active && runtime.resourceChangePending(), "resource reset retains actor0 and marked actors while clearing ordinary actors");
	check(!runtime.textPaletteRequested() && runtime.computedPaletteColors()[0] == 0x222, "resource reset copies eight owned text colors and acknowledges request");
	uint16_t remaining = runtime.animation(1)->remaining;
	check(runtime.tick(false, error) && runtime.animation(1)->remaining == remaining, "resource-change blanking ownership stalls actor updates");
	data = scene({Actor{3, 0, 0, 0, {0, 0, 0, 100}}});
	check(runtime.install(35, data, 0, error) && !runtime.resourceChangePending() && runtime.actor(1)->active && runtime.actor(3)->active, "accepted new packet ends native resource-loading ownership and preserves retained actor resource");
	runtime.reset();
	check(runtime.establishFreshPalette(error), "fresh palette for preserving scene flags");
	runtime.establishSceneFlags(0);
	data = scene({Actor{1, 0, 0, 0, {0x9b, 2, 0, 0, 0, 0, 0, 100}}});
	check(runtime.install(36, data, 0, error) && runtime.tick(false, error) && runtime.prepareResourceChange(error) && !runtime.resourceChangePending() && runtime.actor(1)->active, "source scene flag bit1 suppresses resource blanking without fabricating actor completion");
	runtime.reset();
	data = scene({Actor{1, 0, 0, 0, {0x82, 2, 0, 2, 0, 0, 0, 1, 0, 0, 0, 1}}});
	check(runtime.install(37, data, 0, error) && runtime.tick(false, error) && runtime.animation(1)->recordIndex == 2, "repeat-bearing actor begins original counter cycle");
	check(runtime.actorAction(1, 5, error) == kActorActionApplied && runtime.tick(false, error) && runtime.animation(1)->recordIndex == 2, "restart retains existing repeat counter before second iteration");
	check(runtime.actorAction(1, 5, error) == kActorActionApplied && runtime.tick(false, error) && runtime.animation(1)->recordIndex == 1, "restart preserves repeat counter through original loop terminal test");
	runtime.reset();
	data = scene({Actor{29, 0, 0, 0, {0, 0, 0, 1, 0x98, 0, 0, 0, 0, 0, 0, 100}}});
	check(runtime.install(38, data, 0, error) && runtime.tick(false, error), "phase-order actor fixture first frame");
	check(runtime.beginFrame(false, error) && runtime.actorAction(29, 3, error) == kActorActionWaiting, "coordinator phase cannot consume a marker from an object update that has not happened");
	check(runtime.updateObjects(false, error) && (runtime.actor(29)->completionFlags & 2), "later object phase produces original marker");
	check(runtime.beginFrame(false, error) && runtime.actorAction(29, 3, error) == kActorActionApplied && runtime.updateObjects(false, error), "following coordinator consumes the prior object phase marker");
	SceneRuntime combined = runtime, split = runtime;
	for (unsigned frame = 0; frame < 8; ++frame) {
		check(combined.tick(false, error) && split.beginFrame(false, error) && split.updateObjects(false, error), "split phase updates succeed");
		check(combined.animation(29)->remaining == split.animation(29)->remaining && combined.visiblePaletteColors() == split.visiblePaletteColors() && combined.pendingPaletteColors() == split.pendingPaletteColors() && combined.computedPaletteColors() == split.computedPaletteColors(), "split owner phases preserve convenience tick determinism");
	}
	runtime.reset();
	data = scene({Actor{1, 0, 0, 0, {0x8b, 0, 0, 0, 0, 0, 0, 1}}});
	check(runtime.install(31, data, 0, error) && runtime.tick(false, error) && runtime.animation(1)->recordIndex == 1, "verified explicit-advance control is not an unsupported no-op");
	runtime.reset();
	data = scene({Actor{1, 0, 0, 0, {0xa9, 0, 0, 0, 0, 0, 0, 1}}});
	check(runtime.install(32, data, 0, error) && !runtime.tick(false, error) && error.find("stream-start") != std::string::npos, "unknown stream-start owner explicitly blocks");
	runtime.reset();
	runtime.setSoundContext(false, 0);
	check(runtime.install(32, data, 0, error) && runtime.tick(false, error) && runtime.animation(1)->recordIndex == 0, "stream-start wait does not advance while bit1 clear");
	runtime.setSoundContext(false, 2);
	check(runtime.tick(false, error) && runtime.animation(1)->recordIndex == 1, "source stream-active bit1 releases animation wait");
	runtime.reset();
	check(runtime.establishFreshPalette(error), "fresh policy for high-bit preservation flag");
	std::vector<uint16_t> nonblack(128, 0x222);
	check(runtime.setPalette(nonblack, 0, error) && runtime.setTransferChannel(0, error), "owned palette and staging fixture");
	runtime.establishSceneFlags(0);
	data = scene({Actor{1, 0, 0, 0, {0x9c, 0, 0, 0, 0, 0, 0, 100}}});
	addTransfer(data, 48);
	check(runtime.install(40, data, 0, error) && finishTransfers(runtime, error) && runtime.tick(false, error), "source9C publishes high-bit-only scene flags after family1 clears reset suppression");
	SceneRuntime directReplacement = runtime;
	check(directReplacement.preparePresentationReplacement(error) && !directReplacement.resourceChangePending() && directReplacement.computedPaletteColors()[16] == 0x222, "direct F5E8 tests all eight scene flags before preserving colors");
	check(runtime.prepareResourceChange(error) && runtime.computedPaletteColors()[0] == 0x222 && runtime.computedPaletteColors()[16] == 0, "queue0F low-seven-bit test resets ordinary colors for high-bit-only posted flags");

	runtime.reset();
	DialogueLayout textLayout;
	check(!runtime.dialogueLayout(textLayout, error), "unowned inherited text layout rejects");
	runtime.establishFreshModuleDialogueContext();
	check(runtime.dialogueLayout(textLayout, error) && textLayout.established && textLayout.top == 0 && textLayout.variant == 0 && !textLayout.fixedWidth, "module7800..9DBFclear establishes text defaults");
	SceneLayout tall;
	tall.width = 256;
	tall.height = 224;
	tall.columns = 32;
	tall.rows = 64;
	check(runtime.configure(tall, error) && runtime.establishSceneReset(kSceneTallLayout, error) && runtime.setPalette(std::vector<uint16_t>(128, 0), 0, error), "native visual owner scene");
	check(runtime.requestDialogueView(4, error) && !runtime.visualControllerBusy(), "named original dialogue enters closed visual owner");
	uint8_t visual;
	check(runtime.visualCommand(visual) && visual == 15, "dialogue uses visual0F not PCM effect");
	check(!runtime.requestVisualCommand(36, error) && runtime.visualCommand(visual) && visual == 15, "script audio effect36 is not a visual substitute");
	check(runtime.requestMenuView(error) && runtime.visualControllerBusy(), "common source menu opening transition owns busy");
	check(runtime.beginFrame(true, error) && runtime.visualControllerBusy(), "paused visual owner retains transition");
	for (unsigned update = 0; update < 5; ++update)
		check(runtime.beginFrame(false, error) && runtime.visualControllerBusy(), "source menu transition remains pending");
	check(runtime.beginFrame(false, error) && !runtime.visualControllerBusy() && runtime.render(kSceneRGB888, image, error), "six source arithmetic updates settle menu view");
	check(runtime.requestMenuView(error) && !runtime.visualControllerBusy(), "same visual command memo does not restart transition");
	std::vector<PlacedPiece> cursor = {PlacedPiece{0, 0, 8, 8, 1}};
	check(runtime.setMenuCursorPieces(cursor, error), "owned cursor replaces original slot0 draw owner");
	runtime.clearMenuCursor();
	check(!runtime.setMenuCursorPieces({}, error), "empty cursor ownership rejects");
	check(runtime.requestVisualCommand(0xfe, error) && !runtime.visualControllerBusy(), "closed primary visual stop");
	check(runtime.requestDialogueView(1, error) && runtime.presentationLayout().viewBands[0].firstRow == 72 && runtime.presentationLayout().viewBands[0].sourceY[0] == 328, "source special unnamed speaker maps original glyph allocation at row72");
	check(runtime.requestVisualCommand(0xfc, error), "global source visual reset");
	data = scene({Actor{1, 0, 0, 0, {0, 0, 0, 1}}});
	data[48] = 5;
	data[49] = 2;
	word(data, 50, 1);
	data[52] = 0x80;
	check(runtime.install(32, data, 0, error) && runtime.dialogueLayout(textLayout, error) && textLayout.variant == 1, "source family5 owns dialogue variant low byte");
	check(runtime.requestDialogueView(4, error) && runtime.presentationLayout().viewBands[0].firstRow == 160 && runtime.presentationLayout().viewBands[0].sourceY[0] == 240, "source variant1 maps original glyph allocation at row160");
	runtime.reset();
	check(!runtime.advanceCoordinatorClock(error), "coordinator cannot seed unknown shared clock");
	runtime.establishFreshAnimationClock();
	runtime.setAnimationClock(65535);
	check(runtime.advanceCoordinatorClock(error) && runtime.animationClock().sourceTicks == 0, "source coordinator wraps as a word independently of host time");
	data = scene({Actor{1, 0, 0, 0, {0xaa, 0, 0, 0, 0, 0, 0, 1, 0xaa, 1, 0, 0, 1, 0, 0, 1}}});
	runtime.setAnimationClock(100);
	check(runtime.install(9, data, 0, error) && runtime.tick(false, error) && runtime.animationClock().captured == 100 && runtime.animation(1)->recordIndex == 1 && runtime.animation(1)->remaining == 1, "AA capture advances immediately to timed frame without extra yield");
	runtime.setAnimationClock(107);
	check(runtime.tick(false, error) && runtime.animationClock().captured == 7 && runtime.animation(1)->recordIndex == 3, "shared clock elapsed control reaches following frame same update");
	check(runtime.tick(true, error) && runtime.animationClock().captured == 7 && runtime.animationClock().sourceTicks == 107, "paused animation does not increment caller-owned coordinator clock");
	runtime.reset();
	runtime.setAnimationClock(81);
	data = scene({Actor{1, 0, 0, 0, {0xaa, 0, 0, 0, 0, 0, 0, 1}}, Actor{2, 0, 0, 0, {0xaa, 1, 0, 0, 0, 0, 0, 1}}});
	check(runtime.install(9, data, 0, error) && runtime.tick(false, error) && runtime.animationClock().captured == 0 && runtime.animation(1)->recordIndex == 1 && runtime.animation(2)->recordIndex == 1, "clock capture shared across actors in original update order");
	runtime.reset();
	SceneLayout shutter;
	shutter.width = 256;
	shutter.height = 224;
	shutter.columns = 32;
	shutter.rows = 64;
	check(runtime.configure(shutter, error), "cinematic shutter tall layout");
	runtime.establishFreshModuleDialogueContext();
	for (unsigned command = 8; command <= 12; ++command) {
		check(runtime.requestVisualCommand(uint16_t(command), error) && runtime.visualControllerBusy() && runtime.visualCountdown() == 23, "shared cinematic twenty-four-update shutter installed");
		const SceneLayout &first = runtime.presentationLayout();
		unsigned negative = command == 8 ? 0 : 72 + 24 * (command - 9), positive = command == 8 ? 56 : negative + 8;
		check(first.viewBands.size() == (command == 8 ? 2u : 3u) && first.viewBands.back().firstRow == positive + 8 && !first.viewBands.back().displayEnabled, "original fixed-row cumulative display clip");
		check(command == 8 ? first.sourceY[0] == -5 : first.viewBands[0].sourceY[0] == -5, "source high-byte negative plane-A shift");
		check(first.viewBands[first.viewBands.size() - 2].sourceY[0] == 5 && first.viewBands[first.viewBands.size() - 2].sourceY[1] == 0, "positive plane-A shift does not shift plane B");
		check(runtime.beginFrame(true, error) && runtime.visualCountdown() == 23, "paused cinematic shutter preserves countdown");
		for (unsigned update = 0; update < 24; ++update)
			check(runtime.beginFrame(false, error), "source shutter bounded countdown");
		uint8_t value;
		check(!runtime.visualControllerBusy() && runtime.visualCountdown() == 0 && runtime.visualCommand(value) && value == (command == 12 ? 0 : command), "only final cinematic shutter auto-resets source mode");
		check(command != 12 || runtime.presentationLayout().viewBands.empty(), "last shutter restores complete scene");
	}
	check(runtime.setPlaneAllocation(1, 0xe000, error) && runtime.presentationLayout().planeAllocation[1] == 0xe000 && runtime.presentationLayout().planeAllocation[0] == 0xe000, "source alternate second-plane name allocation");
	check(runtime.setPlaneAllocation(1, 0xc000, error) && !runtime.setPlaneAllocation(2, 0xc000, error) && !runtime.setPlaneAllocation(1, 0xd000, error), "plane publication restore and invalid allocations");
	runtime.reset();
	data = scene({Actor{1, 0, 0, 0, {0x9d, 46, 0, 0, 0, 0, 0, 20}}});
	check(runtime.install(9, data, 0, error) && !runtime.tick(false, error) && runtime.takeMusicCommands().empty(), "animation FM command needs explicit suppression context");
	runtime.reset();
	runtime.establishFreshMusicContext();
	data = scene({Actor{1, 0, 0, 0, {0x9d, 46, 0, 0, 0x9d, 61, 0, 0, 0, 0, 0, 20}}});
	check(runtime.install(9, data, 0, error) && runtime.tick(false, error) && runtime.takeMusicCommands() == std::vector<SceneMusicCommand>({SceneMusicCommand(46, false), SceneMusicCommand(61, false)}), "animation music commands retain source ordering and independentFMtype");
	uint8_t cachedMusic = 255;
	check(runtime.lastAnimationMusic(cachedMusic) && cachedMusic == 0, "source3D command clears logical cached byte");
	check(runtime.tick(false, error) && runtime.takeMusicCommands().empty(), "timed animation does not redispatch prior FM commands");
	runtime.setMusicSuppressed(true);
	check(runtime.requestCommandMusic(22, error) && runtime.lastAnimationMusic(cachedMusic) && cachedMusic == 22 && runtime.takeMusicCommands() == std::vector<SceneMusicCommand>({SceneMusicCommand(22, false)}), "unconditional queue music bypasses actor suppression and preserves fade");
	check(runtime.requestCommandMusic(0x3d, error) && runtime.lastAnimationMusic(cachedMusic) && cachedMusic == 0, "queue music source3D clears shared cache");
	runtime.takeMusicCommands();
	runtime.setMusicSuppressed(true);
	check(runtime.install(9, data, 0, error) && runtime.tick(false, error) && runtime.takeMusicCommands().empty() && runtime.lastAnimationMusic(cachedMusic) && cachedMusic == 0, "source music suppression skips request and preserves cache");
	runtime.reset();
	runtime.establishFreshAnimationClock();
	runtime.setCdClock(true, 0);
	data = scene({Actor{1, 0, 0, 0, {0x86, 0, 0, 1, 0x9a, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 1}}});
	check(runtime.install(3, data, 0, error) && runtime.tick(false, error) && runtime.animation(1)->frameIndex == 0 && (runtime.actor(1)->flags & 4), "CD deadline stores source packed gate and advances to current timed frame");
	check(runtime.tick(false, error) && runtime.animation(1)->frameIndex == 0 && runtime.animation(1)->x16 == 2 * 65536, "CD gate freezes sequence but source motion pass continues");
	runtime.setCdClock(true, 0x00010000);
	check(runtime.tick(false, error) && runtime.animation(1)->frameIndex == 1 && !(runtime.actor(1)->flags & 4), "actual source-consumed CD boundary releases sequence");
	runtime.reset();
	data = scene({Actor{1, 0, 0, 0, {0x99, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 1}}});
	check(runtime.install(3, data, 0, error) && runtime.tick(false, error) && !runtime.tick(false, error) && error.find("source-consumed") != std::string::npos, "missing CD clock cannot invent deadline completion");
	runtime.reset();
	runtime.establishFreshAnimationClock();
	data = scene({Actor{1, 0, 0, 0, {0xaf, 1, 0, 0, 0x86, 0, 0, 1, 0, 0, 0, 5, 1, 0, 0, 1}}});
	check(runtime.install(3, data, 0, error) && runtime.tick(false, error) && runtime.animation(1)->remaining == 5, "source actor cadence mask entry");
	runtime.setAnimationCadenceMask(true, 1);
	check(runtime.tick(false, error) && runtime.animation(1)->remaining == 5 && runtime.animation(1)->x16 == 65536, "cadence selected actor skips sequence and masked motion");
	runtime.setAnimationCadenceMask(true, 2);
	check(runtime.tick(false, error) && runtime.animation(1)->remaining == 5 && runtime.animation(1)->x16 == 2 * 65536, "source cadence sequence predicate differs from bitwise motion predicate");
	runtime.setAnimationCadenceMask(true, 0);
	check(runtime.tick(false, error) && runtime.animation(1)->remaining == 4, "ordinary source update resumes actor");
	runtime.reset();
	runtime.establishFreshAnimationClock();
	data = scene({Actor{1, 0, 0, 0, {0xac, 0, 0, 0, 0x86, 0, 0, 1, 0, 0, 0, 2, 1, 0, 0, 2, 2, 0, 0, 2}}});
	check(runtime.install(2, data, 0, error) && runtime.beginFrame(false, error) && runtime.updateObjects(false, error, 3) && runtime.animation(1)->frameIndex == 1 && runtime.animation(1)->remaining == 2 && runtime.animation(1)->x16 == 65536, "source AC catches up three sequence updates with one motion pass");
	check(!runtime.updateObjects(false, error, 4097), "unbounded elapsed source context explicitly rejected");
	runtime.reset();
	check(runtime.configure(shutter, error), "alternate source window layout");
	runtime.establishFreshModuleDialogueContext();
	for (unsigned i = 0; i < 3; ++i) {
		const unsigned first[] = {160, 72, 168};
		const int origin[] = {240, 328, 232};
		check(runtime.requestVisualCommand(uint16_t(0x14 + i), error) && !runtime.visualControllerBusy() && runtime.presentationLayout().viewBands.size() == 1 && runtime.presentationLayout().viewBands[0].firstRow == first[i] && runtime.presentationLayout().viewBands[0].sourceY[0] == origin[i] && runtime.presentationLayout().viewBands[0].sourceY[1] == 0, "source alternate speaker/window plane-A raster split");
	}
	check(runtime.requestVisualCommand(0x12, error) && runtime.visualControllerBusy() && runtime.presentationLayout().viewBands[0].sourceY[0] == 144, "alternate menu begins owned source origin144");
	for (unsigned i = 0; i < 6; ++i)
		check(runtime.beginFrame(false, error), "alternate menu source nineteen-pixel increment");
	check(!runtime.visualControllerBusy() && runtime.presentationLayout().viewBands[0].firstRow == 160 && runtime.presentationLayout().viewBands[0].sourceY[0] == 240, "alternate menu reaches source origin240 after six updates");
	runtime.reset();
	check(runtime.requestPalettePublication(1, error) && runtime.palettePublicationPending() && runtime.palettePublicationMode() == 0, "source palette publication request owns producer until next frame");
	check(runtime.beginFrame(true, error) && runtime.palettePublicationPending(), "paused source publication remains pending");
	check(runtime.beginFrame(false, error) && !runtime.palettePublicationPending() && runtime.palettePublicationMode() == 1, "source nonzero palette mode enables continuous publication");
	check(runtime.requestPalettePublication(255, error) && runtime.beginFrame(false, error) && runtime.palettePublicationMode() == 0 && !runtime.palettePublicationPending(), "source FF stops continuous mode and posts once");
	check(runtime.requestPalettePublication(2, error) && runtime.requestPalettePublication(0, error) && !runtime.palettePublicationPending() && runtime.beginFrame(false, error) && runtime.palettePublicationMode() == 0, "source zero replaces pending producer and emits no request");
	data = scene({Actor{1, 0, 0, 0, {0xab, 1, 0, 0, 0xab, 0, 0, 0, 0, 0, 0, 1}}});
	check(runtime.install(8, data, 0, error) && runtime.tick(false, error) && runtime.animation(1)->recordIndex == 2 && !runtime.palettePublicationPending(), "general AB controls retain source zero cancellation in actor order");
	runtime.reset();
	data = scene({Actor{1, 0, 0, 0, {0xad, 46, 0, 0, 0xad, 255, 0, 0, 0, 0, 0, 1}}});
	check(runtime.install(8, data, 0, error) && runtime.tick(false, error) && runtime.takeMusicCommands() == std::vector<SceneMusicCommand>({SceneMusicCommand(46, true), SceneMusicCommand(255, true)}), "source AD bypasses primary suppression owner and retains reset-fade mode");
	uint8_t secondary;
	check(runtime.lastSecondaryAnimationMusic(secondary) && secondary == 0 && !runtime.lastAnimationMusic(cachedMusic), "source secondary FF cache clear remains independent from primary music cache");
	runtime.reset();
	check(runtime.establishFreshPalette(error) && runtime.setPalette(palette, 0, error) && runtime.setTransferChannel(0, error), "fresh source policy for full palette reset control");
	runtime.establishSceneFlags(0);
	data = scene({Actor{1, 0, 0, 0, {0xae, 0, 0, 0, 0, 0, 0, 1}}});
	addTransfer(data, 48);
	check(runtime.install(8, data, 0, error) && finishTransfers(runtime, error) && runtime.tick(false, error) && runtime.prepareResourceChange(error) && runtime.computedPaletteColors()[0] == 0, "source AE requests all-primary palette reset on next resource transition");
	runtime.reset();
	check(runtime.configure(shutter, error), "actor visual producer source layout");
	runtime.establishFreshModuleDialogueContext();
	data = scene({Actor{1, 0, 0, 0, {0xa8, 15, 0, 0, 0, 0, 0, 1}}});
	check(runtime.install(8, data, 0, error) && runtime.tick(false, error) && runtime.visualCommand(visual) && visual == 15 && runtime.presentationLayout().viewBands[0].firstRow == 144, "A8 delegates actual source visual command instead of treating it as a scroll-only mode");
	data = scene({Actor{1, 0, 0, 0, {0xa8, 255, 0, 0, 0, 0, 0, 1}}});
	check(runtime.install(8, data, 0, error) && runtime.tick(false, error) && runtime.visualCommand(visual) && visual == 0 && runtime.presentationLayout().viewBands.empty(), "A8 source FF resets shared visual owner");
	data = scene({Actor{1, 0, 0, 0, {0xa8, 34, 0, 0, 0, 0, 0, 1}}});
	check(runtime.install(8, data, 0, error) && !runtime.tick(false, error) && error.find("native transition") != std::string::npos, "unrecovered composed visual remains explicit rather than silent actor continuation");
	// Alphabet entry views are shared source transitions, not scene-specific art.
	runtime.reset();
	check(runtime.configure(tall, error), "entry tall layout");
	runtime.establishFreshModuleDialogueContext();
	check(runtime.requestVisualCommand(0x10, error) && runtime.visualControllerBusy(), "source alphabet opening accepted");
	for (unsigned i = 0; i < 22; ++i)
		check(runtime.beginFrame(false, error), "source alphabet opening updates");
	check(!runtime.visualControllerBusy() && runtime.presentationLayout().viewBands.size() == 3 && runtime.presentationLayout().viewBands[0].firstRow == 100 && runtime.presentationLayout().viewBands[0].sourceY[0] == 320 && runtime.presentationLayout().viewBands[1].firstRow == 118 && runtime.presentationLayout().viewBands[2].firstRow == 144 && runtime.presentationLayout().viewBands[2].sourceY[0] == 112, "source alphabet panel and keyboard final bands");
	check(runtime.requestVisualCommand(0x11, error), "source alphabet closing accepted");
	for (unsigned i = 0; i < 24; ++i)
		check(runtime.beginFrame(false, error), "source alphabet closing updates");
	check(!runtime.visualControllerBusy() && runtime.presentationLayout().viewBands.empty(), "source alphabet close restores world view");
	check(runtime.requestVisualCommand(15, error) && runtime.requestVisualCommand(5, error), "finite secondary distortion overlays a primary dialogue view");
	for (unsigned i = 0; i < 30; ++i)
		check(runtime.beginFrame(false, error, int(i)), "finite distortion starts on its mailbox visit then consumes twenty-nine workers");
	check(runtime.visualCommand(visual) && visual == 0 && !runtime.visualControllerBusy() && runtime.presentationLayout().viewBands.empty(), "source finite distortion completion resets primary and secondary together");
	runtime.reset();
	check(runtime.configure(tall, error) && runtime.setPalette(palette, 0, error), "bookmark actor fixture native owners");
	runtime.setAnimationCadenceMask(true, 0);
	data = scene({Actor{3, 0, 20, 30, {0xac, 0, 0, 0, 0x9b, 0, 0, 0, 0, 0, 0, 1}}});
	check(runtime.install(22, data, 0, error) && runtime.tick(false, error), "bookmark capture source actor update");
	SceneActorPatch compact;
	compact.fields = SceneActorPatch::kFlags | SceneActorPatch::kPhase;
	compact.flags = 3;
	compact.phase = 12;
	check(runtime.patchActor(3, compact, error), "source compact actor flag/phase owner");
	std::array<uint8_t, 64> summary;
	runtime.captureActorBookmark(summary);
	check(summary[3] == 191 && summary[4] == 0, "capture only active,control bits,phase bits,preservation andcatchup");
	data = scene({Actor{3, 0, 40, 50, {0, 0, 0, 1}}, Actor{7, 0, 0, 0, {0, 0, 0, 1}}});
	check(runtime.install(22, data, 0, error), "bookmark independently recreated asset owners");
	SceneActorView beforeBookmark, afterBookmark;
	check(runtime.inspectActor(3, beforeBookmark, error) && runtime.restoreActorBookmark(summary, error) && runtime.inspectActor(3, afterBookmark, error) && afterBookmark.flags == 3 && afterBookmark.record == beforeBookmark.record && afterBookmark.x == 40 && !runtime.actor(7)->active, "bookmark merges controls and retires new actors without rewinding animation/position");
	auto invalidBookmark = summary;
	invalidBookmark[3] = 0;
	invalidBookmark[63] = 1;
	check(!runtime.restoreActorBookmark(invalidBookmark, error) && runtime.actor(3)->active, "invalid summary is transactional even after an earlier staged retirement");
	summary[3] = 192;
	compact.flags = 0;
	compact.phase = 0;
	check(runtime.patchActor(3, compact, error) && runtime.restoreActorBookmark(summary, error) && runtime.actor(3)->flags == 0, "negative source completion summary preserves newly installed control state");
	runtime.reset();
	check(runtime.reserveActor(6, true, error), "source reserved high-byte actor owner");
	runtime.captureActorBookmark(summary);
	check(summary[6] == 128 && !runtime.actor(6)->active && runtime.actor(6)->reserved, "compact capture tests complete allocation word, including reserved actor");
	summary.fill(0);
	check(runtime.restoreActorBookmark(summary, error) && !runtime.actor(6)->reserved, "compact restore retires newly reserved actor just like allocated actor");
	runtime.reset();
	check(runtime.configure(tall, error), "native phone source layout");
	runtime.establishFreshModuleDialogueContext();
	check(runtime.requestVisualCommand(0x17, error), "phone open source owner");
	for (unsigned i = 0; i < 7; ++i)
		check(runtime.beginFrame(false, error), "phone view source base phase");
	check(!runtime.visualControllerBusy() && runtime.framePresentationLayout().viewBands.size() == 2 && runtime.framePresentationLayout().sourceY[1] == 88 && runtime.framePresentationLayout().viewBands[0].firstRow == 80 && runtime.framePresentationLayout().viewBands[0].sourceY[1] == -96 && runtime.framePresentationLayout().viewBands[1].firstRow == 144, "phone portrait uses prior88 upper and current96 middle");
	check(runtime.beginFrame(false, error) && runtime.framePresentationLayout().sourceY[1] == 96, "stable phone publication catches prior computed96");
	check(runtime.requestVisualCommand(15, error) && runtime.visualCommand(visual) && visual == 0x17, "phone17 request is pending before actual acceptance");
	check(runtime.beginFrame(false, error) && runtime.phoneVisualState().temporaryDialogue, "phone17 accepts deferred ordinary caption mailbox");
	check(runtime.requestVisualCommand(0xfe, error) && runtime.visualCommand(visual) && visual == 0x17, "phone close request preserves accepted diagnostic until next frame");
	check(runtime.beginFrame(false, error) && runtime.visualCommand(visual) && visual == 15 && runtime.presentationLayout().viewBands.size() == 1 && runtime.presentationLayout().viewBands[0].sourceY[0] == 256, "phone deferred close establishes actual ordinary caption base");
	check(runtime.framePresentationLayout().sourceY[1] == 96 && runtime.framePresentationLayout().viewBands.size() == 2 && runtime.framePresentationLayout().viewBands.back().sourceY[1] == 0, "old physical phone top survives FE while144 restore shadow clears");
	check(runtime.beginFrame(false, error) && runtime.framePresentationLayout().viewBands.size() == 1 && runtime.framePresentationLayout().viewBands[0].sourceY[0] == 256, "next actual publication delegates to owned ordinary caption");
	check(runtime.requestVisualCommand(0x19, error) && runtime.beginFrame(false, error) && !runtime.visualControllerBusy() && runtime.phoneVisualState().offset == 96, "phone stable portrait computes96 after mailbox acceptance");
	check(runtime.beginFrame(false, error) && runtime.framePresentationLayout().sourceY[1] == 96, "stable portrait physical publication follows computed owner");
	check(runtime.requestVisualCommand(0xfe, error) && runtime.beginFrame(false, error) && runtime.visualCommand(visual) && visual == 0 && runtime.presentationLayout().viewBands.empty() && runtime.presentationLayout().sourceY[1] == 96, "phone local close preserves source EB00 shadow in ordinary base");
	check(!runtime.requestVisualCommand(0x1c, error) && error.find("displayed palette history") != std::string::npos, "source extra phone publication requires actual displayed history");
	std::printf("scene runtime: %u checks, 0 failures\n", checks);
	return 0;
}
int runOriginalSceneProbe(const char *resourcePath, const char *bootPath, int observedActor = -1, unsigned observedRecord = 0, unsigned observedRemaining = 0, const char *outputPath = nullptr) {
	using namespace Snatcher;
	std::ifstream f(resourcePath, std::ios::binary), bootFile(bootPath, std::ios::binary);
	std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()), boot((std::istreambuf_iterator<char>(bootFile)), std::istreambuf_iterator<char>());
	if (data.empty() || boot.size() < 512)
		return 2;
	SceneRuntime scene;
	SceneLayout layout;
	SemanticTrace trace;
	trace.enable(true);
	scene.setTrace(&trace);
	std::string error;
	if (!readSceneLayoutPreset(boot.data() + 512, boot.size() - 512, kSceneTallLayout, layout, error) || !scene.configure(layout, error) || !scene.establishSceneReset(kSceneTallLayout, error) || !scene.establishFreshPalette(error) || !scene.setTransferChannel(0, error))
		return 3;
	scene.setSoundContext(false, 0);
	if (!scene.install(22, data, 4, error)) {
		std::fprintf(stderr, "install: %s\n", error.c_str());
		return 4;
	}
	std::printf("original_install actors=%zu transfers=%zu\n", scene.assets().actors.size(), scene.assets().transfers.size());
	unsigned rendered = 0, renderFailures = 0;
	bool observed = false;
	std::string firstRenderError;
	for (unsigned tick = 0; tick < 2048; ++tick) {
		if (!scene.tick(false, error)) {
			std::printf("original_scene_probe=BLOCKED tick=%u diagnostic=%s\n", tick, error.c_str());
			for (const TraceEntry &event : trace.entries())
				std::printf("event\t%u\t%u\t%s\t%u\t%u\n", event.cursor.resource, event.cursor.node, event.category.c_str(), event.a, event.b);
			return 0;
		}
		if (scene.transferBusy() && !scene.commitTransfers(error)) {
			std::printf("original_scene_probe=BLOCKED tick=%u diagnostic=%s\n", tick, error.c_str());
			return 0;
		}
		SceneImage image;
		std::string renderError;
		bool didRender = scene.render(kSceneReferenceRGB565, image, renderError);
		if (didRender)
			++rendered;
		else {
			++renderFailures;
			if (firstRenderError.empty())
				firstRenderError = renderError;
		}
		if (!observed && observedActor >= 0) {
			const AnimationState *state = scene.animation(unsigned(observedActor));
			if (state && state->recordIndex == observedRecord && state->remaining == observedRemaining) {
				if (!didRender || !outputPath)
					return 6;
				std::ofstream output(outputPath, std::ios::binary);
				if (!output)
					return 7;
				output.write(reinterpret_cast<const char *>(image.rgb.data()), image.rgb.size());
				if (!output)
					return 7;
				observed = true;
				for (unsigned c = 0; c < 64; ++c) {
					std::printf("observed_palette\t%u\t%u\n", c, scene.paletteColors()[c]);
					std::printf("observed_pending_palette\t%u\t%u\n", c, scene.pendingPaletteColors()[c]);
					std::printf("observed_visible_palette\t%u\t%u\n", c, scene.visiblePaletteColors()[c]);
				}
				for (unsigned p = 0; p < 2; ++p)
					std::printf("observed_scroll\t%u\t%d\t%d\n", p, scene.scroll().positions[p].x16, scene.scroll().positions[p].y16);
				for (unsigned a = 0; a < 64; ++a) {
					const AnimationState *state = scene.animation(a);
					if (state && scene.actor(a)->active)
						std::printf("observed_actor\t%u\t%u\t%u\t%u\t%d\t%d\t%u\n", a, state->recordIndex, state->remaining, state->frameIndex, state->x16, state->y16, scene.actor(a)->flags);
				}
				std::printf("observed_scene tick=%u actor=%u record=%u remaining=%u width=%zu height=%zu rgb_bytes=%zu\n", tick, unsigned(observedActor), observedRecord, observedRemaining, image.width, image.height, image.rgb.size());
			}
		}
		std::vector<uint16_t> effects = scene.takeEffects();
		for (uint16_t effect : effects)
			std::printf("effect\t%u\t%u\n", tick, effect);
		const ActorControlState *control = scene.actor(29);
		const AnimationState *animation = scene.animation(29);
		std::printf("actor29\t%u\t%u\t%u\t%u\t%u\n", tick, animation ? animation->recordIndex : 65535, animation ? animation->frameIndex : 65535, control->flags, control->completionFlags);
		ActorActionResult result = scene.actorAction(29, 3, error);
		if (result == kActorActionApplied) {
			std::printf("original_scene_probe=ACTOR_WAIT_COMPLETED tick=%u active=%u rendered=%u render_failures=%u first_render_error=%s\n", tick, unsigned(control->active), rendered, renderFailures, firstRenderError.c_str());
			return observedActor >= 0 && !observed ? 8 : 0;
		}
		if (result == kActorActionError)
			return 5;
	}
	std::printf("original_scene_probe=HORIZON pending_actor29=1\n");
	return 0;
}
void checkOwned(bool value, const std::string &reason) { check(value, reason.c_str()); }
int runSystemPresentationProbe(const char *path) {
	using namespace Snatcher;
	std::ifstream input(path, std::ios::binary);
	std::vector<uint8_t> sub((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
	std::string error;
	unsigned accepted = 0, frames = 0;
	for (unsigned index = 0; index < 18; ++index) {
		SceneAssets packet;
		checkOwned(parseSystemPresentationAssets(sub.data(), sub.size(), index, 4 * 1024 * 1024, packet, error) == kSceneAssetsReady, error);
		checkOwned(packet.terminated, "original system list exact terminator");
		for (unsigned position = 0; position < 18; ++position) {
			SceneRuntime runtime;
			SceneLayout layout;
			layout.width = 256;
			layout.height = 224;
			layout.columns = 32;
			layout.rows = 64;
			checkOwned(runtime.configure(layout, error) && runtime.establishSceneReset(kSceneTallLayout, error) && runtime.setPalette(std::vector<uint16_t>(128, 0), 0, error) && runtime.setTransferChannel(0, error), "system presentation fixture owner");
			runtime.establishFreshModuleDialogueContext();
			runtime.establishFreshMusicContext();
			runtime.establishBlankAssets();
			runtime.establishSceneFlags(0);
			runtime.setSoundContext(false, 0);
			runtime.establishFreshAnimationClock();
			auto original = scene({Actor{17, 0, 20, 30, {0, 0, 0, 100}}});
			checkOwned(runtime.install(42, original, 0, error), "location scene established before system overlay");
			checkOwned(runtime.installSystemPresentation(sub, index, position, error), error);
			checkOwned(runtime.actor(17)->active && runtime.assets().actors.size() == 1 && runtime.assets().actors[0].actorIndex == 17, "system overlay preserves primary location and actor source ownership");
			const size_t at = 0x144c6 - 0xd400 + position * 4;
			const int16_t x = int16_t(unsigned(sub[at]) * 256 + sub[at + 1]), y = int16_t(unsigned(sub[at + 2]) * 256 + sub[at + 3]);
			checkOwned(runtime.animation(1) && runtime.animation(1)->x16 == int32_t(x) * 65536 && runtime.animation(1)->y16 == int32_t(y) * 65536, "original typed position table applied to actor1");
			if (runtime.transferBusy())
				checkOwned(runtime.commitTransfers(error), error);
			for (unsigned tick = 0; tick < 8; ++tick) {
				checkOwned(runtime.tick(false, error), error);
				if (runtime.transferBusy())
					checkOwned(runtime.commitTransfers(error), error);
				runtime.takeEffects();
				runtime.takeMusicCommands();
				++frames;
			}
			SceneImage image;
			checkOwned(runtime.render(kSceneReferenceRGB565, image, error), error);
			checkOwned(!runtime.installSystemPresentation(sub, 18, position, error) && !runtime.installSystemPresentation(sub, index, 18, error) && runtime.actor(17)->active, "out-of-table source/position reject transactionally");
			++accepted;
		}
	}
	std::printf("system presentation source pairs=%u updates=%u checks=%u\n", accepted, frames, checks);
	return 0;
}
int runDisplayedPublisherProbe(unsigned index, unsigned oldColor, unsigned newColor) {
	using namespace Snatcher;
	if (index < 16 || index >= 64 || oldColor > 0xeee || newColor > 0xeee)
		return 2;
	SceneRuntime runtime;
	SceneLayout layout;
	layout.width = 256;
	layout.height = 224;
	layout.columns = 32;
	layout.rows = 64;
	layout.planeEnabled[0] = layout.planeEnabled[1] = false;
	layout.backdrop = uint8_t(index);
	std::vector<uint16_t> colors(128, 0);
	colors[index] = uint16_t(oldColor);
	colors[index + 64] = uint16_t(newColor);
	std::string error;
	if (!runtime.configure(layout, error) || !runtime.setPalette(colors, 0, error))
		return 3;
	runtime.establishBlankAssets();
	runtime.establishFreshModuleDialogueContext();
	if (!runtime.requestPalettePublication(1, error) || !runtime.requestVisualCommand(0x1c, error) || !runtime.beginFrame(false, error))
		return 4;
	SceneImage image;
	if (!runtime.render(kSceneReferenceRGB565, image, error))
		return 5;
	std::printf("RGB\t");
	for (uint8_t value : image.rgb)
		std::printf("%02x", value);
	std::printf("\n");
	return 0;
}
#ifdef SNATCHER_SCENE_RUNTIME_TEST_MAIN
int main(int argc, char **argv) {
	runSceneRuntimeTests();
	if (argc == 5 && std::string(argv[1]) == "--publisher")
		return runDisplayedPublisherProbe(unsigned(std::strtoul(argv[2], nullptr, 10)), unsigned(std::strtoul(argv[3], nullptr, 10)), unsigned(std::strtoul(argv[4], nullptr, 10)));
	if (argc == 3 && std::string(argv[1]) == "--system")
		return runSystemPresentationProbe(argv[2]);
	if (argc == 1)
		return 0;
	if (argc == 4 && std::string(argv[1]) == "--original")
		return runOriginalSceneProbe(argv[2], argv[3]);
	if (argc == 8 && std::string(argv[1]) == "--original") {
		unsigned actor = unsigned(std::strtoul(argv[4], nullptr, 10)), record = unsigned(std::strtoul(argv[5], nullptr, 10)), remaining = unsigned(std::strtoul(argv[6], nullptr, 10));
		if (actor >= 64 || record > 65535 || remaining > 65535)
			return 2;
		return runOriginalSceneProbe(argv[2], argv[3], int(actor), record, remaining, argv[7]);
	}
	return 2;
}
#endif
