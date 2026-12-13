// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "common/memstream.h"
#include "common/util.h"
#include "macventure/amiga_tones.h"
#include "../../system/null_osystem.h"

class AmigaTonesTestSuite : public CxxTest::TestSuite {
	Common::Array<byte> timeline(const uint16 *periods, const byte *volumes, const byte *resets, uint count) {
		Common::MemoryWriteStreamDynamic stream(DisposeAfterUse::YES);
		stream.writeUint32BE(MKTAG('M', 'V', 'T', '1'));
		stream.writeUint16BE(2);
		stream.writeUint16BE(uint16(count));
		stream.writeByte(64);
		stream.writeByte(byte(-64));
		for (uint i = 0; i < count; ++i) {
			stream.writeUint32BE(1);
			stream.writeByte(resets[i]);
			stream.writeByte(0);
			stream.writeUint16BE(0);
			for (uint channel = 0; channel < 4; ++channel) {
				stream.writeUint16BE(periods[i]);
				stream.writeByte(channel ? 0 : volumes[i]);
				stream.writeByte(0);
				stream.writeUint16BE(0);
				stream.writeUint16BE(2);
			}
		}
		return Common::Array<byte>(stream.getData(), stream.size());
	}

	bool decode(const Common::Array<byte> &data, Common::Array<byte> &pcm) {
		Common::MemoryReadStream stream(data.data(), data.size());
		return MacVenture::decodeAmigaToneTimeline(stream, pcm, Audio::Paula::kFilterModeNone);
	}

public:
	void setUp() { Common::install_null_g_system_with_audio(); }
	void tearDown() { Common::uninstall_null_g_system(); }
	class ClockProbe : public Audio::Paula {
	public:
		ClockProbe() : Audio::Paula(true, 22050, 0, kFilterModeNone) { initialize(); }
		ClockProbe(uint32 clock) : Audio::Paula(true, 22050, 0, kFilterModeNone, 1, clock) { initialize(); }

	private:
		void initialize() {
			setChannelPanning(0, 0);
			setChannelData(0, _wave, _wave, 16, 16);
			setChannelPeriod(0, 400);
			setChannelVolume(0, 32);
			startPaula();
		}
		void interrupt() override {}
		int8 _wave[16] = {64, -64, 64, -64, 64, -64, 64, -64, 64, -64, 64, -64, 64, -64, 64, -64};
	};

	void test_default_paula_clock_stays_pal_and_ntsc_is_explicit() {
		ClockProbe original, pal(Audio::Paula::kPalPaulaClock), ntsc(Audio::Paula::kNtscPaulaClock);
		int16 a[1024], b[1024], c[1024];
		original.readBuffer(a, 1024);
		pal.readBuffer(b, 1024);
		ntsc.readBuffer(c, 1024);
		bool differs = false;
		for (uint i = 0; i < ARRAYSIZE(a); ++i) {
			TS_ASSERT_EQUALS(a[i], b[i]);
			differs |= a[i] != c[i];
		}
		TS_ASSERT(differs);
	}

	void test_pitch_changes_and_muted_voices_keep_phase_until_reset() {
		const uint16 periods[] = {100, 200, 200, 200, 200};
		const byte volumes[] = {32, 32, 0, 32, 32};
		const byte resets[] = {1, 0, 0, 0, 1};
		Common::Array<byte> pcm;
		TS_ASSERT(decode(timeline(periods, volumes, resets, 5), pcm));
		TS_ASSERT_EQUALS(pcm.size(), 20U);
		const int16 expected[] = {4080, -4080, 0, -4080, 4080};
		for (uint i = 0; i < 5; ++i) {
			TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + i * 4), expected[i]);
			TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + i * 4 + 2), 0);
		}
	}

	void test_hardware_voice_pairs_mix_to_their_stereo_channels() {
		const uint16 periods[] = {400};
		const byte volumes[] = {32};
		const byte resets[] = {15};
		Common::Array<byte> data = timeline(periods, volumes, resets, 1), pcm;
		data[28] = 16;
		data[36] = 8;
		data[44] = 16;
		TS_ASSERT(decode(data, pcm));
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data()), 6120);
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + 2), 3060);
	}

	void test_shared_a500_filter_attenuates_high_frequency_wave_energy() {
		const uint16 periods[] = {200};
		const byte volumes[] = {64}, resets[] = {1};
		Common::Array<byte> data = timeline(periods, volumes, resets, 1), dry, filtered;
		WRITE_BE_UINT32(data.data() + 10, 512);
		TS_ASSERT(decode(data, dry));
		Common::MemoryReadStream stream(data.data(), data.size());
		TS_ASSERT(MacVenture::decodeAmigaToneTimeline(stream, filtered));
		uint64 dryEnergy = 0, filteredEnergy = 0;
		for (uint i = 0; i < dry.size(); i += 4) {
			const int64 a = READ_LE_INT16(dry.data() + i), b = READ_LE_INT16(filtered.data() + i);
			dryEnergy += uint64(a * a);
			filteredEnergy += uint64(b * b);
		}
		TS_ASSERT(filteredEnergy > 0);
		TS_ASSERT(filteredEnergy < dryEnergy);
	}

	void test_invalid_metadata_never_publishes_partial_pcm() {
		const uint16 periods[] = {400};
		const byte volumes[] = {32}, resets[] = {1};
		const Common::Array<byte> valid = timeline(periods, volumes, resets, 1);
		Common::Array<byte> pcm;
		pcm.push_back(42);
		const uint offsets[] = {13, 14, 18, 20, 21, 22, 24};
		const byte values[] = {0, 16, 255, 65, 9, 255, 255};
		for (uint i = 0; i < ARRAYSIZE(offsets); ++i) {
			Common::Array<byte> invalid = valid;
			invalid[offsets[i]] = values[i];
			TS_ASSERT(!decode(invalid, pcm));
			TS_ASSERT_EQUALS(pcm.size(), 1U);
			TS_ASSERT_EQUALS(pcm[0], 42);
		}
		Common::Array<byte> extra = valid;
		extra.push_back(0);
		TS_ASSERT(!decode(extra, pcm));
		Common::Array<byte> oversized = valid;
		WRITE_BE_UINT32(oversized.data() + 10, 0xffffffffU);
		TS_ASSERT(!decode(oversized, pcm));
		TS_ASSERT_EQUALS(pcm[0], 42);
	}
};
