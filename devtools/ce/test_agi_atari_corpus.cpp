// SPDX-License-Identifier: GPL-3.0-or-later
// Compare the production driver against private original-CPU register traces.
#define FORBIDDEN_SYMBOL_ALLOW_ALL
#include "agi/sound_atari_driver.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

void error(const char *message, ...) {
	std::fprintf(stderr, "%s\n", message);
	std::abort();
}

static uint32 read32(FILE *file) {
	byte b[4];
	assert(std::fread(b, 1, 4, file) == 4);
	return b[0] | (b[1] << 8) | (b[2] << 16) | (uint32(b[3]) << 24);
}

class Driver : public Agi::AtariSTSoundDriver {
public:
	struct Write {
		uint32 tick, reg, value;
	};
	std::vector<Write> trace;
	void writeRegister(byte reg, byte value) override {
		trace.push_back({_ticks, reg, value});
	}
};

int main(int argc, char **argv) {
	if (argc != 2) {
		std::fprintf(stderr, "Usage: agi_atari_corpus <original-CPU corpus.bin>\n");
		return 2;
	}
	FILE *file = std::fopen(argv[1], "rb");
	assert(file);
	assert(read32(file) == 0x31545341); // AST1
	uint32 count = read32(file);
	for (uint32 index = 0; index < count; ++index) {
		uint32 resource = read32(file), size = read32(file);
		std::vector<byte> data(size);
		assert(std::fread(data.data(), 1, size, file) == size);
		uint32 completion = read32(file), silence = read32(file), writes = read32(file);
		Driver driver;
		driver.start(data.data(), size);
		uint32 actualCompletion = 0;
		for (uint32 tick = 1; tick < 30000 && driver._state; ++tick)
			if (driver.tick(true))
				actualCompletion = tick;
		assert(actualCompletion == completion);
		assert(driver._ticks == silence);
		assert(driver.trace.size() == writes);
		for (uint32 i = 0; i < writes; ++i) {
			assert(driver.trace[i].tick == read32(file));
			assert(driver.trace[i].reg == read32(file));
			assert(driver.trace[i].value == read32(file));
		}
		std::printf("Sound %u: %u register writes, completion %u, silence %u PASS\n",
					resource, writes, completion, silence);
	}
	assert(std::fgetc(file) == EOF);
	std::fclose(file);
	return 0;
}
