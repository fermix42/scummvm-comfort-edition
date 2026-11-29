/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../scene_runtime.h"
#include <cstdio>
#include <cstdlib>
using namespace Snatcher;
static unsigned checks = 0;
static void check(bool value, const char *label) {
	++checks;
	if (!value) {
		std::fprintf(stderr, "Secondary publication failure: %s\n", label);
		std::exit(1);
	}
}
int main() {
	std::string error;
	SceneRuntime scene;
	SceneLayout layout;
	layout.width = 256;
	layout.height = 224;
	layout.columns = 32;
	layout.rows = 64;
	layout.planeEnabled[1] = false;
	check(scene.configure(layout, error) && scene.establishSceneReset(kSceneTallLayout, error), "complete tall source layout");
	scene.establishBlankAssets();
	scene.establishFreshModuleDialogueContext();
	std::vector<uint16_t> palette(128, 0);
	palette[1] = 0xeee;
	palette[2] = 0x00e;
	check(scene.setPalette(palette, 0, error), "canonical fixture palette");
	GraphicsTransfer pattern;
	pattern.destination = 32;
	pattern.decoded.assign(64, 0x11);
	for (unsigned i = 32; i < 64; ++i)
		pattern.decoded[i] = 0x22;
	check(scene.applyTransfer(pattern, error) && scene.fillPlaneCells(0, 0, 0, 32, 32, 1, error) && scene.fillPlaneCells(0, 0, 32, 32, 32, 2, error), "distinct original-format plane rows");
	check(scene.requestVisualCommand(15, error), "primary ordinary text window");
	SceneImage before, after;
	check(scene.render(kSceneReferenceRGB565, before, error) && before.indexed.size() == 256 * 224 && before.indexed[0] == 1 && before.indexed[256 * 144] == 2, "complete source-equivalent split raster");
	uint8_t primary;
	for (unsigned command : {0u, 1u, 2u, 0x101u}) {
		check(scene.requestVisualCommand(uint16_t(command), error), "source secondary argument and low-byte semantics");
		check(scene.visualCommand(primary) && primary == 15 && !scene.visualBusy(), "secondary cannot replace primary caption owner");
		check(scene.render(kSceneReferenceRGB565, after, error) && after.indexed == before.indexed && after.rgb == before.rgb, "zero differing full canonical pixels on secondary admission");
		check(scene.scroll().nextMode == (uint8_t(command) == 1 ? kScrollAbsolute : kScrollRelative), "absolute versus relative semantic marker");
	}
	check(scene.queueScrollPosition(0, kScrollX, 5, error) && scene.requestVisualCommand(1, error) && scene.updateObjects(false, error) && scene.scroll().positions[0].x16 == 5 * 65536, "absolute source request consumed by actual worker");
	check(scene.queueScrollPosition(0, kScrollX, 3, error) && scene.requestVisualCommand(2, error) && scene.updateObjects(false, error) && scene.scroll().positions[0].x16 == 8 * 65536, "relative source request adds rather than replaces");
	check(scene.requestVisualCommand(0, error) && scene.queueScrollPosition(0, kScrollX, 9, error) && scene.updateObjects(false, error) && scene.scroll().positions[0].x16 == 8 * 65536, "zero stops producer without erasing displayed position");
	check(scene.requestVisualCommand(2, error) && scene.updateObjects(false, error) && scene.scroll().positions[0].x16 == 17 * 65536, "restart consumes retained pending displacement");
	check(scene.requestVisualCommand(13, error) && scene.visualBusy(), "primary animated menu owner");
	const auto threshold = scene.presentationLayout().viewBands;
	check(scene.requestVisualCommand(1, error) && scene.visualBusy() && scene.visualCommand(primary) && primary == 13 && scene.presentationLayout().viewBands.size() == threshold.size(), "secondary does not complete a primary transition");
	check(scene.beginFrame(true, error) && scene.visualBusy(), "pause retains actual primary transition");
	SceneRuntime phone;
	check(phone.configure(layout, error), "phone layout");
	phone.establishFreshModuleDialogueContext();
	check(phone.requestVisualCommand(0x17, error), "pending primary phone request");
	uint8_t pending;
	check(phone.requestVisualCommand(2, error) && phone.pendingPhoneRequest(pending) && pending == 0x17, "secondary preserves unaccepted primary mailbox");
	check(phone.beginFrame(false, error) && phone.phoneVisualState().mode == 0x17 && phone.visualCommand(primary) && primary == 0x17, "actual next frame consumes the preserved phone request");
	std::printf("Secondary publication: %u checks,0 failures; complete256x224 canonical fixture equality\n", checks);
	return 0;
}
