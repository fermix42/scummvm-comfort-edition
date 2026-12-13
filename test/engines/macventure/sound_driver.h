/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "common/endian.h"
#include "engines/macventure/sound_driver.h"

class MacVentureSoundDriverTestSuite : public CxxTest::TestSuite {
private:
	struct FixedWords {
		uint calls;
		uint16 value;
		FixedWords(uint16 word = 0) : calls(0), value(word) {}
		uint16 operator()() {
			++calls;
			return value;
		}
	};
	MacVenture::CustomSoundProfile profile(MacVenture::CustomSoundKind kind) {
		MacVenture::CustomSoundProfile result;
		result.kind = kind;
		result.samples.push_back(10);
		result.samples.push_back(20);
		result.suffixStart = 1;
		return result;
	}

public:
	void test_custom_profile_low_nibble_order_and_hold_rate() {
		Common::Array<byte> resource;
		resource.resize(0x220 + 28);
		resource[5] = 0x1a;
		for (uint i = 0; i < 16; ++i)
			resource[0x220 + i] = i * 16;
		WRITE_BE_UINT32(resource.data() + 0x230, 8);
		WRITE_BE_UINT32(resource.data() + 0x236, 0x4000);
		resource[0x23a] = 0x21;
		resource[0x23b] = 0x43;
		MacVenture::CustomSoundProfile decoded;
		TS_ASSERT(MacVenture::decodeCustomSoundProfile(resource, decoded));
		TS_ASSERT_EQUALS(decoded.kind, MacVenture::kRepeatingSample);
		TS_ASSERT_EQUALS(decoded.samples.size(), 16U);
		for (uint i = 0; i < 16; ++i)
			TS_ASSERT_EQUALS(decoded.samples[i], (i / 4 + 1) * 16);
	}

	void test_custom_profile_rejection_preserves_existing_data() {
		MacVenture::CustomSoundProfile decoded = profile(MacVenture::kRepeatingSample);
		Common::Array<byte> resource;
		resource.resize(0x23b);
		resource[5] = 0x1a;
		resource[0x228] = 128;
		WRITE_BE_UINT32(resource.data() + 0x230, 8);
		WRITE_BE_UINT32(resource.data() + 0x236, 0x4000);
		TS_ASSERT(!MacVenture::decodeCustomSoundProfile(resource, decoded));
		TS_ASSERT_EQUALS(decoded.samples.size(), 2U);
		TS_ASSERT_EQUALS(decoded.samples[0], 10);
		WRITE_BE_UINT32(resource.data() + 0x230, 7);
		WRITE_BE_UINT32(resource.data() + 0x236, 0);
		TS_ASSERT(!MacVenture::decodeCustomSoundProfile(resource, decoded));
		WRITE_BE_UINT32(resource.data() + 0x236, 0x10100);
		TS_ASSERT(!MacVenture::decodeCustomSoundProfile(resource, decoded));
		WRITE_BE_UINT32(resource.data() + 0x236, 0x4000);
		resource[0x228] = 0;
		TS_ASSERT(!MacVenture::decodeCustomSoundProfile(resource, decoded));
		TS_ASSERT_EQUALS(decoded.samples.size(), 2U);
	}

	void test_custom_noise_profile_suffix_and_minimum_length() {
		Common::Array<byte> resource;
		resource.resize(0x26c + 4097);
		resource[5] = 0x18;
		resource[0x25a] = 128;
		WRITE_BE_UINT32(resource.data() + 0x262, 4096 + 6);
		WRITE_BE_UINT32(resource.data() + 0x268, 0x4000);
		MacVenture::CustomSoundProfile decoded;
		TS_ASSERT(!MacVenture::decodeCustomSoundProfile(resource, decoded));
		WRITE_BE_UINT32(resource.data() + 0x262, 4097 + 6);
		TS_ASSERT(MacVenture::decodeCustomSoundProfile(resource, decoded));
		TS_ASSERT_EQUALS(decoded.kind, MacVenture::kSampleAndNoise);
		TS_ASSERT_EQUALS(decoded.suffixStart, 32768U);
		TS_ASSERT_EQUALS(decoded.samples.size(), 32776U);
	}

	void test_custom_profile_rejects_expansion_overflow_and_unknown_modes() {
		Common::Array<byte> resource;
		resource.resize(0x23a + 32769);
		resource[5] = 0x1a;
		resource[0x228] = 128;
		WRITE_BE_UINT32(resource.data() + 0x230, 32769 + 6);
		WRITE_BE_UINT32(resource.data() + 0x236, 0x100);
		MacVenture::CustomSoundProfile decoded;
		TS_ASSERT(!MacVenture::decodeCustomSoundProfile(resource, decoded));
		resource[5] = 0x10;
		TS_ASSERT(!MacVenture::decodeCustomSoundProfile(resource, decoded));
		resource.clear();
		TS_ASSERT(!MacVenture::decodeCustomSoundProfile(resource, decoded));
	}

