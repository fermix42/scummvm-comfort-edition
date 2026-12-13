/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/about_music.h"

class MacVentureAboutMusicTestSuite : public CxxTest::TestSuite {
private:
	Common::Array<byte> program() {
		Common::Array<byte> bytes;
		bytes.resize(8192);
		memset(bytes.data(), 0, bytes.size());
		WRITE_BE_UINT32(bytes.data(), 0x61000278);
		WRITE_BE_UINT16(bytes.data() + 0x462, 0x41fa);
		WRITE_BE_UINT16(bytes.data() + 0x464, 6000 - 0x464);
		WRITE_BE_UINT16(bytes.data() + 0x486, 0x43fa);
		WRITE_BE_UINT16(bytes.data() + 0x488, 0x700 - 0x488);
		for (uint i = 0; i < 256; ++i)
			bytes[6000 + i] = byte(i + 128);
		uint32 position = 0x700;
		auto rates = [&]() {
			for (uint i = 0; i < 4; ++i) {
				WRITE_BE_UINT32(bytes.data() + position, 0x10000);
				position += 4;
			}
		};
		for (uint i = 0; i < 8; ++i)
			rates();
		for (uint i = 0; i < 43; ++i) {
			WRITE_BE_UINT32(bytes.data() + position, 10);
			position += 4;
			rates();
		}
		WRITE_BE_UINT32(bytes.data() + position, 2);
		position += 4;
		rates();
		WRITE_BE_UINT32(bytes.data() + position, 0);
		position += 4;
		rates();
		rates();
		rates();
		return bytes;
	}

public:
	void test_score_markers_duration_and_phase() {
		MacVenture::AboutMusic music;
		TS_ASSERT(MacVenture::decodeUninvitedAboutMusic(program(), music));
		TS_ASSERT_EQUALS(music.openingTicks, 272U);
		TS_ASSERT_EQUALS(music.markers.size(), 43U);
		TS_ASSERT_EQUALS(music.markers.front(), 273U);
		TS_ASSERT_EQUALS(music.terminalTicks, 693U);
		TS_ASSERT_EQUALS(music.samples.size(), 881U * 370);
		TS_ASSERT_EQUALS(music.samples[0], 128);
		TS_ASSERT_EQUALS(music.samples[60 * 370], 129);
		TS_ASSERT_EQUALS(music.samples[70 * 370], 244);
		TS_ASSERT_EQUALS(music.samples[72 * 370], 245);
	}

	void test_bad_relative_pointer_preserves_output() {
		auto bytes = program();
		WRITE_BE_UINT16(bytes.data() + 0x464, 0x8000);
		MacVenture::AboutMusic music;
		music.samples.push_back(42);
		TS_ASSERT(!MacVenture::decodeUninvitedAboutMusic(bytes, music));
		TS_ASSERT_EQUALS(music.samples.size(), 1U);
		TS_ASSERT_EQUALS(music.samples[0], 42);
	}

	void test_score_payload_boundary() {
		auto bytes = program();
		WRITE_BE_UINT16(bytes.data() + 0x488, bytes.size() - 100 - 0x488);
		MacVenture::AboutMusic music;
		TS_ASSERT(!MacVenture::decodeUninvitedAboutMusic(bytes, music));
		TS_ASSERT(music.samples.empty());
	}

	void test_premature_stop_is_rejected() {
		auto bytes = program();
		WRITE_BE_UINT32(bytes.data() + 0x780, 0);
		MacVenture::AboutMusic music;
		TS_ASSERT(!MacVenture::decodeUninvitedAboutMusic(bytes, music));
	}

	void test_output_expansion_is_bounded() {
		auto bytes = program();
		for (uint i = 0; i < 43; ++i)
			WRITE_BE_UINT32(bytes.data() + 0x780 + i * 20, 3600);
		MacVenture::AboutMusic music;
		TS_ASSERT(!MacVenture::decodeUninvitedAboutMusic(bytes, music));
		TS_ASSERT(music.samples.empty());
	}

	void test_short_wrapper_is_rejected() {
		auto bytes = program();
		bytes.resize(0xf1d);
		MacVenture::AboutMusic music;
		TS_ASSERT(!MacVenture::decodeUninvitedAboutMusic(bytes, music));
	}
};
