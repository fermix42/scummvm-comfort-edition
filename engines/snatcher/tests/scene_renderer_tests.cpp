/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../scene_renderer.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
namespace {
unsigned checks;
void check(bool v, const char *why) {
	++checks;
	if (!v) {
		std::fprintf(stderr, "FAIL: %s\n", why);
		throw std::runtime_error(why);
	}
}
Snatcher::GraphicsTransfer transfer(unsigned destination, const std::vector<uint8_t> &bytes) {
	Snatcher::GraphicsTransfer t;
	t.destination = uint16_t(destination);
	t.delay = 0;
	t.decoded = bytes;
	return t;
}
std::vector<uint8_t> bytes(const char *p) {
	std::ifstream in(p, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
} // namespace
int runSceneRendererTests() {
	using namespace Snatcher;
	checks = 0;
	std::string e;
	SceneRenderer scene;
	SceneImage image;
	SceneLayout layout;
	layout.width = 8;
	layout.height = 8;
	layout.columns = layout.rows = 32;
	std::vector<PlacedPiece> actors;
	check(!scene.render(actors, kSceneRGB888, image, e) && image.rgb.empty(), "unknown scene ownership rejects");
	check(scene.configure(layout, e), "explicit bounded layout");
	check(!scene.render(actors, kSceneRGB888, image, e), "palette inheritance required");
	std::vector<uint16_t> palette(128);
	for (unsigned i = 0; i < 64; ++i)
		palette[i] = uint16_t(((i & 7) << 1) | (((i >> 3) & 7) << 5));
	check(scene.setPalette(palette, 0, e), "explicit palette bank");
	check(!scene.render(actors, kSceneRGB888, image, e), "unknown inherited map rejected");
	scene.establishBlankAssets();
	check(scene.render(actors, kSceneRGB888, image, e) && image.indexed[0] == 0, "source-owned blank reset fixture");
	for (unsigned tile = 1; tile <= 4; ++tile)
		check(scene.applyTransfer(transfer(tile * 32, std::vector<uint8_t>(32, uint8_t(tile * 17))), e), "pattern resource allocation");
	for (unsigned priority = 0; priority < 8; ++priority) {
		std::vector<uint8_t> a(64, 0), b(64, 0);
		uint16_t aa = uint16_t(1 | ((priority & 1) ? 0x8000 : 0)), bb = uint16_t(2 | ((priority & 2) ? 0x8000 : 0));
		a[0] = uint8_t(aa >> 8);
		a[1] = uint8_t(aa);
		b[0] = uint8_t(bb >> 8);
		b[1] = uint8_t(bb);
		check(scene.applyTransfer(transfer(0xe000, a), e) && scene.applyTransfer(transfer(0xc000, b), e), "plane packets");
		actors.assign(1, PlacedPiece{0, 0, 8, 8, uint16_t(3 | ((priority & 4) ? 0x8000 : 0))});
		check(scene.render(actors, kSceneRGB888, image, e), "priority compose");
		uint8_t expected = (priority & 4) ? 3 : (priority & 1) ? 1
											: (priority & 2)   ? 2
															   : 3;
		check(image.indexed[0] == expected, "two-plane actor priority");
	}
	actors = {PlacedPiece{0, 0, 8, 8, 3}, PlacedPiece{0, 0, 8, 8, 0x8004}};
	check(scene.render(actors, kSceneRGB888, image, e) && image.indexed[0] == 1, "earlier low sprite owns pixel before high sprite then plane priority");
	scene.establishBlankAssets();
	check(scene.applyTransfer(transfer(32, std::vector<uint8_t>(32, 0x11)), e), "reset pattern fixture");
	actors.assign(64, PlacedPiece{1000, 1000, 8, 8, 1});
	actors.push_back(PlacedPiece{0, 0, 8, 8, 1});
	check(scene.render(actors, kSceneRGB888, image, e) && image.submittedPieces == 64 && image.spriteLimitReached && image.indexed[0] == 0, "global piece budget original clipping is explicit");
	// EDA6/EDB4 origin addition feeds the game's nine-bit sprite position fields.
	// Equal encoded positions must produce identical complete indexed/RGB images.
	SceneImage origin;
	check(scene.render({PlacedPiece{0, 0, 8, 8, 1}}, kSceneRGB888, origin, e) && origin.indexed == std::vector<uint8_t>(64, 1), "ordinary sprite baseline");
	for (int coordinate : {-24576, -1024, -512, 512, 1024, 32768}) {
		check(scene.render({PlacedPiece{coordinate, coordinate, 8, 8, 1}}, kSceneRGB888, image, e) && image.indexed == origin.indexed && image.rgb == origin.rgb, "higher position-word bits do not create offscreen distance");
	}
	check(scene.render({PlacedPiece{513, 513, 8, 8, 1}}, kSceneRGB888, image, e), "wrapped nonzero coordinate");
	for (unsigned y = 0; y < 8; ++y)
		for (unsigned x = 0; x < 8; ++x)
			check(image.indexed[y * 8 + x] == (x && y ? 1 : 0), "wrapped origin preserves exact clipping and transparent border");
	check(scene.render({PlacedPiece{384, 384, 8, 8, 1}}, kSceneRGB888, image, e) && image.indexed == std::vector<uint8_t>(64, 0), "encoded zero coordinate remains outside visible origin");
	check(scene.render({PlacedPiece{-513, -513, 8, 8, 1}}, kSceneRGB888, image, e), "negative coordinate wraps before clipping");
	for (unsigned y = 0; y < 8; ++y)
		for (unsigned x = 0; x < 8; ++x)
			check(image.indexed[y * 8 + x] == (x < 7 && y < 7 ? 1 : 0), "negative wrap retains seven visible rows and columns");
	check(scene.applyTransfer(transfer(64, std::vector<uint8_t>(32, 0x22)), e) && scene.render({PlacedPiece{512, 512, 8, 8, 1}, PlacedPiece{0, 0, 8, 8, 0x8002}}, kSceneRGB888, image, e) && image.indexed == origin.indexed, "normalized earlier sprite retains ownership before later high sprite");
	std::vector<uint8_t> main(0x15b0, 0);
	main[0x1588] = main[0x15a2] = main[0x15a4] = 0x90;
	main[0x1589] = 0x11;
	main[0x15a3] = 0x10;
	main[0x15a5] = 1;
	main[0x158c] = 0x8c;
	for (unsigned start : {0x158eu, 0x15a6u}) {
		main[start + 2] = 0x82;
		main[start + 3] = 0x38;
		main[start + 4] = 0x84;
		main[start + 5] = 6;
	}
	SceneLayout preset;
	check(readSceneLayoutPreset(main.data(), main.size(), kSceneSquareLayout, preset, e) && preset.columns == 64 && preset.rows == 64, "source-owned square layout preset");
	check(readSceneLayoutPreset(main.data(), main.size(), kSceneTallLayout, preset, e) && preset.columns == 32 && preset.rows == 64 && preset.planeAllocation[0] == 0xe000, "source-owned tall layout preset");
	check(readSceneLayoutPreset(main.data(), main.size(), kSceneWideLayout, preset, e) && preset.columns == 64 && preset.rows == 32, "source-owned wide layout preset");
	main[0x15a5] = 3;
	check(!readSceneLayoutPreset(main.data(), main.size(), kSceneWideLayout, preset, e) && preset.width == 0, "unestablished layout encoding does not infer default");
	SceneRenderer resetOwned;
	check(resetOwned.configure(layout, e) && resetOwned.setPalette(std::vector<uint16_t>(128, 0), 0, e) && resetOwned.establishSceneReset(kSceneTallLayout, e) && resetOwned.render({}, kSceneRGB888, image, e), "source scene reset establishes visible blank regions");
	check(!resetOwned.render({PlacedPiece{0, 0, 8, 8, 0x680}}, kSceneRGB888, image, e) && image.rgb.empty(), "source reset does not fabricate unowned graphics outside its ranges");
	uint8_t r, g, b;
	for (unsigned level = 0; level < 8; ++level) {
		check(sceneColor(uint16_t(level * 0x222), kSceneRGB888, r, g, b, e) && r == level * 34 && g == r && b == r, "source normal intensity");
		check(sceneColor(uint16_t(level * 0x222), kSceneReferenceRGB565, r, g, b, e), "predeclared RGB565 normalization");
		unsigned v = level * 34;
		check(r == (v >> 3) * 255 / 31 && g == (v >> 2) * 255 / 63 && b == r, "reference channel expansion");
	}
	check(!sceneColor(1, kSceneRGB888, r, g, b, e), "unestablished palette bits rejected");
	palette[3] = 1;
	check(!scene.setPalette(palette, 0, e) && scene.render({}, kSceneRGB888, image, e), "bad palette transactional");
	GraphicsTransfer bad = transfer(0xffff, std::vector<uint8_t>(32));
	check(!scene.applyTransfer(bad, e), "transfer bounds checked");

	SceneRenderer bands;
	SceneLayout bandLayout;
	bandLayout.width = 8;
	bandLayout.height = 16;
	bandLayout.columns = 32;
	bandLayout.rows = 64;
	bandLayout.planeEnabled[1] = false;
	SceneViewBand band;
	band.firstRow = 8;
	band.sourceY[0] = 256;
	bandLayout.viewBands.push_back(band);
	check(bands.configure(bandLayout, e) && bands.establishSceneReset(kSceneTallLayout, e) && bands.setPalette(std::vector<uint16_t>(128, 0), 0, e), "explicit independent semantic view bands");
	check(bands.applyTransfer(transfer(32, std::vector<uint8_t>(32, 0x11)), e) && bands.applyTransfer(transfer(64, std::vector<uint8_t>(32, 0x22)), e) && bands.fillPlaneCells(0, 0, 0, 1, 1, 1, e) && bands.fillPlaneCells(0, 0, 33, 1, 1, 2, e), "separate upper and lower source map cells");
	check(bands.render({}, kSceneRGB888, image, e) && image.indexed[0] == 1 && image.indexed[8 * 8] == 2, "lower view band does not shift upper scene");
	bandLayout.viewBands.push_back(band);
	check(!bands.configure(bandLayout, e), "duplicate band boundary rejects transactionally");
	check(bands.render({}, kSceneRGB888, image, e) && image.indexed[0] == 1, "failed band configuration retains prior scene");
	std::printf("scene renderer: %u checks, 0 failures\n", checks);
	return 0;
}
#ifdef SNATCHER_SCENE_RENDERER_TEST_MAIN
int main(int argc, char **argv) {
	runSceneRendererTests();
	if (argc == 1)
		return 0;
	if (argc == 3 && std::string(argv[1]) == "--allocations") {
		std::ifstream manifest(argv[2]);
		std::string path;
		unsigned index;
		size_t entries = 0, accepted = 0, rejected = 0;
		while (manifest >> path >> index) {
			std::vector<uint8_t> resource = bytes(path.c_str());
			std::string error;
			Snatcher::SceneAssets assets;
			Snatcher::SceneRenderer renderer;
			bool ok = Snatcher::parseSceneAssets(resource.data(), resource.size(), index, 4 * 1024 * 1024, assets, error) == Snatcher::kSceneAssetsReady;
			for (size_t i = 0; ok && i < assets.transfers.size(); ++i)
				ok = renderer.applyTransfer(assets.transfers[i], error);
			++entries;
			if (ok)
				++accepted;
			else
				++rejected;
		}
		std::printf("scene allocation corpus: %zu entries, %zu accepted, %zu rejected\n", entries, accepted, rejected);
		return manifest.bad() ? 3 : 0;
	}
	if ((argc != 12 && argc != 13) || std::string(argv[1]) != "--fixture")
		return 2;
	using namespace Snatcher;
	std::vector<uint8_t> resource = bytes(argv[2]), pal = bytes(argv[4]);
	if (pal.size() != 128)
		return 2;
	std::string error;
	SceneAssets assets;
	if (parseSceneAssets(resource.data(), resource.size(), unsigned(std::stoul(argv[3])), 4 * 1024 * 1024, assets, error) != kSceneAssetsReady)
		return 3;
	SceneRenderer renderer;
	SceneLayout layout;
	layout.width = 256;
	layout.height = 224;
	layout.columns = std::stoul(argv[5]);
	layout.rows = std::stoul(argv[6]);
	layout.sourceX[0] = std::stoi(argv[7]);
	layout.sourceY[0] = std::stoi(argv[8]);
	layout.sourceX[1] = std::stoi(argv[9]);
	layout.sourceY[1] = std::stoi(argv[10]);
	if (!renderer.configure(layout, error))
		return 3;
	if (!renderer.establishSceneReset(layout.columns == 64 && layout.rows == 64 ? kSceneSquareLayout : layout.columns == 32 ? kSceneTallLayout
																															: kSceneWideLayout,
									  error))
		return 3;
	for (const GraphicsTransfer &t : assets.transfers)
		if (!renderer.applyTransfer(t, error)) {
			std::fprintf(stderr, "%s\n", error.c_str());
			return 3;
		}
	std::vector<uint16_t> palette;
	for (size_t i = 0; i < 128; i += 2)
		palette.push_back(uint16_t(uint16_t(pal[i]) << 8 | pal[i + 1]));
	SceneGraphicsQueue graphics;
	for (const GraphicsTransfer &transfer : assets.transfers)
		if (!graphics.setStaging(0, transfer.decoded, error))
			return 3;
	std::vector<PlacedPiece> drawList;
	if (argc == 13) {
		std::ifstream input(argv[12]);
		std::string kind;
		while (input >> kind) {
			if (kind == "fill") {
				unsigned plane, column, row, columns, rows, attribute;
				if (!(input >> plane >> column >> row >> columns >> rows >> attribute) || !renderer.fillPlaneCells(plane, column, row, columns, rows, uint16_t(attribute), error))
					return 3;
			} else if (kind == "task") {
				unsigned offset;
				if (!(input >> offset))
					return 3;
				SceneGraphicsTask task;
				if (!readSceneGraphicsTask(resource.data(), resource.size(), offset, 0x28000, task, error))
					return 3;
				if (!graphics.enqueue(task, error))
					return 3;
				std::vector<GraphicsTransfer> ready;
				if (!graphics.tick(false, ready, error))
					return 3;
				for (const GraphicsTransfer &transfer : ready)
					if (!renderer.applyTransfer(transfer, error))
						return 3;
			} else if (kind == "actor") {
				unsigned table, frame, style, paletteOverride;
				int x, y;
				if (!(input >> table >> frame >> x >> y >> style >> paletteOverride))
					return 3;
				std::vector<FramePiece> geometry;
				std::vector<PlacedPiece> placed;
				FramePlacement placement;
				placement.x = x;
				placement.y = y;
				placement.flipX = (style & 1) != 0;
				placement.flipY = (style & 2) != 0;
				placement.overridePalette = (paletteOverride & 128) != 0;
				placement.palette = paletteOverride & 3;
				if (!readFrameGeometry(resource.data(), resource.size(), table, frame, 4096, geometry, error) || !placeFrame(geometry, placement, 4096, placed, error))
					return 3;
				drawList.insert(drawList.end(), placed.begin(), placed.end());
			} else
				return 3;
		}
		if (input.bad())
			return 3;
	}
	SceneImage image;
	if (!renderer.setPalette(palette, 0, error) || !renderer.render(drawList, kSceneReferenceRGB565, image, error)) {
		std::fprintf(stderr, "%s\n", error.c_str());
		return 3;
	}
	std::ofstream out(argv[11], std::ios::binary);
	out.write(reinterpret_cast<const char *>(image.rgb.data()), image.rgb.size());
	return out ? 0 : 4;
}
#endif