	void test_repetitions_gaps_and_trailing_callback() {
		MacVenture::CustomSoundProfile data = profile(MacVenture::kRepeatingSample);
		MacVenture::CustomSoundDriver driver;
		FixedWords words;
		Common::Array<byte> output;
		TS_ASSERT(driver.start(data, words));
		TS_ASSERT_EQUALS(words.calls, 1U);
		TS_ASSERT_EQUALS(driver.remainingPasses(), 3U);
		for (uint pass = 0; pass < 3; ++pass) {
			TS_ASSERT(driver.nextFrame(words, output));
			TS_ASSERT_EQUALS(output.size(), 370U);
			TS_ASSERT_EQUALS(output[0], 10);
			TS_ASSERT_EQUALS(output[1], 20);
			TS_ASSERT_EQUALS(output[2], 128);
			TS_ASSERT_EQUALS(words.calls, pass + 1);
			TS_ASSERT(driver.nextFrame(words, output));
			for (uint i = 0; i < output.size(); ++i)
				TS_ASSERT_EQUALS(output[i], 128);
			TS_ASSERT_EQUALS(words.calls, pass + 2);
			TS_ASSERT_EQUALS(driver.delayTicks(), 1U);
			TS_ASSERT(driver.nextFrame(words, output));
			TS_ASSERT(output.empty());
			TS_ASSERT_EQUALS(driver.delayTicks(), 0U);
		}
		TS_ASSERT(driver.isActive());
		TS_ASSERT(driver.nextFrame(words, output));
		TS_ASSERT_EQUALS(output.size(), 370U);
		TS_ASSERT(!driver.isActive());
		TS_ASSERT_EQUALS(words.calls, 4U);
		TS_ASSERT(!driver.nextFrame(words, output));
		TS_ASSERT(output.empty());
	}

	void test_sample_suffix_passes_before_noise() {
		MacVenture::CustomSoundProfile data = profile(MacVenture::kSampleAndNoise);
		MacVenture::CustomSoundDriver driver;
		FixedWords words;
		Common::Array<byte> output;
		TS_ASSERT(driver.start(data, words));
		TS_ASSERT_EQUALS(words.calls, 0U);
		for (uint pass = 0; pass < 4; ++pass) {
			TS_ASSERT(driver.nextFrame(words, output));
			TS_ASSERT_EQUALS(output[0], pass ? 20 : 10);
			TS_ASSERT_EQUALS(output[1], pass ? 128 : 20);
			TS_ASSERT_EQUALS(words.calls, 0U);
		}
		TS_ASSERT(driver.nextFrame(words, output));
		TS_ASSERT_EQUALS(output.size(), 370U);
		TS_ASSERT_EQUALS(output[0], 254);
		TS_ASSERT_EQUALS(output[8], 2);
		TS_ASSERT_EQUALS(output[368], 208);
		TS_ASSERT_EQUALS(driver.noiseAmplitude(), 208);
		TS_ASSERT_EQUALS(words.calls, 47U);
	}

	void test_tail_clipping_and_full_terminal_padding() {
		MacVenture::CustomSoundProfile data = profile(MacVenture::kSampleAndNoise);
		MacVenture::CustomSoundDriver driver;
		FixedWords words;
		Common::Array<byte> output;
		TS_ASSERT(driver.start(data, words));
		for (uint i = 0; i < 5; ++i)
			TS_ASSERT(driver.nextFrame(words, output));
		TS_ASSERT(driver.nextFrame(words, output));
		TS_ASSERT_EQUALS(output[0], 208);
		TS_ASSERT_EQUALS(driver.noiseAmplitude(), 162);
		TS_ASSERT_EQUALS(words.calls, 94U);
		TS_ASSERT(driver.nextFrame(words, output));
		TS_ASSERT_EQUALS(output.size(), 658U);
		TS_ASSERT(!driver.isActive());
		TS_ASSERT_EQUALS(words.calls, 130U);
		for (uint i = output.size() - 370; i < output.size(); ++i)
			TS_ASSERT_EQUALS(output[i], 128);
	}

	void test_stop_prevents_future_random_consumption() {
		MacVenture::CustomSoundProfile data = profile(MacVenture::kSampleAndNoise);
		MacVenture::CustomSoundDriver driver;
		FixedWords words;
		Common::Array<byte> output;
		TS_ASSERT(driver.start(data, words));
		for (uint i = 0; i < 5; ++i)
			TS_ASSERT(driver.nextFrame(words, output));
		const uint before = words.calls;
		driver.stop();
		TS_ASSERT(!driver.nextFrame(words, output));
		TS_ASSERT(output.empty());
		TS_ASSERT_EQUALS(words.calls, before);
	}

	void test_bad_start_preserves_active_state_and_rng() {
		MacVenture::CustomSoundProfile data = profile(MacVenture::kRepeatingSample);
		MacVenture::CustomSoundDriver driver;
		FixedWords words(3);
		Common::Array<byte> output;
		TS_ASSERT(driver.start(data, words));
		TS_ASSERT_EQUALS(driver.remainingPasses(), 6U);
		MacVenture::CustomSoundProfile bad = data;
		bad.samples.clear();
		TS_ASSERT(!driver.start(bad, words));
		bad = data;
		bad.kind = MacVenture::kSampleAndNoise;
		bad.suffixStart = bad.samples.size();
		TS_ASSERT(!driver.start(bad, words));
		TS_ASSERT_EQUALS(words.calls, 1U);
		TS_ASSERT(driver.nextFrame(words, output));
		TS_ASSERT_EQUALS(output[0], 10);
		TS_ASSERT_EQUALS(driver.remainingPasses(), 6U);
	}

	void test_exact_frame_boundary_keeps_separate_gap_setup() {
		MacVenture::CustomSoundProfile data = profile(MacVenture::kRepeatingSample);
		data.samples.resize(370);
		MacVenture::CustomSoundDriver driver;
		FixedWords words;
		Common::Array<byte> output;
		TS_ASSERT(driver.start(data, words));
		TS_ASSERT(driver.nextFrame(words, output));
		TS_ASSERT_EQUALS(output.size(), 370U);
		TS_ASSERT_EQUALS(words.calls, 1U);
		TS_ASSERT(driver.nextFrame(words, output));
		TS_ASSERT_EQUALS(output.size(), 370U);
		TS_ASSERT_EQUALS(words.calls, 2U);
	}
};
