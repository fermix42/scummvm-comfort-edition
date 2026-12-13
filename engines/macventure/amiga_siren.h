// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_SIREN_H
#define MACVENTURE_AMIGA_SIREN_H

#include "macventure/amiga_tones.h"

namespace MacVenture {

/** Produce a finite siren using a calibrated NTSC reference timing profile. */
inline void buildAmigaSirenEvents(Common::Array<AmigaToneEvent> &output) {
	// Busy-loop durations are cue-specific calibration, not an OS or CPU clock.
	const uint32 stepNanoseconds[] = {939453, 809569, 647089, 818404};
	const uint32 holdNanoseconds[] = {88821598, 70278805, 86955979};
	uint64 elapsedNanoseconds = 0;
	uint32 frame = 0;
	Common::Array<AmigaToneEvent> events;
	AmigaToneEvent event = {};
	for (AmigaToneVoice &voice : event.voices) {
		voice.period = 200;
		voice.length = 2;
	}
	const auto append = [&](uint32 nanoseconds, uint16 firstPeriod, byte firstVolume, uint16 secondPeriod, byte secondVolume, byte reset = 0) {
		elapsedNanoseconds += nanoseconds;
		const uint32 nextFrame = uint32((elapsedNanoseconds * 22050 + 500000000) / 1000000000);
		event.frames = nextFrame - frame;
		event.reset = reset;
		event.voices[0].period = firstPeriod;
		event.voices[0].volume = firstVolume;
		event.voices[1].period = secondPeriod;
		event.voices[1].volume = secondVolume;
		events.push_back(event);
		frame = nextFrame;
	};
	byte firstVolume = 0, secondVolume = 0;
	for (int period = 3400; period > 1400; --period) {
		if (period % 64 == 0 && firstVolume < 64)
			++firstVolume;
		append(stepNanoseconds[0], period, firstVolume, 200, 0, period == 3400 ? 3 : 0);
	}
	append(holdNanoseconds[0], 1401, firstVolume, 200, 0);
	for (int period = 1400; period < 3900; ++period) {
		if (period % 64 == 0 && secondVolume < 64)
			++secondVolume;
		append(stepNanoseconds[1], period, 64, period - 80, secondVolume);
	}
	append(holdNanoseconds[1], 3899, 64, 3819, secondVolume);
	for (int period = 2500; period > 1300; --period)
		append(stepNanoseconds[2], period, firstVolume, period - 80, secondVolume);
	append(holdNanoseconds[2], 1301, firstVolume, 1221, secondVolume);
	for (int period = 1300; period < 5000; ++period) {
		if (period % 64 == 0 && firstVolume)
			--firstVolume;
		append(stepNanoseconds[3], period - 80, secondVolume, period, firstVolume);
		if (period > 2400 && period % 32 == 0 && secondVolume)
			--secondVolume;
	}
	output.swap(events);
}

inline bool renderAmigaSiren(const Common::Array<byte> &wave, Common::Array<byte> &output,
							 Audio::Paula::FilterMode filterMode = Audio::Paula::kFilterModeA500) {
	if (wave.size() != 2)
		return false;
	Common::Array<AmigaToneEvent> events;
	buildAmigaSirenEvents(events);
	uint32 frames = 0;
	for (const AmigaToneEvent &event : events)
		frames += event.frames;
	Common::Array<int16> samples;
	samples.resize(frames * 2);
	AmigaToneRenderer renderer(wave, filterMode, true);
	uint32 frame = 0;
	for (const AmigaToneEvent &event : events) {
		renderer.render(event, samples.data() + frame * 2);
		frame += event.frames;
	}
	Common::Array<byte> pcm;
	pcm.resize(frames * 4);
	for (uint i = 0; i < samples.size(); ++i)
		WRITE_LE_UINT16(pcm.data() + i * 2, uint16(samples[i]));
	output.swap(pcm);
	return true;
}

} // namespace MacVenture

#endif
