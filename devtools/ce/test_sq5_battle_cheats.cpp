// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone native checks; optionally pass a locally extracted script 850.
#define FORBIDDEN_SYMBOL_ALLOW_ALL
#include "sci/engine/ce_sq5_battle.h"
#include "common/util.h"

using namespace Sci;

// Synthetic instruction windows from the public hook contract, not game data.
// Exercise recognition without requiring an extracted commercial resource.
static void testHookRecognition() {
	byte code[0x2574] = {};
	const byte start[] = {0x3f, 0x01, 0x87, 0x01, 0x65, 0x14, 0x36, 0x3c,
						  0x35, 0x00, 0x1a, 0x30, 0xfc, 0x00, 0x8b, 0x20, 0x35, 0x00, 0x1a,
						  0x30, 0x0c, 0x00, 0xe3, 0x1d};
	const byte scan[] = {0x36, 0x40, 0xf7, 0xe5, 0x08, 0x7a, 0x8b, 0x05};
	const byte finish[] = {0x8b, 0x20, 0x35, 0x00, 0x1a, 0x30, 0x0c, 0x00,
						   0x38, 0x91, 0x00, 0x76, 0x72, 0x5c, 0x13, 0x4a, 0x04, 0x32, 0x05, 0x00,
						   0x76, 0x40, 0xd4, 0xe0, 0x00};
	memcpy(code + 0x22f4, start, sizeof(start));
	memcpy(code + 0x2521, scan, sizeof(scan));
	memcpy(code + 0x2554, finish, sizeof(finish));
	code[0] = 0x83;
	code[1] = 29;
	code[2] = 0x8b;
	code[3] = 29;
	const uint32 offsets[] = {0, 2, 0x230a, 0x2522, 0x2559};
	const CESQ5BattleHook hooks[] = {kCESQ5BattleReadProbes, kCESQ5BattleReadProbes,
									 kCESQ5BattleConsumeProbe, kCESQ5BattleScan, kCESQ5BattleFinishProbe};
	for (uint i = 0; i < ARRAYSIZE(offsets); ++i) {
		assert(ceSQ5BattleHook(code, sizeof(code), offsets[i], 385) == hooks[i]);
		assert(ceSQ5BattleHook(code, sizeof(code), offsets[i], 384) == kCESQ5BattleNone);
		assert(ceSQ5BattleHook(code, sizeof(code), offsets[i], 386) == kCESQ5BattleNone);
		for (uint32 size = 0; size < sizeof(code); ++size)
			assert(ceSQ5BattleHook(code, size, offsets[i], 385) == kCESQ5BattleNone);
	}
	assert(ceSQ5BattleHook(code, sizeof(code), sizeof(code), 385) == kCESQ5BattleNone);
	assert(ceSQ5BattleHook(code, sizeof(code), sizeof(code) - 1, 385) == kCESQ5BattleNone);
	assert(ceSQ5BattleHook(code, sizeof(code), 4, 385) == kCESQ5BattleNone);
	code[1] = 28;
	assert(ceSQ5BattleHook(code, sizeof(code), 0, 385) == kCESQ5BattleNone);
	code[1] = 29;
	const uint32 starts[] = {0x22f4, 0x2521, 0x2554};
	const uint32 lengths[] = {sizeof(start), sizeof(scan), sizeof(finish)};
	for (uint window = 0; window < ARRAYSIZE(starts); ++window) {
		for (uint32 j = 0; j < lengths[window]; ++j) {
			code[starts[window] + j] ^= 1;
			for (uint i = 0; i < ARRAYSIZE(offsets); ++i)
				assert(ceSQ5BattleHook(code, sizeof(code), offsets[i], 385) == kCESQ5BattleNone);
			code[starts[window] + j] ^= 1;
		}
	}
}

struct Word {
	uint16 value;
	uint16 getOffset() const { return value; }
	void setOffset(uint16 v) { value = v; }
};

