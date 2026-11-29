/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../environment_visual.h"
#include <cstdio>
#include <stdexcept>
#include <fstream>
#include <iterator>
using namespace Snatcher;
namespace {
unsigned checks = 0;
void check(bool v, const char *name) {
	++checks;
	if (!v)
		throw std::runtime_error(name);
}
PlacedPiece p(int x, int y, uint16_t attr) {
	PlacedPiece v = {x, y, 8, 8, attr};
	return v;
}
} // namespace
int main(int argc, char **argv) {
	try {
		std::string error;
		EnvironmentVisualState state;
		EnvironmentVisualTables t;
		std::vector<PlacedPiece> out(1, p(7, 8, 9)), prefix(3, p(10, 20, 1)), suffix(2, p(30, 40, 2));
		check(composeEnvironmentVisual(t, 0, 0, prefix, suffix, state, out, error) && out.size() == 5, "ordinary submission records genuine prefix and suffix without environmental tables");
		check(state.previous[0].known && state.previous[4].known && !state.previous[5].known, "unwritten tail stays explicitly unknown");
		EnvironmentVisualState before = state;
		const auto old = out;
		check(!composeEnvironmentVisual(t, 1, 0, prefix, suffix, state, out, error) && out.size() == old.size() && state.previous[4].piece.x == before.previous[4].piece.x, "unloaded source tables reject transactionally");
		t.known = true;
		t.counts[1] = 2;
		t.counts[2] = 1;
		t.minX.fill(0);
		t.maxX.fill(255);
		t.maxY.fill(255);
		t.drift.fill(0);
		t.initialX.fill(64);
		t.smallTiles.fill(7);
		t.crossingTiles.fill(8);
		t.crossingSteps.fill(1);
		t.crossingOffsets.fill(0);
		check(!composeEnvironmentVisual(t, 1, 0, prefix, suffix, state, out, error) && out.size() == old.size() && !state.previous[5].known, "unknown prior submission is never fabricated as zero");
		std::vector<PlacedPiece> genuine(64, p(10, 20, 1));
		check(composeEnvironmentVisual(t, 0, 0, genuine, {}, state, out, error) && out.size() == 64, "real complete prior submission establishes every slot");
		check(composeEnvironmentVisual(t, 1, 0, {}, suffix, state, out, error) && out.size() == 5 && out[0].width == 8 && out[0].x == 64 && out[0].attributes == 0x2007, "new source effect seeds authored positions on real tile mismatch");
		check(out[0].y == 8 && out[1].y == 16 && out[2].y == 24, "source insertion slot determines three distinct initial positions");
		check(out[3].x == 30 && out[4].x == 30, "later actor suffix follows environmental insertion");
		t.drift.fill(255);
		check(composeEnvironmentVisual(t, 1, 0, {}, suffix, state, out, error) && out[1].x == 63, "authored byte drift wraps in the actual horizontal byte domain");
		for (unsigned mode = 0; mode <= 9; ++mode)
			for (unsigned counter = 0; counter < 256; ++counter) {
				EnvironmentVisualState s;
				std::vector<PlacedPiece> prior(64, p(200, 20, 7));
				check(composeEnvironmentVisual(t, 0, uint8_t(counter), prior, {}, s, out, error), "full submission fixture");
				check(composeEnvironmentVisual(t, uint16_t(mode), uint8_t(counter), prefix, suffix, s, out, error) && out.size() <= 64, "all source producer modes and low-byte clock phases stay bounded");
				for (const auto &v : out)
					check((v.width == 8 || v.width == 16) && v.width == v.height && v.x >= -128 && v.x <= 383 && v.y >= -128 && v.y <= 383, "effect remains in semantic piece position/extent domain");
			}
		t.drift.fill(0);
		for (unsigned i = 0; i < 8; ++i)
			t.smallTiles[i] = uint16_t(100 + i);
		t.initialX.fill(68);
		std::vector<PlacedPiece> seed(64, p(0, 0, 1));
		EnvironmentVisualState distinct;
		check(composeEnvironmentVisual(t, 0, 0, seed, {}, distinct, out, error) && composeEnvironmentVisual(t, 1, 0, prefix, {}, distinct, out, error) && out[3].attributes == 0x2064, "word table variant uses source bits3..4, not byte offset as word index");
		t.initialX.fill(72);
		EnvironmentVisualState wrap0, wrap256, wrap512;
		check(composeEnvironmentVisual(t, 0, 0, seed, {}, wrap0, out, error) && composeEnvironmentVisual(t, 0, 0, seed, {}, wrap256, out, error) && composeEnvironmentVisual(t, 0, 0, seed, {}, wrap512, out, error), "independent known prior histories for clock boundary");
		std::vector<PlacedPiece> at0, at256, at512;
		check(composeEnvironmentVisual(t, 1, 0, prefix, {}, wrap0, at0, error) && composeEnvironmentVisual(t, 1, 256, prefix, {}, wrap256, at256, error) && composeEnvironmentVisual(t, 1, 512, prefix, {}, wrap512, at512, error), "full source presentation counter at256 and512 boundaries");
		check(at0[4].y + 64 == at256[4].y && at0[4].y == at512[4].y, "slow slot phase needs nine source counter bits and repeats at512");
		check(at0[3].attributes == 0x2065, "distinct source tile at authored horizontal72 selects second word");
		const auto stable = out;
		check(!composeEnvironmentVisual(t, 10, 0, {}, {}, state, out, error) && out.size() == stable.size(), "unqualified dispatcher suffix is explicit and transactional");
		EnvironmentVisualTables untouched = t;
		uint8_t bad[32] = {0};
		check(!readEnvironmentVisualTables(bad, sizeof(bad), t, error) && t.sourceStamp == untouched.sourceStamp, "truncated source table does not replace a known owner");
		if (argc == 3 && std::string(argv[1]) == "--original") {
			std::ifstream f(argv[2], std::ios::binary);
			std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), {});
			check(readEnvironmentVisualTables(bytes.data(), bytes.size(), t, error), "original tables read");
			check(t.counts[1] == 32 && t.counts[2] == 16 && t.smallTiles[0] == 769 && t.smallTiles[4] == 1096, "authored resource data identity");
		}
		if (argc == 4 && std::string(argv[1]) == "--oracle") {
			std::ifstream source(argv[2], std::ios::binary);
			std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(source)), {});
			check(readEnvironmentVisualTables(bytes.data(), bytes.size(), t, error), "oracle original tables");
			std::ifstream fixture(argv[3]);
			std::string schema;
			unsigned cases;
			fixture >> schema >> cases;
			check(schema == "SNATCHER_ENV_ORACLE_V1" && cases == 63, "bounded independent original oracle format");
			unsigned compared = 0;
			for (unsigned c = 0; c < cases; ++c) {
				unsigned mode, counter, prefixCount, suffixCount, count;
				fixture >> mode >> counter >> prefixCount >> suffixCount >> count;
				check(mode >= 1 && mode <= 9 && counter <= 65535 && !prefixCount && !suffixCount && count <= 64, "oracle declared source context");
				EnvironmentVisualState previous;
				for (auto &slot : previous.previous) {
					fixture >> slot.piece.x >> slot.piece.y >> slot.piece.width >> slot.piece.height >> slot.piece.attributes;
					slot.known = true;
				}
				std::vector<PlacedPiece> expected(count);
				for (auto &v : expected)
					fixture >> v.x >> v.y >> v.width >> v.height >> v.attributes;
				check(bool(fixture), "oracle complete semantic slots");
				std::vector<PlacedPiece> actual;
				check(composeEnvironmentVisual(t, uint16_t(mode), uint16_t(counter), {}, {}, previous, actual, error) && actual.size() == expected.size(), "original environmental submission extent");
				for (unsigned i = 0; i < count; ++i) {
					const auto &a = actual[i];
					const auto &e = expected[i];
					if (a.x != e.x || a.y != e.y || a.width != e.width || a.height != e.height || a.attributes != e.attributes) {
						std::fprintf(stderr, "oracle case%u mode%u counter%u slot%u actual%d,%d,%u,%u,%04x expected%d,%d,%u,%u,%04x\n", c, mode, counter, i, a.x, a.y, a.width, a.height, a.attributes, e.x, e.y, e.width, e.height, e.attributes);
					}
					check(a.x == e.x && a.y == e.y && a.width == e.width && a.height == e.height && a.attributes == e.attributes, "independent original environmental semantic piece equality");
					++compared;
				}
			}
			std::printf("environment original oracle:%u cases,%u pieces exact\n", cases, compared);
		}
		std::printf("environment visual:%u checks,0 failures\n", checks);
		return 0;
	} catch (const std::exception &e) {
		std::fprintf(stderr, "environment visual FAILED:%s\n", e.what());
		return 1;
	}
}
