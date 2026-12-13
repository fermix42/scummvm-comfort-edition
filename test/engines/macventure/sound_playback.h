/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/sound_playback.h"

class MacVentureSoundPlaybackTestSuite : public CxxTest::TestSuite {
public:
	void test_callback_clock_keeps_fractional_phase_over_long_intervals() {
		MacVenture::SoundCallbackClock clock;
		TS_ASSERT_EQUALS(clock.advance(0), 0U);
		TS_ASSERT_EQUALS(clock.advance(16), 0U);
		TS_ASSERT_EQUALS(clock.advance(17), 1U);
		TS_ASSERT_EQUALS(clock.advance(407000), 24479U);
		TS_ASSERT_EQUALS(clock.advance(407000), 0U);
	}

	void test_fifo_underflow_reads_next_cell_instead_of_last_sample() {
		MacVenture::CustomSoundFifo fifo;
		Common::Array<byte> samples, pcm;
		samples.push_back(129);
		samples.push_back(130);
		samples.push_back(131);
		TS_ASSERT(fifo.queue(samples));
		fifo.renderFrame(pcm);
		TS_ASSERT_EQUALS(READ_LE_UINT16(pcm.data()), 64U);
		TS_ASSERT_EQUALS(READ_LE_UINT16(pcm.data() + 2), 128U);
		TS_ASSERT_EQUALS(READ_LE_UINT16(pcm.data() + 4), 192U);
		TS_ASSERT_EQUALS(READ_LE_UINT16(pcm.data() + 6), 0U);
		TS_ASSERT_EQUALS(fifo.remaining(), 0U);
	}

	void test_callback_clock_preserves_absolute_phase_and_handles_backend_wrap() {
		MacVenture::SoundCallbackClock clock;
		TS_ASSERT_EQUALS(clock.advance(1000), 0U);
		TS_ASSERT_EQUALS(clock.advance(1014), 0U);
		TS_ASSERT_EQUALS(clock.advance(1015), 1U);
		MacVenture::SoundCallbackClock wrapping;
		TS_ASSERT_EQUALS(wrapping.advance(0xfffffff0U), 0U);
		TS_ASSERT_EQUALS(wrapping.advance(20), 2U);
	}

	void test_unsigned_pcm_midpoint_and_extremes_keep_device_gain() {
		MacVenture::CustomSoundFifo fifo;
		Common::Array<byte> samples, pcm;
		samples.push_back(0);
		samples.push_back(128);
		samples.push_back(255);
		TS_ASSERT(fifo.queue(samples));
		fifo.renderFrame(pcm);
		TS_ASSERT_EQUALS(int16(READ_LE_UINT16(pcm.data())), -8192);
		TS_ASSERT_EQUALS(READ_LE_UINT16(pcm.data() + 2), 0U);
		TS_ASSERT_EQUALS(READ_LE_UINT16(pcm.data() + 4), 8128U);
	}

	void test_retained_ram_survives_empty_callbacks_and_overflow_rejects_transactionally() {
		MacVenture::CustomSoundFifo fifo;
		Common::Array<byte> samples, pcm;
		samples.resize(1024);
		for (uint i = 0; i < samples.size(); ++i)
			samples[i] = 129;
		TS_ASSERT(fifo.queue(samples));
		TS_ASSERT(!fifo.queue(samples));
		TS_ASSERT_EQUALS(fifo.remaining(), 1024U);
		fifo.drain(pcm);
		TS_ASSERT_EQUALS(pcm.size(), 2048U);
		fifo.renderFrame(pcm);
		for (uint i = 0; i < pcm.size(); i += 2)
			TS_ASSERT_EQUALS(READ_LE_UINT16(pcm.data() + i), 64U);
	}

	void test_final_callback_tail_is_drained_without_another_driver_tick() {
		MacVenture::CustomSoundFifo fifo;
		Common::Array<byte> samples, pcm;
		samples.resize(562);
		for (uint i = 0; i < samples.size(); ++i)
			samples[i] = 0x80;
		TS_ASSERT(fifo.queue(samples));
		fifo.renderFrame(pcm);
		TS_ASSERT_EQUALS(pcm.size(), 740U);
		TS_ASSERT_EQUALS(fifo.remaining(), 192U);
		fifo.drain(pcm);
		TS_ASSERT_EQUALS(pcm.size(), 384U);
		TS_ASSERT_EQUALS(fifo.remaining(), 0U);
	}

	void test_clearing_fifo_does_not_reset_fractional_device_rate() {
		MacVenture::CustomSoundFifo fifo;
		Common::Array<byte> pcm;
		for (uint i = 0; i < 24; ++i)
			fifo.renderFrame(pcm);
		fifo.clear();
		fifo.renderFrame(pcm);
		TS_ASSERT_EQUALS(pcm.size(), 742U);
	}

	void test_idle_callbacks_keep_sampling_phase_without_creating_audio() {
		MacVenture::CustomSoundFifo fifo;
		Common::Array<byte> pcm;
		fifo.skipFrames(24);
		TS_ASSERT_EQUALS(fifo.remaining(), 0U);
		fifo.renderFrame(pcm);
		TS_ASSERT_EQUALS(pcm.size(), 742U);
	}
};
