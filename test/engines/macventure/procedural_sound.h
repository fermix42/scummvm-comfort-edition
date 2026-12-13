/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "common/memstream.h"
#include "engines/macventure/macrandom.h"
#include "engines/macventure/procedural_sound.h"

class MacVentureProceduralSoundTestSuite : public CxxTest::TestSuite {
public:
	void test_short_generation_and_repeated_play_consume_shared_state() {
		MacVenture::MacRandom random;
		MacVenture::NoiseProfile profile(9, 7, 255, 1, 0x2000);
		Common::Array<byte> output;
		auto word = [&random]() { return random.nextWord(); };
		TS_ASSERT(MacVenture::generateNoise(profile, word, output));
		const byte first[] = {255, 255, 255, 255, 255, 255, 255, 255, 1};
		TS_ASSERT_EQUALS(output.size(), sizeof(first));
		for (uint i = 0; i < sizeof(first); ++i)
			TS_ASSERT_EQUALS(output[i], first[i]);
		TS_ASSERT_EQUALS(random.getSeed(), 282475249U);
		TS_ASSERT(MacVenture::generateNoise(profile, word, output));
		const byte second[] = {255, 255, 1, 1, 1, 254, 254, 254, 2};
		for (uint i = 0; i < sizeof(second); ++i)
			TS_ASSERT_EQUALS(output[i], second[i]);
		TS_ASSERT_EQUALS(random.getSeed(), 470211272U);
	}
	void test_invalid_generation_preserves_output_and_seed() {
		MacVenture::MacRandom random;
		Common::Array<byte> output;
		output.push_back(42);
		TS_ASSERT(!MacVenture::generateNoise(MacVenture::NoiseProfile(16385, 7, 255, 1, 0x2000), [&random]() { return random.nextWord(); }, output));
		TS_ASSERT_EQUALS(random.getSeed(), 1U);
		TS_ASSERT_EQUALS(output.size(), 1U);
		TS_ASSERT_EQUALS(output[0], 42);
	}
	void test_unrecognized_or_truncated_layout_does_not_publish_profile() {
		const byte data[160] = {0};
		Common::MemoryReadStream input(data, sizeof(data));
		MacVenture::NoiseProfile profile(9, 7, 255, 1, 0x2000);
		TS_ASSERT(!MacVenture::readNoiseProfile(input, sizeof(data), profile));
		TS_ASSERT_EQUALS(profile.samples, 9);
		TS_ASSERT(!MacVenture::readNoiseProfile(input, sizeof(data) + 1, profile));
		TS_ASSERT_EQUALS(profile.samples, 9);
	}
};
