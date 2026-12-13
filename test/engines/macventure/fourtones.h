/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "common/endian.h"
#include "common/memstream.h"
#include "engines/macventure/fourtones.h"

class MacVentureFourToneTestSuite : public CxxTest::TestSuite {
private:
	Common::Array<byte> program() {
		Common::Array<byte> bytes;
		bytes.resize(512);
		memset(bytes.data(), 0, bytes.size());
		WRITE_BE_UINT32(bytes.data(), 0x0c400000);
		WRITE_BE_UINT16(bytes.data() + 4, 0x670c);
		for (uint voice = 0; voice < 4; ++voice) {
			const uint offset = 0x5e + voice * 8;
			WRITE_BE_UINT16(bytes.data() + offset, 0x41fa);
			WRITE_BE_UINT16(bytes.data() + offset + 2, 0x100 - offset - 2);
		}
		WRITE_BE_UINT16(bytes.data() + 0x82, 0x41fa);
		WRITE_BE_UINT16(bytes.data() + 0x84, 0xf0 - 0x84);
		WRITE_BE_UINT16(bytes.data() + 0x86, 0x45fa);
		WRITE_BE_UINT16(bytes.data() + 0x88, 0xe0 - 0x88);
		WRITE_BE_UINT16(bytes.data() + 0xd0, 0x307c);
		WRITE_BE_UINT16(bytes.data() + 0xd2, 1);
		WRITE_BE_UINT32(bytes.data() + 0xe4, 0x10000);
		memset(bytes.data() + 0xf0, 1, 8);
		bytes[0xf8] = 0xff;
		for (uint i = 0; i < 256; ++i)
			bytes[0x100 + i] = byte(i);
		return bytes;
	}

public:
	void test_alternate_music_entry_layouts() {
		for (uint layout = 0; layout < 2; ++layout) {
			Common::Array<byte> bytes;
			bytes.resize(768);
			memset(bytes.data(), 0, bytes.size());
			WRITE_BE_UINT32(bytes.data(), 0x0c400000);
			WRITE_BE_UINT16(bytes.data() + 4, layout ? 0x6700 : 0x671c);
			if (layout)
				WRITE_BE_UINT16(bytes.data() + 6, 0x000e);
			const uint wavePosition = layout ? 0x90 : 0x70;
			const uint notesPosition = layout ? 0xb4 : 0xaa;
			const uint ratesPosition = layout ? 0xb8 : 0xae;
			const uint waitPosition = layout ? 0x10a : 0xf8;
			for (uint voice = 0; voice < 4; ++voice) {
				const uint offset = wavePosition + voice * 8;
				WRITE_BE_UINT16(bytes.data() + offset, 0x41fa);
				WRITE_BE_UINT16(bytes.data() + offset + 2, 0x200 - offset - 2);
			}
			WRITE_BE_UINT16(bytes.data() + notesPosition, 0x41fa);
			WRITE_BE_UINT16(bytes.data() + notesPosition + 2, 0x190 - notesPosition - 2);
			WRITE_BE_UINT16(bytes.data() + ratesPosition, 0x45fa);
			WRITE_BE_UINT16(bytes.data() + ratesPosition + 2, 0x180 - ratesPosition - 2);
			WRITE_BE_UINT16(bytes.data() + waitPosition, layout ? 0x207c : 0x307c);
			if (layout)
				WRITE_BE_UINT32(bytes.data() + waitPosition + 2, 2);
			else
				WRITE_BE_UINT16(bytes.data() + waitPosition + 2, 2);
			WRITE_BE_UINT32(bytes.data() + 0x184, 0x10000);
			memset(bytes.data() + 0x190, 1, 4);
			bytes[0x194] = 0xff;
			for (uint i = 0; i < 256; ++i)
				bytes[0x200 + i] = byte(i);
			Common::MemoryReadStream stream(bytes.data(), bytes.size());
			Common::Array<byte> output;
			TS_ASSERT(MacVenture::decodeFourTone(stream, bytes.size(), output));
			TS_ASSERT_EQUALS(output.size(), 740U);
			TS_ASSERT_EQUALS(output[0], 1);
			TS_ASSERT_EQUALS(output[255], 0);
			bytes[waitPosition] = 0;
			Common::MemoryReadStream invalid(bytes.data(), bytes.size());
			TS_ASSERT(!MacVenture::decodeFourTone(invalid, bytes.size(), output));
			TS_ASSERT_EQUALS(output.size(), 740U);
		}
	}

	void test_wave_phase_continues_between_chords() {
		Common::Array<byte> bytes = program();
		Common::MemoryReadStream stream(bytes.data(), bytes.size());
		Common::Array<byte> output;
		TS_ASSERT(MacVenture::decodeFourTone(stream, bytes.size(), output));
		TS_ASSERT_EQUALS(output.size(), 740U);
		TS_ASSERT_EQUALS(output[0], 1);
		TS_ASSERT_EQUALS(output[254], 255);
		TS_ASSERT_EQUALS(output[255], 0);
		TS_ASSERT_EQUALS(output[370], 115);
	}

	void test_declared_payload_boundary_is_enforced() {
		Common::Array<byte> bytes = program();
		Common::MemoryReadStream stream(bytes.data(), bytes.size());
		Common::Array<byte> output;
		output.push_back(42);
		TS_ASSERT(!MacVenture::decodeFourTone(stream, bytes.size() - 1, output));
		TS_ASSERT_EQUALS(output.size(), 1U);
		TS_ASSERT_EQUALS(output[0], 42);
	}

	void test_invalid_note_is_rejected() {
		Common::Array<byte> bytes = program();
		bytes[0xf0] = 4;
		Common::MemoryReadStream stream(bytes.data(), bytes.size());
		Common::Array<byte> output;
		TS_ASSERT(!MacVenture::decodeFourTone(stream, bytes.size(), output));
		TS_ASSERT(output.empty());
	}

	void test_unterminated_sequence_is_rejected() {
		Common::Array<byte> bytes = program();
		memset(bytes.data() + 0xf0, 0, 16);
		Common::MemoryReadStream stream(bytes.data(), bytes.size());
		Common::Array<byte> output;
		TS_ASSERT(!MacVenture::decodeFourTone(stream, bytes.size(), output));
		TS_ASSERT(output.empty());
	}
};
