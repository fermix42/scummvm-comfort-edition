// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_MUSIC_H
#define MACVENTURE_AMIGA_MUSIC_H

#include "common/array.h"
#include "common/stream.h"
#include "common/util.h"
#include "macventure/amiga_tones.h"

namespace MacVenture {

/** Submit the selected score's independent voice changes in channel order. */
inline void renderAmigaDejaVuSubmissions(AmigaToneRenderer &renderer, const AmigaToneEvent &event,
										 const AmigaToneEvent &previous, const byte *notes, const byte *previousNotes,
										 byte existingVoices, bool initial, bool fade, int16 *output) {
	byte channels[4];
	uint count = 0;
	for (uint channel = 0; channel < 4; ++channel) {
		if (initial || fade || notes[channel] != previousNotes[channel])
			channels[count++] = byte(channel);
	}
	if (!count || (count == 1 && !(event.reset & existingVoices))) {
		renderer.render(event, output);
		return;
	}
	const uint16 initialMicros[] = {0, 962, 1914, 2885};
	AmigaToneEvent pending = initial ? event : previous;
	pending.reset = 0;
	if (initial) {
		for (AmigaToneVoice &voice : pending.voices)
			voice.volume = 0;
	}
	uint32 offset = 0;
	uint32 elapsedMicros = 0;
	const auto advance = [&](uint32 micros) {
		const uint32 next = MIN<uint32>(event.frames, (micros * 22050 + 500000) / 1000000);
		if (next > offset) {
			pending.frames = next - offset;
			renderer.render(pending, output + offset * 2);
			pending.reset = 0;
			offset = next;
		}
	};
	for (uint i = 0; i < count; ++i) {
		const byte channel = channels[i];
		if (initial) {
			elapsedMicros = initialMicros[channel];
		} else if (i) {
			const byte prior = channels[i - 1];
			uint32 service = notes[prior] < 100 ? 400 : 247;
			if (event.reset & (1U << prior))
				service = existingVoices & (1U << prior) ? 912 : 944;
			elapsedMicros += service + 18 * (channel - prior);
		}
		advance(elapsedMicros);
		if (!initial && (event.reset & existingVoices & (1U << channel))) {
			// Finish the old write before submitting its replacement buffer.
			pending.voices[channel].volume = 0;
			elapsedMicros += 783;
			advance(elapsedMicros);
		}
		pending.voices[channel] = event.voices[channel];
		pending.reset |= event.reset & (1U << channel);
	}
	pending.frames = event.frames - offset;
	renderer.render(pending, output + offset * 2);
}

/** Render bounded 22050 Hz stereo S16LE PCM from borrowed four-voice sequence data.
 * dejaVuProfile selects the embedded Deja Vu score's NTSC service profile.
 */
inline bool renderAmigaMusic(const Common::Array<byte> &notes, const Common::Array<byte> &wave,
							 const uint16 *periods, uint banks, uint ticks, Common::Array<byte> &output,
							 Audio::Paula::FilterMode filterMode = Audio::Paula::kFilterModeA500, uint fadeTicks = 2, bool dejaVuProfile = false) {
	if (notes.size() < 8 || notes.size() > 65536 || notes.size() % 4 || wave.size() < 256 || wave.size() > 1024 || wave.size() % 256 || !ticks || ticks > 60 || !fadeTicks || fadeTicks > 60)
		return false;
	for (uint i = 0; i < 12; ++i) {
		if (periods[i] < 100 || periods[i] > 1000)
			return false;
	}

	uint rows = 0;
	while (rows * 4 < notes.size() && (notes[rows * 4] || notes[rows * 4 + 1] || notes[rows * 4 + 2] || notes[rows * 4 + 3])) {
		for (uint channel = 0; channel < 4; ++channel) {
			if (notes[rows * 4 + channel] > 100 || ((banks >> (4 + channel * 2)) & 3) * 256 >= wave.size())
				return false;
		}
		++rows;
	}
	if (!rows || rows * 4 + 4 != notes.size())
		return false;
	if (dejaVuProfile && (ticks != 5 || fadeTicks != 1))
		return false;
	const uint32 rate = 22050;
	const uint fadeDuration = 7 * fadeTicks;
	const uint32 maxFrames = 16 * 1024 * 1024 / 4;
	if ((uint64(rows) * ticks + fadeDuration) * rate / 50 > maxFrames)
		return false;
	Common::Array<uint32> frameEnds;
	uint64 elapsedMicros = 0;
	byte timingStride[4] = {255, 255, 255, 255};
	for (uint row = 0; row < rows; ++row) {
		uint32 duration = ticks * 20000;
		if (dejaVuProfile) {
			// Steady-state service and control costs in the selected NTSC profile.
			// Keep these separate from the DOS tick and from other titles' scores.
			duration += 1853 + (row ? 250 : 4023);
			for (uint channel = 0; channel < 4; ++channel) {
				const byte note = notes[row * 4 + channel];
				if (row && note != notes[(row - 1) * 4 + channel]) {
					duration += note < 100 ? 401 : 247;
					if (note < 100 && timingStride[channel] != note / 12)
						duration += timingStride[channel] == 255 ? 543 : 1323;
				}
				if (note < 100)
					timingStride[channel] = note / 12;
			}
		}
		for (uint tick = 1; tick <= ticks; ++tick)
			frameEnds.push_back(uint32((elapsedMicros + uint64(duration) * tick / ticks) * rate / 1000000));
		elapsedMicros += duration;
	}
	for (uint step = 0; step < 7; ++step) {
		const uint32 duration = fadeTicks * 20000 + (dejaVuProfile ? 3311 : 0);
		for (uint tick = 1; tick <= fadeTicks; ++tick)
			frameEnds.push_back(uint32((elapsedMicros + uint64(duration) * tick / fadeTicks) * rate / 1000000));
		elapsedMicros += duration;
	}
	const uint32 frames = frameEnds.back();
	if (frames > maxFrames)
		return false;
	Common::Array<byte> pcm;
	pcm.resize(frames * 4);
	Common::Array<int16> samples;
	samples.resize(frames * 2);
	AmigaToneRenderer renderer(wave, filterMode, dejaVuProfile);
	AmigaToneEvent event = {};
	bool started[4] = {};
	for (uint channel = 0; channel < 4; ++channel) {
		event.voices[channel].period = periods[0];
		event.voices[channel].offset = uint16(((banks >> (4 + channel * 2)) & 3) * 256);
		event.voices[channel].length = 256;
	}
	uint32 frame = 0;
	for (uint tick = 0; tick < rows * ticks + fadeDuration; ++tick) {
		const AmigaToneEvent previous = event;
		byte existingVoices = 0;
		for (uint channel = 0; channel < 4; ++channel) {
			if (started[channel])
				existingVoices |= 1U << channel;
		}
		const uint row = MIN<uint>(tick / ticks, rows - 1);
		const uint volume = tick < rows * ticks ? 32 : 28 - MIN<uint>(6, (tick - rows * ticks) / fadeTicks) * 4;
		event.reset = tick ? 0 : 15;
		for (uint channel = 0; channel < 4; ++channel) {
			const byte note = notes[row * 4 + channel];
			AmigaToneVoice &voice = event.voices[channel];
			voice.volume = byte(note < 100 ? volume : 0);
			if (note < 100) {
				voice.period = periods[note % 12];
				const byte stride = note / 12;
				if (!started[channel] || voice.stride != stride)
					event.reset |= 1U << channel;
				started[channel] = true;
				voice.stride = stride;
				voice.length = uint16(256 >> voice.stride);
			} else {
				voice.period = 200;
			}
		}
		const uint32 nextFrame = frameEnds[tick];
		event.frames = nextFrame - frame;
		const bool fade = tick >= rows * ticks;
		if (dejaVuProfile && ((!fade && tick % ticks == 0) || (fade && (tick - rows * ticks) % fadeTicks == 0))) {
			renderAmigaDejaVuSubmissions(renderer, event, previous, notes.data() + row * 4,
										 row ? notes.data() + (row - 1) * 4 : nullptr, existingVoices, tick == 0, fade, samples.data() + frame * 2);
		} else {
			renderer.render(event, samples.data() + frame * 2);
		}
		frame = nextFrame;
	}
	for (uint i = 0; i < samples.size(); ++i)
		WRITE_LE_UINT16(pcm.data() + i * 2, uint16(samples[i]));
	output = pcm;
	return true;
}

/** Read an owned archive member containing periods, one waveform and score rows. */
inline bool renderAmigaEmbeddedScore(Common::SeekableReadStream &stream, uint ticks, uint fadeTicks, Common::Array<byte> &output, uint waveSize = 256, uint banks = 0, bool dejaVuProfile = false) {
	if (waveSize < 256 || waveSize > 1024 || waveSize % 256 || stream.size() < 24 + waveSize + 8 ||
		stream.size() > 24 + waveSize + 65536 || (stream.size() - 24 - waveSize) % 4 || !stream.seek(0))
		return false;
	uint16 periods[12];
	for (uint i = 0; i < 12; ++i)
		periods[i] = stream.readUint16BE();
	Common::Array<byte> wave, notes;
	wave.resize(waveSize);
	notes.resize(uint32(stream.size() - 24 - waveSize));
	if (stream.read(wave.data(), wave.size()) != wave.size() || stream.read(notes.data(), notes.size()) != notes.size() || stream.err())
		return false;
	return renderAmigaMusic(notes, wave, periods, banks, ticks, output, Audio::Paula::kFilterModeA500, fadeTicks, dejaVuProfile);
}
} // namespace MacVenture
#endif
