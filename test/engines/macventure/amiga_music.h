// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "macventure/amiga_music.h"
#include "../../system/null_osystem.h"

class AmigaMusicTestSuite : public CxxTest::TestSuite {
public:
	void setUp() { Common::install_null_g_system_with_audio(); }
	void tearDown() { Common::uninstall_null_g_system(); }
	void test_four_voice_mix_duration_and_silence() {
		Common::Array<byte> notes, wave, pcm;
		const byte sequence[] = {0, 100, 100, 100, 0, 0, 0, 0};
		for (byte value : sequence)
			notes.push_back(value);
		wave.resize(256);
		for (byte &value : wave)
			value = 64;
		uint16 periods[12];
		for (uint16 &value : periods)
			value = 400;
		TS_ASSERT(MacVenture::renderAmigaMusic(notes, wave, periods, 0, 3, pcm, Audio::Paula::kFilterModeNone));
		TS_ASSERT_EQUALS(pcm.size(), 29988U);
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data()), 4080);
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + 1323 * 4), 3570);
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + 2), 0);
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + pcm.size() - 4), 510);
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + pcm.size() - 2), 0);
	}
	void testMutedRowsUseRestPeriodWithoutRestarting() {
		Common::Array<byte> notes, wave, muted;
		const byte sequence[] = {0, 100, 100, 100, 100, 100, 100, 100, 0, 100, 100, 100, 0, 0, 0, 0};
		for (byte value : sequence)
			notes.push_back(value);
		wave.resize(256);
		for (uint i = 0; i < wave.size(); ++i)
			wave[i] = byte(i);
		uint16 periods[12];
		for (uint16 &value : periods)
			value = 439;
		TS_ASSERT(MacVenture::renderAmigaMusic(notes, wave, periods, 0, 1, muted, Audio::Paula::kFilterModeNone));
		MacVenture::AmigaToneRenderer renderer(wave, Audio::Paula::kFilterModeNone);
		MacVenture::AmigaToneEvent event = {};
		event.frames = 441;
		for (MacVenture::AmigaToneVoice &voice : event.voices) {
			voice.period = 200;
			voice.length = 256;
		}
		Common::Array<int16> expected;
		expected.resize(1323 * 2);
		for (uint row = 0; row < 3; ++row) {
			event.reset = row ? 0 : 15;
			event.voices[0].period = row == 1 ? 200 : 439;
			event.voices[0].volume = row == 1 ? 0 : 32;
			renderer.render(event, expected.data() + row * 882);
		}
		for (uint frame = 0; frame < 1323; ++frame)
			TS_ASSERT_EQUALS(READ_LE_INT16(muted.data() + frame * 4), expected[frame * 2]);
	}
	void testDejaVuControlTimingPreservesMixLevels() {
		Common::Array<byte> notes, wave, nominal, timed;
		const byte sequence[] = {0, 100, 100, 100, 0, 0, 0, 0};
		for (byte value : sequence)
			notes.push_back(value);
		wave.resize(256);
		for (byte &value : wave)
			value = 64;
		uint16 periods[12];
		for (uint16 &value : periods)
			value = 400;
		TS_ASSERT(MacVenture::renderAmigaMusic(notes, wave, periods, 0, 5, nominal, Audio::Paula::kFilterModeNone, 1));
		TS_ASSERT(MacVenture::renderAmigaMusic(notes, wave, periods, 0, 5, timed, Audio::Paula::kFilterModeNone, 1, true));
		TS_ASSERT_EQUALS(nominal.size(), 21168U);
		TS_ASSERT_EQUALS(timed.size(), uint32(uint64(269053) * 22050 / 1000000) * 4);
		TS_ASSERT_EQUALS(READ_LE_INT16(timed.data()), READ_LE_INT16(nominal.data()));
		TS_ASSERT_EQUALS(READ_LE_INT16(timed.data() + 2), 0);
		const uint32 fadeFrame = uint32(uint64(105876) * 22050 / 1000000);
		TS_ASSERT_EQUALS(READ_LE_INT16(timed.data() + fadeFrame * 4), 3570);
		const Common::Array<byte> previous = timed;
		TS_ASSERT(!MacVenture::renderAmigaMusic(notes, wave, periods, 0, 3, timed, Audio::Paula::kFilterModeNone, 1, true));
		TS_ASSERT(timed == previous);
	}
	void testDejaVuVoiceSubmissionsRetainStereoOrder() {
		Common::Array<byte> notes, wave, pcm;
		const byte sequence[] = {48, 51, 39, 12, 0, 0, 0, 0};
		for (byte value : sequence)
			notes.push_back(value);
		wave.resize(256);
		for (byte &value : wave)
			value = 64;
		uint16 periods[12];
		for (uint16 &value : periods)
			value = 400;
		TS_ASSERT(MacVenture::renderAmigaMusic(notes, wave, periods, 0, 5, pcm, Audio::Paula::kFilterModeNone, 1, true));
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data()), 4080);
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + 20 * 4 + 2), 0);
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + 21 * 4 + 2), 4080);
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + 42 * 4 + 2), 8160);
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + 63 * 4), 4080);
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + 64 * 4), 8160);
	}
	void testDejaVuReplacementFinishesBeforeNewWrite() {
		Common::Array<byte> notes, wave, pcm;
		const byte sequence[] = {48, 51, 39, 12, 36, 51, 39, 12, 0, 0, 0, 0};
		for (byte value : sequence)
			notes.push_back(value);
		wave.resize(256);
		for (byte &value : wave)
			value = 64;
		uint16 periods[12];
		for (uint16 &value : periods)
			value = 400;
		TS_ASSERT(MacVenture::renderAmigaMusic(notes, wave, periods, 0, 5, pcm, Audio::Paula::kFilterModeNone, 1, true));
		const uint32 boundary = uint32(uint64(105876) * 22050 / 1000000);
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + (boundary - 1) * 4), 8160);
		for (uint frame = 0; frame < 17; ++frame) {
			TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + (boundary + frame) * 4), 4080);
			TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + (boundary + frame) * 4 + 2), 8160);
		}
		TS_ASSERT_EQUALS(READ_LE_INT16(pcm.data() + (boundary + 17) * 4), 8160);
		TS_ASSERT_EQUALS(pcm.size(), uint32(uint64(372880) * 22050 / 1000000) * 4);
	}
	void testLedFilterAttenuatesWithoutStereoLeakage() {
		Common::Array<byte> wave;
		wave.push_back(64);
		wave.push_back(192);
		MacVenture::AmigaToneRenderer unfiltered(wave, Audio::Paula::kFilterModeA500);
		MacVenture::AmigaToneRenderer filtered(wave, Audio::Paula::kFilterModeA500, true);
		MacVenture::AmigaToneEvent event = {};
		event.frames = 2048;
		event.reset = 1;
		for (MacVenture::AmigaToneVoice &voice : event.voices) {
			voice.period = 200;
			voice.length = 2;
		}
		event.voices[0].volume = 32;
		Common::Array<int16> original, attenuated;
		original.resize(event.frames * 2);
		attenuated.resize(event.frames * 2);
		unfiltered.render(event, original.data());
		filtered.render(event, attenuated.data());
		uint64 originalEnergy = 0, filteredEnergy = 0;
		for (uint frame = 128; frame < event.frames; ++frame) {
			const int32 before = original[frame * 2];
			const int32 after = attenuated[frame * 2];
			originalEnergy += before * before;
			filteredEnergy += after * after;
			TS_ASSERT_EQUALS(attenuated[frame * 2 + 1], 0);
		}
		TS_ASSERT(filteredEnergy > 0);
		TS_ASSERT(filteredEnergy < originalEnergy);
	}
	void test_changed_waveform_restarts_only_its_own_stereo_voice() {
		Common::Array<byte> notes, controlNotes, freshNotes, wave, changed, control, fresh;
		const byte sequence[] = {1, 2, 100, 100, 13, 2, 100, 100, 0, 0, 0, 0};
		for (byte value : sequence)
			notes.push_back(value);
		controlNotes = notes;
		controlNotes[4] = 1;
		for (uint i = 4; i < ARRAYSIZE(sequence); ++i)
			freshNotes.push_back(sequence[i]);
		wave.resize(256);
		for (uint i = 0; i < wave.size(); ++i)
			wave[i] = byte(i);
		uint16 periods[12];
		for (uint16 &value : periods)
			value = 439;
		TS_ASSERT(MacVenture::renderAmigaMusic(notes, wave, periods, 0, 1, changed, Audio::Paula::kFilterModeNone));
		TS_ASSERT(MacVenture::renderAmigaMusic(controlNotes, wave, periods, 0, 1, control, Audio::Paula::kFilterModeNone));
		TS_ASSERT(MacVenture::renderAmigaMusic(freshNotes, wave, periods, 0, 1, fresh, Audio::Paula::kFilterModeNone));
		bool rightRetainsPhase = false;
		for (uint frame = 0; frame < 441; ++frame) {
			TS_ASSERT_EQUALS(READ_LE_INT16(changed.data() + (441 + frame) * 4), READ_LE_INT16(fresh.data() + frame * 4));
			TS_ASSERT_EQUALS(READ_LE_INT16(changed.data() + (441 + frame) * 4 + 2), READ_LE_INT16(control.data() + (441 + frame) * 4 + 2));
			rightRetainsPhase |= READ_LE_INT16(changed.data() + (441 + frame) * 4 + 2) != READ_LE_INT16(fresh.data() + frame * 4 + 2);
		}
		TS_ASSERT(rightRetainsPhase);
	}

	void test_untrusted_sequence_and_wave_extents_do_not_publish_output() {
		Common::Array<byte> notes, wave, pcm;
		const byte sequence[] = {101, 100, 100, 100, 0, 0, 0, 0};
		for (byte value : sequence)
			notes.push_back(value);
		wave.resize(256);
		uint16 periods[12];
		for (uint16 &value : periods)
			value = 400;
		pcm.push_back(42);
		TS_ASSERT(!MacVenture::renderAmigaMusic(notes, wave, periods, 0, 3, pcm));
		notes[0] = 0;
		TS_ASSERT(!MacVenture::renderAmigaMusic(notes, wave, periods, 16, 3, pcm));
		notes[7] = 1;
		TS_ASSERT(!MacVenture::renderAmigaMusic(notes, wave, periods, 0, 3, pcm));
		notes[7] = 0;
		TS_ASSERT(!MacVenture::renderAmigaMusic(notes, wave, periods, 0, 0, pcm));
		periods[0] = 0;
		TS_ASSERT(!MacVenture::renderAmigaMusic(notes, wave, periods, 0, 3, pcm));
		TS_ASSERT_EQUALS(pcm.size(), 1U);
		TS_ASSERT_EQUALS(pcm[0], 42);
	}
};
