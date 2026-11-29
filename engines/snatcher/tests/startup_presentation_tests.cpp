/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../startup_presentation.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <set>
#include <sstream>
namespace {
unsigned checks = 0;
void check(bool ok, const char *why) {
	++checks;
	if (!ok)
		throw std::runtime_error(why);
}
std::vector<uint8_t> load(const char *path) {
	std::ifstream f(path, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
} // namespace
static void mouseGeometry(const Snatcher::StartupPresenter &presenter, const Snatcher::SceneRuntime &scene, std::string &error) {
	auto targets = presenter.mouseTargets(scene, error);
	if (!error.empty())
		throw std::runtime_error(error);
	static std::set<std::string> seen;
	for (const auto &t : targets) {
		std::ostringstream row;
		row << "mouse geometry phase=" << presenter.phase() << " id=" << t.id << " x=" << t.rect.x << " y=" << t.rect.y << " w=" << t.rect.w << " h=" << t.rect.h;
		if (seen.insert(row.str()).second)
			std::printf("%s\n", row.str().c_str());
	}
}
int licenseOracle(int argc, char **argv) {
	using namespace Snatcher;
	if (argc != 6)
		return 2;
	auto main = load(argv[2]);
	std::ifstream rows(argv[3]);
	std::set<unsigned> captures;
	std::stringstream list(argv[5]);
	std::string item;
	while (std::getline(list, item, ','))
		captures.insert(unsigned(std::stoul(item)));
	StartupLicense license;
	std::string error;
	if (!license.start(main, false, error)) {
		std::fprintf(stderr, "%s\n", error.c_str());
		return 3;
	}
	unsigned frame, source, state, phase, music, module, previous = 0, differences = 0;
	while (rows >> frame >> source >> state >> phase >> music >> module) {
		if (source != previous && source > 0 && state <= 1) {
			StartupLicenseInput input;
			input.sourceFrame = source;
			input.soundDriverReady = music != 0;
			input.moduleReady = module != 0;
			input.discReady = phase >= 2;
			if (!license.tick(input, error)) {
				std::fprintf(stderr, "%s\n", error.c_str());
				return 4;
			}
			previous = source;
			if (state == 1 && license.phase() != phase)
				++differences;
		}
		if (captures.count(frame) && source > 0 && state <= 1) {
			SceneImage image;
			if (!license.render(kSceneReferenceRGB565, image, error))
				return 5;
			std::ostringstream name;
			name << argv[4] << "/native-" << frame << ".rgb";
			std::ofstream output(name.str(), std::ios::binary);
			output.write(reinterpret_cast<const char *>(image.rgb.data()), image.rgb.size());
			if (!output)
				return 6;
		}
	}
	std::printf("license source-update phase differences: %u\n", differences);
	return differences ? 7 : 0;
}

static int pcOptionsAssets(int argc, char **argv) {
	using namespace Snatcher;
	try {
		if (argc != 7)
			return 2;
		std::string error;
		auto main = load(argv[2]), d2 = load(argv[3]), d1 = load(argv[4]), d0 = load(argv[5]), sub = load(argv[6]);
		OriginalFont font;
		FontGlyph first;
		check(font.load(sub.data(), sub.size(), error) && font.glyph('S', first, error), error.c_str());
		for (bool saved : {false, true}) {
			StartupPresenter presenter;
			SceneRuntime scene;
			scene.establishFreshAnimationClock();
			StartupStorage storage;
			storage.known = storage.available = true;
			for (auto &slot : storage.slots)
				slot.known = true;
			if (saved) {
				storage.slots[0].present = storage.slots[0].metadataKnown = true;
				storage.slots[0].progression = 1;
			}
			StartupSettings retained;
			retained.controlMapping = 2;
			retained.mono = true;
			retained.compatibility.deviceFlag = true;
			retained.compatibility.anchorX = 129;
			retained.compatibility.anchorY = 255;
			check(presenter.start(main, d2, d1, d0, sub, storage, true, &retained, error), error.c_str());
			StartupFrame frame;
			unsigned stage = 0, tick = 0, pcFrames = 0;
			bool finished = false;
			for (; tick < 1400 && !finished; ++tick) {
				frame.pressed = 0;
				frame.sourceFrame = tick;
				frame.soundDriverReady = true;
				if (presenter.phase() == kStartupNativeTitleReady || presenter.phase() == kStartupNativeLoadPoll)
					frame.pressed = 0x80;
				if (presenter.pendingLoadSlot())
					check(presenter.acknowledgeLoad(1, retained, error), error.c_str());
				if (presenter.phase() == kStartupNativeOptionsPoll) {
					auto targets = presenter.mouseTargets(scene, error);
					check(targets.size() == 3 && targets[0].id == 1 && targets[1].id == 2 && targets[2].id == 4, "PC targets contain only Controls Sound Continue");
					check(targets[0].rect.contains(40, 72) && !targets[0].rect.contains(23, 72) && targets[1].rect.contains(40, 112) && targets[2].rect.contains(40, 152), "PC options target geometry agrees with displayed labels");
					check(!presenter.mouseSelect(0, scene, error) && !presenter.mouseSelect(3, scene, error), "opaque hardware flags cannot reveal excluded UI");
					if (stage == 0) {
						check(presenter.mouseSelect(1, scene, error), error.c_str());
						frame.pressed = 8;
					} else if (stage == 2) {
						check(presenter.mouseSelect(2, scene, error), error.c_str());
						frame.pressed = 8;
					} else if (stage == 4) {
						check(presenter.mouseSelect(4, scene, error), error.c_str());
						frame.pressed = 0x80;
					}
					++stage;
				}
				check(presenter.tick(frame, scene, error), error.c_str());
				auto tracks = presenter.takeTracks();
				if (!tracks.empty()) {
					frame.cdKnown = true;
					frame.cdTrack = tracks.back();
					frame.cdClock = 0;
				}
				presenter.takeFm();
				presenter.takePcm();
				SceneImage image;
				check(presenter.render(scene, kSceneReferenceRGB565, image, error), error.c_str());
				if (presenter.phase() == kStartupNativeOptionsPaint || presenter.phase() == kStartupNativeOptionsPoll) {
					++pcFrames;
					check(image.width == 256 && image.height == 224 && image.rgb.size() == 256 * 224 * 3, "complete native options view");
					for (unsigned row = 0; row < 8; ++row)
						for (unsigned column = 0; column < std::min(8u, unsigned(first.advance)); ++column)
							check(image.indexed[(24 + row) * 256 + 40 + column] == ((first.rows[row] & (128u >> column)) ? 1 : 0), "PC title is independently verified original-font raster");
				}
				finished = saved ? presenter.loaded() : presenter.phase() == kStartupNativeCinematicFirst;
			}
			StartupSettings actual;
			check(finished && stage == 5 && pcFrames >= 24 && presenter.settings(actual, error), "ordinary PC options reaches original selected continuation");
			check(actual.controlMapping == 3 && !actual.mono && actual.compatibility.deviceFlag && actual.compatibility.anchorX == 129 && actual.compatibility.anchorY == 255, "settings change without erasing opaque historical header");
			std::printf("PC options assets saved=%u workers=%u pcframes=%u\n", unsigned(saved), tick, pcFrames);
		}
		std::printf("PC options actual-resource contracts: %u checks,0 failures; native replacement UI, no original-game pixel-equivalence claim\n", checks);
		return 0;
	} catch (const std::exception &e) {
		std::fprintf(stderr, "PC options assets failure: %s\n", e.what());
		return 1;
	}
}
static int rowHandoffAssets(int argc, char **argv) {
	using namespace Snatcher;
	try {
		if (argc != 7)
			return 2;
		std::string error;
		auto main = load(argv[2]), d2 = load(argv[3]), d1 = load(argv[4]), d0 = load(argv[5]), sub = load(argv[6]);
		StartupPresenter presenter;
		SceneRuntime scene;
		scene.establishFreshAnimationClock();
		check(presenter.start(main, d2, d1, d0, sub, false, error), error.c_str());
		StartupFrame frame;
		frame.soundDriverReady = true;
		unsigned updates = 0;
		while (updates < 2000 && presenter.phase() == kStartupNativeLicense) {
			frame.sourceFrame = updates++;
			check(presenter.tick(frame, scene, error), error.c_str());
		}
		check(presenter.phase() == kStartupNativeTitleMusic, "stop at actual completed-license row handoff, before title/gameplay");
		check(scene.requestVisualCommand(3, error) && scene.beginFrame(false, error, updates), error.c_str());
		SceneImage image;
		check(scene.render(kSceneReferenceRGB565, image, error) && image.width == 256 && image.height == 224, "actual startup handoff establishes complete source row history");
		SceneLayout layout = scene.presentationLayout();
		scene.resetForModule();
		check(scene.configure(layout, error) && scene.establishSceneReset(kSceneTallLayout, error), "actual module caller preserves displayed row owner");
		scene.establishFreshModuleDialogueContext();
		check(scene.requestVisualCommand(3, error) && scene.beginFrame(false, error, updates + 1) && scene.render(kSceneReferenceRGB565, image, error), "inherited source rows survive module CPU reset");
		std::printf("Startup row handoff: %u checks,0 failures; %u source updates; stopped before title\n", checks, updates);
		return 0;
	} catch (const std::exception &e) {
		std::fprintf(stderr, "startup row handoff: %s\n", e.what());
		return 1;
	}
}
int main(int argc, char **argv) {
	if (argc > 1 && std::string(argv[1]) == "--row-handoff")
		return rowHandoffAssets(argc, argv);
	if (argc > 1 && std::string(argv[1]) == "--pc-options-assets")
		return pcOptionsAssets(argc, argv);
	if (argc > 1 && std::string(argv[1]) == "--license-oracle")
		return licenseOracle(argc, argv);
	using namespace Snatcher;
	try {
		std::string error;
		StartupOptions options;
		StartupOptionsUpdate update;
		StartupSettings settings;
		check(!options.settings(settings, error) && !options.poll(0, update, error), "unowned settings rejected");
		options.establishFresh();
		check(options.row() == 1 && options.settings(settings, error) && settings.controlMapping == 0 && !settings.mono, "PC options begin at actual controls, without device mode");
		check(!options.select(0, error) && !options.select(3, error) && !options.select(5, error) && options.row() == 1, "hardware-only rows cannot be selected");
		check(options.poll(2, update, error) && options.row() == 2, "Down selects sound");
		check(options.poll(0, update, error) && options.poll(2, update, error) && options.row() == 4, "Down skips calibration row");
		check(options.poll(0, update, error) && options.poll(2, update, error) && options.row() == 1, "Down wraps over excluded device row");
		check(options.poll(1, update, error) && options.row() == 4, "Up wraps among PC settings only");
		check(options.poll(0x10, update, error) && update.action == kStartupOptionsExit && update.pcmCommands == std::vector<uint16_t>{0x38}, "Continue keeps original quit click and continuation action");
		check(options.select(1, error) && options.poll(0, update, error), "mapping owner selected");
		for (unsigned i = 0; i < 6; ++i) {
			check(options.poll(8, update, error) && options.settings(settings, error) && settings.controlMapping == (i + 1) % 6, "all six original mapping variants remain");
			check(options.poll(8, update, error) && options.settings(settings, error) && settings.controlMapping == (i + 1) % 6, "identical pressed mapping pulse suppressed");
			check(options.poll(0, update, error), "released mapping pulse");
		}
		settings.controlMapping = 5;
		settings.compatibility.deviceFlag = true;
		settings.compatibility.anchorX = 129;
		settings.compatibility.anchorY = 255;
		check(options.restoreVerified(settings, error) && options.poll(12, update, error) && options.settings(settings, error) && settings.controlMapping == 5, "original Right wrap then Left order preserved");
		check(options.select(2, error) && options.poll(0, update, error) && options.poll(4, update, error) && update.fmCommands == std::vector<uint16_t>{0xf3} && update.pcmCommands == std::vector<uint16_t>{0xfc}, "mono still owns actual FM and PCM commands");
		check(options.poll(0, update, error) && options.poll(8, update, error) && update.fmCommands == std::vector<uint16_t>{0xf4} && update.pcmCommands == std::vector<uint16_t>{0xfd}, "stereo owner restored");
		check(options.settings(settings, error) && settings.compatibility.deviceFlag && settings.compatibility.anchorX == 129 && settings.compatibility.anchorY == 255, "UI never interprets or erases opaque legacy fields");
		settings.controlMapping = 6;
		check(!options.restoreVerified(settings, error), "bad mapping remains invalid");
		StartupStorage storage;
		StartupSaveSelector selector;
		StartupSlotAction slotAction;
		check(!validateStartupStorage(storage, error) && !selector.poll(0, slotAction, error), "unknown storage and selector remain guarded");
		StartupStorage unavailable;
		unavailable.known = true;
		check(validateStartupStorage(unavailable, error) && !selector.start(unavailable, error), "known unavailable backend cannot offer unknown slots");
		unavailable.slots[0].present = true;
		check(!validateStartupStorage(unavailable, error) && !selector.start(unavailable, error), "unknown occupied backing flag cannot fabricate Continue");
		unavailable.slots[0].present = false;
		unavailable.slots[0].metadataKnown = true;
		check(!validateStartupStorage(unavailable, error), "unknown slot cannot carry known metadata");
		storage.known = storage.available = true;
		for (StartupSavedSlot &slot : storage.slots)
			slot.known = true;
		check(validateStartupStorage(storage, error) && !selector.start(storage, error), "known empty backend cannot offer Continue");
		for (unsigned mask = 1; mask < 16; ++mask) {
			for (unsigned i = 0; i < 4; ++i) {
				storage.slots[i].present = (mask & (1u << i)) != 0;
				storage.slots[i].metadataKnown = storage.slots[i].present;
				storage.slots[i].counter = 99;
				storage.slots[i].hours = 99;
				storage.slots[i].minutes = 59;
				storage.slots[i].progression = 2;
			}
			check(selector.start(storage, error), "all fifteen actual presence combinations start");
			unsigned first = 0;
			while (!(mask & (1u << first)))
				++first;
			check(selector.selectedSlot() == first + 1, "source scan selects lowest occupied slot");
			unsigned expected = first;
			for (unsigned step = 0; step < 8; ++step) {
				do {
					expected = (expected + 1) & 3;
				} while (!(mask & (1u << expected)));
				check(selector.poll(0, slotAction, error) && selector.poll(2, slotAction, error) && selector.selectedSlot() == expected + 1, "Down wraps only through present slots");
			}
			check(selector.poll(0, slotAction, error) && selector.poll(0x90, slotAction, error) && slotAction == kStartupSlotRead, "source Start has priority over cancellation");
			check(selector.poll(0x90, slotAction, error) && slotAction == kStartupSlotNone, "identical held mask suppressed");
			check(selector.poll(0, slotAction, error) && selector.poll(0x10, slotAction, error) && slotAction == kStartupSlotCancel, "source B cancels without read");
		}
		std::vector<uint8_t> slotMap(2048, 0xaa);
		check(decorateStartupSlotMap(slotMap, storage, error) && slotMap[0x256] == 0x45 && slotMap[0x257] == 0x92 && slotMap[0x1ee] == 0x45 && slotMap[0x1ef] == 0x9a, "source hours digit and Act3 tiles");
		storage.slots[0].present = storage.slots[0].metadataKnown = false;
		check(decorateStartupSlotMap(slotMap, storage, error) && slotMap[0x257] == 0x9c && slotMap[0x29f] == 0xa5, "empty source NO DATA tile catalog");
		storage.slots[1].minutes = 60;
		auto unchanged = slotMap;
		check(!decorateStartupSlotMap(slotMap, storage, error) && slotMap == unchanged, "invalid metadata preserves canvas transactionally");
		storage.slots[1].minutes = 59;
		storage.slots[1].metadataKnown = false;
		check(!validateStartupStorage(storage, error), "occupied unreadable metadata cannot become fake zeroes");
		AnimationPlayer animation;
		const uint8_t seq[] = {1, 0, 0, 3, 2, 0, 0, 1, 3, 0, 0, 1, 4, 0, 0, 1};
		check(animation.start(seq, sizeof(seq), 0, 0, 0, error) && animation.tick(error) == kAnimationFrame, "animation selection setup");
		check(animation.selectRecord(2, error) && animation.state().remaining == 3 && animation.tick(error) == kAnimationFrame && animation.state().frameIndex == 1 && animation.tick(error) == kAnimationFrame && animation.tick(error) == kAnimationFrame && animation.state().frameIndex == 4, "record write preserves duration then advances selected cursor");
		check(!animation.selectRecord(4, error), "record selection bounded");
		const uint8_t prefix[] = {0, 0, 0, 0};
		std::vector<uint8_t> decoded;
		size_t used = 0;
		check(!decodeGraphics(prefix, sizeof(prefix), 2, 32, decoded, used, error), "strict graphics still require end marker");
		check(decodeGraphics(prefix, sizeof(prefix), 2, 32, decoded, used, error, true) && decoded.size() == 2 && decoded[0] == 0 && decoded[1] == 0 && used == 3, "explicit source copy prefix ends at actual extent");
		check(!decodeGraphics(prefix, 2, 2, 32, decoded, used, error, true), "truncated prefix never fabricates blank data");
		SceneRenderer clip;
		SceneLayout clipped;
		clipped.width = 8;
		clipped.height = 16;
		clipped.columns = clipped.rows = 32;
		SceneViewBand off;
		off.firstRow = 8;
		off.displayEnabled = false;
		clipped.viewBands.push_back(off);
		std::vector<uint16_t> colors(128, 0xeee);
		check(clip.configure(clipped, error) && clip.establishSceneReset(kSceneTallLayout, error) && clip.setPalette(colors, 0, error), "source flash clip setup");
		SceneImage clippedImage;
		check(clip.render({}, kSceneRGB888, clippedImage, error) && clippedImage.rgb[0] == 238 && clippedImage.rgb[8 * 8 * 3] == 0, "disabled semantic band is black independent of backdrop palette");
		if (argc >= 4) {
			auto d2 = load(argv[1]), d1 = load(argv[2]), d0 = load(argv[3]);
			for (unsigned k = 0; k < 3; ++k)
				for (unsigned step = 0; step < startupPaintSteps(StartupPaintKind(k)); ++step) {
					std::vector<SceneGraphicsTask> tasks;
					check(readStartupPaint(d2, StartupPaintKind(k), step, tasks, error), error.c_str());
					check(tasks.size() == ((k < 2 && step) ? 2 : 1), "source paint fanout");
				}
			for (unsigned resource = 2; resource <= 3; ++resource) {
				StartupCinematic cinema;
				StartupCinematicEvent event, old;
				check(cinema.start(resource, resource == 2 ? d0 : d1, error), error.c_str());
				check(cinema.poll(false, 0, 0, false, event, error) && event.action == kStartupCinematicTrack && event.value == (resource == 2 ? 5 : 3), "real initial track");
				old = event;
				check(cinema.complete(event, error) && !cinema.complete(old, error), "track start acknowledgement exactly once");
				check(cinema.poll(false, event.value, 0, false, event, error) && event.action == kStartupCinematicNone && cinema.index() == 0, "unknown clock cannot advance");
				unsigned track = resource == 2 ? 5 : 3;
				for (unsigned budget = 0; budget < 100 && !cinema.finished(); ++budget) {
					check(cinema.poll(true, track, 0xffffffff, false, event, error), error.c_str());
					if (event.action == kStartupCinematicNone)
						continue;
					if (event.action == kStartupCinematicTrack)
						track = event.value;
					check(cinema.complete(event, error), error.c_str());
				}
				check(cinema.finished(), "entire original table has semantic owner");
			}
		}
		if (argc >= 5) {
			auto main = load(argv[4]);
			StartupLicense license;
			StartupLicenseInput input;
			SceneImage image;
			check(license.start(main, false, error), error.c_str());
			check(license.takeMusicCommands().size() == 1, "source preparation music stop");
			for (unsigned frame = 0; frame < 500; ++frame) {
				input.sourceFrame = frame;
				check(license.tick(input, error), error.c_str());
				check(license.render(kSceneReferenceRGB565, image, error), error.c_str());
			}
			check(license.phase() == 1 && !license.finished(), "license waits on actual platform prerequisites past180updates");
			input.discReady = input.soundDriverReady = input.moduleReady = true;
			for (unsigned frame = 500; frame < 2000 && !license.finished(); ++frame) {
				input.sourceFrame = frame;
				check(license.tick(input, error), error.c_str());
				check(license.render(kSceneReferenceRGB565, image, error), error.c_str());
			}
			check(license.finished(), "all original game logo phases render and complete");
			check(license.start(main, true, error), "known prior presentation can take source abbreviated path");
			for (unsigned frame = 0; frame < 9; ++frame) {
				input.sourceFrame = frame;
				check(license.tick(input, error), error.c_str());
			}
			check(license.phase() >= 2, "prior presentation bypasses legal text only through explicit owner");
			input.startPressed = true;
			check(license.tick(input, error) && license.finished(), "source Start skip afterphase2");
		}
		if (argc >= 6) {
			auto main = load(argv[4]), d2 = load(argv[1]), d1 = load(argv[2]), d0 = load(argv[3]), sub = load(argv[5]);
			StartupPresenter presenter;
			SceneRuntime scene;
			scene.establishFreshAnimationClock();
			StartupFrame frame;
			SceneImage image;
			check(presenter.start(main, d2, d1, d0, sub, false, error), error.c_str());
			unsigned optionsStage = 0;
			bool sawTitle = false, sawOptions = false, sawCinema = false, queuedClockChecked = false;
			for (unsigned tick = 0; tick < 2200 && !presenter.finished(); ++tick) {
				frame.sourceFrame = tick;
				frame.soundDriverReady = true;
				frame.pressed = 0;
				if (presenter.phase() == kStartupNativeTitleReady) {
					mouseGeometry(presenter, scene, error);
					auto mouse = presenter.mouseTargets(scene, error);
					check(!mouse.empty() && error.empty(), "title uses owned actor geometry");
					sawTitle = true;
					frame.pressed = 0x80;
				}
				if (presenter.phase() == kStartupNativeOptionsPoll) {
					mouseGeometry(presenter, scene, error);
					auto mouse = presenter.mouseTargets(scene, error);
					check(mouse.size() == 3 && error.empty(), "options expose three enabled owned rows");
					sawOptions = true;
					if (optionsStage == 0)
						frame.pressed = 8;
					if (optionsStage == 1)
						frame.pressed = 0;
					if (optionsStage == 2)
						frame.pressed = 0x80;
					++optionsStage;
				}
				if (presenter.phase() == kStartupNativeCinematicFirst) {
					sawCinema = true;
					if (presenter.phase() == kStartupNativeCinematicFirst && tick % 3 == 0)
						frame.pressed = 0x80;
				}
				bool queuedClockVisit = false;
				uint16_t priorClock = scene.animationClock().sourceTicks;
				if (!queuedClockChecked && presenter.phase() == kStartupNativeTitleDelay && !scene.graphicsServiceBusy()) {
					SceneGraphicsTask pending;
					pending.flags = 1;
					for (unsigned n = 0; n < 4; ++n) {
						GraphicsTransfer transfer;
						transfer.recordOffset = transfer.sourceOffset = transfer.encodedEnd = 0;
						transfer.destination = uint16_t(0xf800 + n * 32);
						transfer.delay = 0;
						pending.transfers.push_back(transfer);
						pending.stagingOffsets.push_back(0);
						pending.copyLengths.push_back(32);
						pending.stagingSources.push_back(std::vector<uint8_t>(32, 0));
					}
					check(scene.queueGraphicsTasks({pending}, error), error.c_str());
					queuedClockVisit = true;
					queuedClockChecked = true;
				}
				check(presenter.tick(frame, scene, error), error.c_str());
				if (queuedClockVisit)
					check(scene.animationClock().sourceTicks == uint16_t(priorClock + 1) && scene.pendingGraphicsTasks(), "queued graphics programs do not suppress the source startup coordinator");
				auto tracks = presenter.takeTracks();
				if (!tracks.empty()) {
					frame.cdKnown = true;
					frame.cdTrack = tracks.back();
					frame.cdClock = 0;
				}
				presenter.takeFm();
				presenter.takePcm();
				check(presenter.render(scene, kSceneReferenceRGB565, image, error), error.c_str());
			}
			check(sawTitle && sawOptions && sawCinema && presenter.finished() && queuedClockChecked, "actual native assets title options cinematic and owned skip reach terminal");
			check(presenter.settings(settings, error) && settings.controlMapping == 1, "chosen options persist through actual intro skip");
		}
		if (argc >= 6) {
			auto main = load(argv[4]), d2 = load(argv[1]), d1 = load(argv[2]), d0 = load(argv[3]), sub = load(argv[5]);
			StartupStorage backend;
			backend.known = backend.available = true;
			for (unsigned i = 0; i < 4; ++i) {
				backend.slots[i].known = true;
				backend.slots[i].present = backend.slots[i].metadataKnown = (i == 0 || i == 2);
				backend.slots[i].hours = 1;
				backend.slots[i].minutes = 31;
				backend.slots[i].counter = 1;
			}
			StartupSettings retained;
			retained.controlMapping = 2;
			retained.mono = true;
			for (unsigned cancelled = 0; cancelled < 2; ++cancelled) {
				StartupPresenter presenter;
				SceneRuntime scene;
				scene.establishFreshAnimationClock();
				StartupFrame frame;
				SceneImage image;
				check(presenter.start(main, d2, d1, d0, sub, backend, true, &retained, error), error.c_str());
				bool sawLoad = false, sawOptions = false, sawPending = false, sawReturn = false;
				unsigned selectorInputs = 0;
				for (unsigned tick = 0; tick < 2600 && !presenter.loaded(); ++tick) {
					frame.sourceFrame = tick;
					frame.soundDriverReady = true;
					frame.pressed = 0;
					if (presenter.phase() == kStartupNativeLicense && tick % 11 == 0)
						frame.pressed = 0x80;
					if (presenter.phase() == kStartupNativeTitleReady) {
						mouseGeometry(presenter, scene, error);
						auto titleTargets = presenter.mouseTargets(scene, error);
						check(titleTargets.size() == 2 && !titleTargets[0].rect.contains(titleTargets[1].rect.x, titleTargets[1].rect.y) && !titleTargets[1].rect.contains(titleTargets[0].rect.x, titleTargets[0].rect.y), "saved title exposes disjoint original rows");
						if (sawLoad && cancelled) {
							sawReturn = true;
							break;
						}
						check(presenter.continueSelected(), "saved title initially selects original Continue");
						frame.pressed = 0x80;
					}
					if (presenter.phase() == kStartupNativeLoadPoll) {
						mouseGeometry(presenter, scene, error);
						auto targets = presenter.mouseTargets(scene, error);
						check(targets.size() == 2 && targets[0].id == 1 && targets[1].id == 3, "only occupied original slots are mouse targets");
						sawLoad = true;
						if (selectorInputs == 0)
							frame.pressed = 2;
						else if (selectorInputs == 2)
							frame.pressed = cancelled ? 0x10 : 0x80;
						++selectorInputs;
					}
					if (presenter.pendingLoadSlot()) {
						sawPending = true;
						check(presenter.pendingLoadSlot() == 3, "actual selector request names selected occupied slot3");
						check(!presenter.acknowledgeLoad(1, retained, error), "wrong-slot read completion rejected");
						check(presenter.acknowledgeLoad(3, retained, error) && !presenter.acknowledgeLoad(3, retained, error), "verified settings acknowledgement exactly once");
					}
					if (presenter.phase() == kStartupNativeOptionsPoll) {
						mouseGeometry(presenter, scene, error);
						auto mouse = presenter.mouseTargets(scene, error);
						check(mouse.size() == 3 && error.empty(), "options expose three enabled owned rows");
						sawOptions = true;
						frame.pressed = 0x80;
					}
					check(presenter.tick(frame, scene, error), error.c_str());
					auto tracks = presenter.takeTracks();
					if (!tracks.empty()) {
						frame.cdKnown = true;
						frame.cdTrack = tracks.back();
						frame.cdClock = 0;
					}
					presenter.takeFm();
					presenter.takePcm();
					check(presenter.render(scene, kSceneReferenceRGB565, image, error), error.c_str());
					check(presenter.phase() != kStartupNativeCinematicFirst, "loaded records bypass new-game cinematic only after real Options exit");
				}
				if (cancelled)
					check(sawLoad && sawReturn && !sawPending && !sawOptions && !presenter.loaded(), "source panel cancellation closes and restores saved title without read");
				else
					check(sawLoad && sawPending && sawOptions && presenter.loaded() && presenter.loadedSlot() == 3 && !presenter.finished(), "load read/close/options/fade reaches distinct saved reconstruction boundary");
				check(presenter.settings(settings, error) && settings.controlMapping == 2 && settings.mono, "return and loaded Options preserve verified policy settings");
			}
		}
		options.establishFresh();
		check(options.select(2, error) && options.row() == 2, "mouse selects direct options row");
		check(!options.select(3, error) && options.row() == 2, "mouse rejects excluded hardware row");
		check(!options.select(0, error), "mouse rejects excluded device row");
		check(!options.select(5, error), "mouse rejects outside options");
		for (unsigned i = 0; i < 4; ++i) {
			storage.slots[i].known = true;
			storage.slots[i].present = storage.slots[i].metadataKnown = (i == 2);
			storage.slots[i].counter = storage.slots[i].hours = storage.slots[i].minutes = storage.slots[i].progression = 0;
		}
		storage.known = storage.available = true;
		check(selector.start(storage, error) && selector.select(3, error) && selector.selectedSlot() == 3, "mouse selects occupied slot identity");
		check(!selector.select(1, error) && selector.selectedSlot() == 3, "mouse rejects empty slot");
		check(!selector.select(0, error) && !selector.select(5, error), "mouse rejects outside slot identities");
		StartupOptions pulses;
		check(!pulses.mouseActionReady(8), "unowned options never ready for mouse pulse");
		pulses.establishFresh();
		check(pulses.select(1, error) && pulses.mouseActionReady(8), "fresh mapping pulse ready");
		check(pulses.poll(8, update, error) && !pulses.mouseActionReady(8) && !pulses.mouseActionReady(8), "read-only pulse readiness retains original same-mask barrier");
		check(pulses.poll(8, update, error) && pulses.settings(settings, error) && settings.controlMapping == 1, "readiness observation does not change keyboard duplicate suppression");
		check(pulses.poll(0, update, error) && pulses.mouseActionReady(8), "normal zero source poll rearms pulse");
		check(pulses.poll(8, update, error) && pulses.settings(settings, error) && settings.controlMapping == 2, "next source pulse applies once after zero");
		StartupSaveSelector slotPulses;
		check(!slotPulses.mouseActionReady(8) && slotPulses.start(storage, error) && slotPulses.mouseActionReady(8), "slot readiness requires original owner");
		check(slotPulses.poll(8, slotAction, error) && !slotPulses.mouseActionReady(8) && slotAction == kStartupSlotNone, "slot same-mask barrier exposed without inventing an action");
		check(slotPulses.poll(0, slotAction, error) && slotPulses.mouseActionReady(8), "slot zero poll rearms source mask");
		StartupPresenter dormant;
		check(!dormant.mouseActionReady(128), "no facade pulse outside actionable startup phase");
		std::printf("startup presentation: %u checks, 0 failures\n", checks);
		return 0;
	} catch (const std::exception &e) {
		std::fprintf(stderr, "startup presentation failure: %s\n", e.what());
		return 1;
	}
}
