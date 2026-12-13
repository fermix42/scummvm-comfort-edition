/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "common/memstream.h"
#include "engines/macventure/ppic.h"

class MacVenturePPICTestSuite : public CxxTest::TestSuite {
	MacVenture::PPICHuff table() {
		MacVenture::PPICHuff result;
		for (uint i = 0; i < 17; ++i) {
			result.masks[i] = i < 16 ? i << 12 : 0xFFFF;
			result.lens[i] = 4;
			result.symbols[i] = i < 15 ? i : 0xFF;
		}
		return result;
	}

public:
	void test_literal_in_final_four_bits() {
		const byte bytes[] = {0xAB};
		Common::MemoryReadStream input(bytes, sizeof(bytes));
		Common::BitStream8MSB bits(input);
		bits.skip(4);
		MacVenture::PPICHuffmanDecoder decoder;
		TS_ASSERT_EQUALS(decoder.read(table(), bits), 11);
		TS_ASSERT(!decoder.failed());
		TS_ASSERT_EQUALS(bits.pos(), 8U);
	}
	void test_repeat_at_end_of_resource() {
		for (uint alternate = 0; alternate < 2; ++alternate) {
			const byte bytes[] = {0x12, byte(alternate ? 0xFB : 0xF3)};
			Common::MemoryReadStream input(bytes, sizeof(bytes));
			Common::BitStream8MSB bits(input);
			MacVenture::PPICHuffmanDecoder decoder;
			TS_ASSERT_EQUALS(decoder.read(table(), bits), 1);
			TS_ASSERT_EQUALS(decoder.read(table(), bits), 2);
			TS_ASSERT_EQUALS(decoder.read(table(), bits), alternate ? 1 : 2);
			TS_ASSERT_EQUALS(decoder.read(table(), bits), 2);
			TS_ASSERT(!decoder.failed());
			TS_ASSERT_EQUALS(bits.pos(), 16U);
		}
	}
	void test_truncated_repeat_is_bounded() {
		const byte bytes[] = {0xF0};
		Common::MemoryReadStream input(bytes, sizeof(bytes));
		Common::BitStream8MSB bits(input);
		MacVenture::PPICHuffmanDecoder decoder;
		TS_ASSERT_EQUALS(decoder.read(table(), bits), 0);
		TS_ASSERT(decoder.failed());
		TS_ASSERT_EQUALS(bits.pos(), 8U);
		TS_ASSERT_EQUALS(decoder.read(table(), bits), 0);
		TS_ASSERT_EQUALS(bits.pos(), 8U);
	}
	void test_vertical_predictor_word_count_and_forward_dependency() {
		for (uint lag : {4U, 8U}) {
			for (uint affectedRows : {511U, 512U, 513U, 516U}) {
				const uint height = lag + affectedRows;
				const uint delta = 128 * lag;
				for (bool amiga : {false, true}) {
					Common::Array<byte> data;
					data.resize(128 * height, 1);
					MacVenture::applyPPICVerticalPredictor(data, 128, height, lag, amiga);
					const uint count = amiga ? (affectedRows * 128) & 0xffff : affectedRows * 128;
					for (uint i = 0; i < data.size(); ++i) {
						const byte expected = i < delta + count ? byte((i / delta) % 2 == 0) : 1;
						TS_ASSERT_EQUALS(data[i], expected);
					}
				}
			}
		}
	}

	void test_vertical_predictor_short_owned_buffer() {
		Common::Array<byte> data;
		data.resize(11, 1);
		MacVenture::applyPPICVerticalPredictor(data, 2, 8, 4, true);
		for (uint i = 0; i < data.size(); ++i)
			TS_ASSERT_EQUALS(data[i], i < 8 ? 1 : 0);
		MacVenture::applyPPICVerticalPredictor(data, 128, 8, 4, true);
		TS_ASSERT_EQUALS(data.size(), 11U);
	}
};