int main(int argc, char **argv) {
	testHookRecognition();
	for (uint flags = 0; flags < 8; ++flags) {
		const bool infinite = flags & 1, free = flags & 2, full = flags & 4;
		Word locals[385] = {}, acc = {1};
		locals[29].value = 2;
		ceApplySQ5BattleHook(kCESQ5BattleConsumeProbe, locals, acc, infinite, free, full);
		--locals[29].value; // Original VM instruction still executes.
		assert(locals[29].value == (infinite ? 2 : 1));
		for (uint shot = 0; shot < 20; ++shot) {
			if (!infinite && locals[29].value == 0)
				break;
			ceApplySQ5BattleHook(kCESQ5BattleConsumeProbe, locals, acc, infinite, free, full);
			--locals[29].value;
		}
		assert(locals[29].value == (infinite ? 2 : 0));
		ceApplySQ5BattleHook(kCESQ5BattleReadProbes, locals, acc, infinite, free, full);
		assert(locals[29].value == (infinite ? 2 : 0));
		locals[29].value = 0; // Exhausted-probe save restored with cheat on/off.
		ceApplySQ5BattleHook(kCESQ5BattleReadProbes, locals, acc, infinite, free, full);
		assert(locals[29].value == (infinite ? 1 : 0));

		// Both packed bytes, all sectors, empty cells, hit flags, and previously
		// revealed cells. Own board and all other locals must remain unchanged.
		Word before[385];
		for (uint i = 0; i < 385; ++i)
			locals[i].value = uint16((i % 32) | (((i / 3) % 32) << 8));
		locals[32].value = 0;
		memcpy(before, locals, sizeof(locals));
		ceApplySQ5BattleHook(kCESQ5BattleScan, locals, acc, infinite, free, full);
		for (uint i = 0; i < 385; ++i) {
			uint16 expected = before[i].value;
			if (full && i >= 235) {
				if (expected & 7)
					expected |= 0x10;
				if (expected & 0x700)
					expected |= 0x1000;
			}
			assert(locals[i].value == expected);
		}

		ceApplySQ5BattleHook(kCESQ5BattleFinishProbe, locals, acc, infinite, free, full);
		assert(acc.value == (free ? 0 : 1)); // Original bnt selects handsOn or turn cue.
		locals[32].value = 150;              // Opponent's turn must never be affected.
		locals[29].value = 0;
		memcpy(before, locals, sizeof(locals));
		acc.value = 1;
		ceApplySQ5BattleHook(kCESQ5BattleReadProbes, locals, acc, infinite, free, full);
		ceApplySQ5BattleHook(kCESQ5BattleConsumeProbe, locals, acc, infinite, free, full);
		ceApplySQ5BattleHook(kCESQ5BattleScan, locals, acc, infinite, free, full);
		ceApplySQ5BattleHook(kCESQ5BattleFinishProbe, locals, acc, infinite, free, full);
		assert(memcmp(before, locals, sizeof(locals)) == 0 && acc.value == 1);
		locals[29].value = 2;
		ceApplySQ5BattleHook(kCESQ5BattleReadProbes, locals, acc, infinite, free, full);
		assert(locals[29].value == 2 && acc.value == 1);
		locals[29].value = 0;
		locals[32].value = 0;
		ceApplySQ5BattleHook(kCESQ5BattleReadProbes, locals, acc, infinite, free, full);
		assert(locals[29].value == (infinite ? 1 : 0) && acc.value == 1);
	}

	if (argc == 2) {
		byte code[65536];
		FILE *file = fopen(argv[1], "rb");
		assert(file);
		const uint32 size = uint32(fread(code, 1, sizeof(code), file));
		fclose(file);
		assert(ceSQ5BattleHook(code, size, 0x230a, 385) == kCESQ5BattleConsumeProbe);
		assert(ceSQ5BattleHook(code, size, 0x2522, 385) == kCESQ5BattleScan);
		assert(ceSQ5BattleHook(code, size, 0x2559, 385) == kCESQ5BattleFinishProbe);
		uint reads = 0;
		for (uint i = 0; i + 1 < size; ++i)
			if (ceSQ5BattleHook(code, size, i, 385) == kCESQ5BattleReadProbes)
				++reads;
		assert(reads >= 3);
		assert(ceSQ5BattleHook(code, size, size, 385) == kCESQ5BattleNone);
		assert(ceSQ5BattleHook(code, size, 0x230a, 384) == kCESQ5BattleNone);
		assert(ceSQ5BattleHook(code, 10, 0x230a, 385) == kCESQ5BattleNone);
		code[0x2554] ^= 1;
		assert(ceSQ5BattleHook(code, size, 0x230a, 385) == kCESQ5BattleNone);
		printf("Original script 850: all hook signatures verified (%u probe reads).\n", reads);
	}
	puts("Synthetic hook recognition, signature corruption and truncation checks passed.");
	puts("All eight cheat combinations, depleted saves, board flags, turn decisions and opponent isolation passed.");
	return 0;
}
