/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../scene_state.h"
#include <cstdio>
#include <stdexcept>
namespace {
unsigned checks;
void check(bool b, const char *why) {
	++checks;
	if (!b)
		throw std::runtime_error(why);
}
void w(std::vector<uint8_t> &b, size_t p, unsigned v) {
	b[p] = uint8_t(v >> 8);
	b[p + 1] = uint8_t(v);
}
void l(std::vector<uint8_t> &b, size_t p, unsigned v) {
	w(b, p, v >> 16);
	w(b, p + 2, v);
}
struct Source : Snatcher::SceneStateSource {
	std::vector<uint8_t> data;
	bool loadSceneResource(uint16_t id, std::vector<uint8_t> &out, std::string &) override {
		if (id != 22)
			return false;
		out = data;
		return true;
	}
};
} // namespace
int main() {
	using namespace Snatcher;
	try {
		Source source;
		auto &b = source.data;
		b.assign(4096, 0);
		l(b, 0, 0x28008);
		l(b, 4, 0x28020);
		w(b, 32, 2);
		b[34] = 2;
		b[35] = 12;
		b[36] = 29;
		l(b, 42, 0x28080);
		w(b, 46, 512 - 48);
		b[48] = 0x80;
		for (unsigned i = 0; i < 128; ++i)
			w(b, 128 + 2 * i, 272);
		b[512] = 0x80;
		SceneRuntime scene;
		std::string error;
		check(scene.establishBootSubmissionHistory(error), "cold allocation");
		SceneLayout layout;
		layout.width = 256;
		layout.height = 224;
		layout.columns = 32;
		layout.rows = 64;
		layout.planeEnabled[0] = layout.planeEnabled[1] = false;
		check(scene.configure(layout, error), "original menu layout");
		scene.establishBlankAssets();
		std::vector<uint16_t> colors(128, 0);
		colors[1] = 0x00e;
		check(scene.setPalette(colors, 0, error) && scene.setTransferChannel(0, error), "source visual owners");
		scene.establishFreshModuleDialogueContext();
		scene.establishFreshAnimationClock();
		scene.establishSceneFlags(0);
		GraphicsTransfer tile;
		tile.destination = 32;
		tile.decoded.assign(32, 0x11);
		check(scene.applyTransfer(tile, error) && scene.install(22, b, 0, error) && scene.tick(false, error), "source terminal actor leaves independently owned assets");
		auto step = [&](SceneRuntime &owner, unsigned counter) { check(owner.beginFrame(false, error, int(counter)) && owner.updateObjects(false, error) && owner.commitEnvironmentFrame(uint16_t(counter), error), error.c_str()); };
		auto image = [&](SceneRuntime &owner, int cursorX) {SceneImage frame;check(owner.render(kSceneRGB888,frame,error),error.c_str());for(unsigned y=0;y<224;++y)for(unsigned x=0;x<256;++x){bool cursor=cursorX>=0&&x>=unsigned(cursorX)&&x<unsigned(cursorX)+8&&y>=143&&y<151;check(frame.indexed[y*256+x]==(cursor?1:0),"complete source-phase cursor raster");}return frame; };
		check(scene.requestMenuView(error), "source menu controller request");
		step(scene, 0);
		check(scene.visualBusy(), "controller233/163 still busy");
		check(scene.setMenuCursorPieces({PlacedPiece(16, 143, 8, 8, 1)}, error), "menu task awaits report");
		SceneRuntime restored;
		bool restoredLive = false;
		for (unsigned i = 0; i < 8; ++i) {
			step(scene, i + 1);
			check(scene.visualBusy() == (i < 5), "Main completion precedes worker report by its source boundary");
			image(scene, i == 7 ? 16 : -1);
			if (restoredLive) {
				step(restored, i + 1);
				image(restored, i == 7 ? 16 : -1);
				NativeSaveSection a, c;
				check(SceneStateCodec::encode(scene, a, error) && SceneStateCodec::encode(restored, c, error) && a.bytes == c.bytes, "restored menu task future ownership exact");
			}
			if (i == 4) {
				NativeSaveSection saved;
				check(SceneStateCodec::encode(scene, saved, error), error.c_str());
				check(saved.bytes[3] == 'T' && SceneStateCodec::decode(saved, source, restored, error) && restored.visualBusy(), "controller-complete worker-pending menu restores");
				image(restored, -1);
				NativeSaveSection bad = saved;
				bad.bytes[bad.bytes.size() - 36] = 0;
				check(!SceneStateCodec::decode(bad, source, restored, error), "orphaned pending cursor payload rejected transactionally");
				image(restored, -1);
				restoredLive = true;
			}
		}
		check(scene.setMenuCursorPieces({PlacedPiece(24, 143, 8, 8, 1)}, error), "selection geometry is a later menu task mutation");
		check(scene.commitEnvironmentFrame(9, error) && scene.beginFrame(false, error), "current emission retains old selection");
		image(scene, 16);
		check(scene.commitEnvironmentFrame(10, error) && scene.beginFrame(false, error), "next completed emission carries selection");
		image(scene, 24);
		scene.deferMenuCursorClear();
		check(scene.commitEnvironmentFrame(11, error) && scene.beginFrame(false, error), "menu completion cannot erase the already emitted cursor");
		image(scene, 24);
		check(scene.commitEnvironmentFrame(12, error) && scene.beginFrame(false, error), "next emission carries source hidden cursor");
		image(scene, -1);
		std::printf("menu publication: %u checks passed\n", checks);
		return 0;
	} catch (const std::exception &e) {
		std::fprintf(stderr, "menu publication failure after %u checks: %s\n", checks, e.what());
		return 1;
	}
}
