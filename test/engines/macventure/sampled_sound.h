/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/sampled_sound.h"

class MacVentureSampledSoundTestSuite : public CxxTest::TestSuite {
public:
	void test_header_exclusion_and_low_nibble_order() {
		Common::Array<byte> data = fixture();
		MacVenture::SampledSoundData decoded;
		TS_ASSERT(MacVenture::decodeSound10Samples(data, decoded));
		TS_ASSERT_EQUALS(decoded.rateFixed, 0x4000U);
		TS_ASSERT_EQUALS(decoded.samples.size(), 4U);
		const byte expected[] = {129, 130, 142, 143};
		for (uint i = 0; i < ARRAYSIZE(expected); ++i)
			TS_ASSERT_EQUALS(decoded.samples[i], expected[i]);
	}

	void test_every_truncation_preserves_output() {
		const Common::Array<byte> complete = fixture();
		for (uint length = 0; length < complete.size(); ++length) {
			Common::Array<byte> data = complete;
			data.resize(length);
			MacVenture::SampledSoundData decoded;
			decoded.samples.push_back(23);
			decoded.rateFixed = 77;
			TS_ASSERT(!MacVenture::decodeSound10Samples(data, decoded));
			TS_ASSERT_EQUALS(decoded.samples.size(), 1U);
			TS_ASSERT_EQUALS(decoded.samples[0], 23);
			TS_ASSERT_EQUALS(decoded.rateFixed, 77U);
		}
	}

	void test_invalid_header_lengths_rates_and_tag() {
		const Common::Array<byte> original = fixture();
		MacVenture::SampledSoundData decoded;
		Common::Array<byte> data = original;
		WRITE_BE_UINT32(data.data() + 0x1a8, 5);
		TS_ASSERT(!MacVenture::decodeSound10Samples(data, decoded));
		WRITE_BE_UINT32(data.data() + 0x1a8, 0xffffffffU);
		TS_ASSERT(!MacVenture::decodeSound10Samples(data, decoded));
		data = original;
		WRITE_BE_UINT32(data.data() + 0x1ae, 0);
		TS_ASSERT(!MacVenture::decodeSound10Samples(data, decoded));
		data = original;
		data[5] = 0x18;
		TS_ASSERT(!MacVenture::decodeSound10Samples(data, decoded));
	}

	void test_empty_payload_and_trailing_bytes() {
		Common::Array<byte> data = fixture();
		MacVenture::SampledSoundData decoded;
		WRITE_BE_UINT32(data.data() + 0x1a8, 6);
		TS_ASSERT(MacVenture::decodeSound10Samples(data, decoded));
		TS_ASSERT(decoded.samples.empty());
		data = fixture();
		data.push_back(0xab);
		TS_ASSERT(MacVenture::decodeSound10Samples(data, decoded));
		TS_ASSERT_EQUALS(decoded.samples.size(), 4U);
	}

private:
	Common::Array<byte> fixture() {
		Common::Array<byte> data;
		data.resize(0x1b4);
		data[5] = 0x10;
		for (uint i = 0; i < 16; ++i)
			data[0x198 + i] = 128 + i;
		WRITE_BE_UINT32(data.data() + 0x1a8, 8);
		WRITE_BE_UINT32(data.data() + 0x1ae, 0x4000);
		data[0x1b2] = 0x21;
		data[0x1b3] = 0xfe;
		return data;
	}
};
