// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_TONES_H
#define MACVENTURE_AMIGA_TONES_H

#include "common/array.h"
#include "common/endian.h"
#include "common/stream.h"
#include "audio/mods/paula.h"

namespace MacVenture {

struct AmigaToneVoice {
	uint16 period;
	byte volume;
	byte stride;
	uint16 offset;
	uint16 length;
};

struct AmigaToneEvent {
	uint32 frames;
	byte reset;
	AmigaToneVoice voices[4];
};

class AmigaToneRenderer : private Audio::Paula {
public:
	AmigaToneRenderer(const Common::Array<byte> &wave, FilterMode filterMode, bool ledFilter = false) : Audio::Paula(true, 22050, 0, filterMode, 1, kNtscPaulaClock), _wave(wave) {
		for (uint channel = 0; channel < 4; ++channel)
			setChannelPanning(channel, channel == 0 || channel == 3 ? 0 : 255);
		setAudioFilter(ledFilter);
		startPaula();
	}

	void render(const AmigaToneEvent &event, int16 *output) {
		for (uint channel = 0; channel < 4; ++channel) {
			const AmigaToneVoice &voice = event.voices[channel];
			const AmigaToneVoice &previous = _previous[channel];
			if (_samples[channel].empty() || voice.offset != previous.offset || voice.length != previous.length || voice.stride != previous.stride) {
				Offset offset = getChannelOffset(channel);
				// Paula reserves short loops for silence and assumes each loop exceeds
				// the sampling step. Repeat short waves without changing their period.
				const uint length = voice.length * ((16 + voice.length - 1) / voice.length);
				_samples[channel].resize(length);
				for (uint i = 0; i < length; ++i)
					_samples[channel][i] = int8(_wave[voice.offset + ((i % voice.length) << voice.stride)]);
				setChannelData(channel, _samples[channel].data(), _samples[channel].data(), length, length);
				if (!(event.reset & (1U << channel))) {
					offset.int_off %= voice.length;
					setChannelOffset(channel, offset);
				}
			} else if (event.reset & (1U << channel)) {
				enableChannel(channel);
			}
			setChannelPeriod(channel, int16(voice.period));
			setChannelVolume(channel, voice.volume);
			_previous[channel] = voice;
		}
		readBuffer(output, int(event.frames * 2));
	}

private:
	void interrupt() override {}
	const Common::Array<byte> &_wave;
	Common::Array<int8> _samples[4];
	AmigaToneVoice _previous[4] = {};
};

/**
 * Decode borrowed user-supplied MVT1 wave/tone metadata into 22050 Hz stereo
 * signed 16-bit little-endian PCM. Output remains unchanged on invalid input.
 * The big-endian header contains the magic, 16-bit wave size and event count,
 * followed by signed 8-bit wave data. Each 40-byte event contains an output
 * frame count, a voice-reset mask, three zero bytes and four voice records
 * (period, volume, stride exponent, wave offset and sample count).
 */
inline bool decodeAmigaToneTimeline(Common::SeekableReadStream &stream, Common::Array<byte> &output, Audio::Paula::FilterMode filterMode = Audio::Paula::kFilterModeA500) {
	if (stream.size() < 10 || stream.size() > 4 * 1024 * 1024 || !stream.seek(0) || stream.readUint32BE() != MKTAG('M', 'V', 'T', '1'))
		return false;
	const uint waveSize = stream.readUint16BE();
	const uint count = stream.readUint16BE();
	if (waveSize < 2 || waveSize > 4096 || !count || uint64(8) + waveSize + uint64(count) * 40 != uint64(stream.size()))
		return false;
	Common::Array<byte> wave;
	wave.resize(waveSize);
	if (stream.read(wave.data(), wave.size()) != wave.size())
		return false;
	const uint32 maxFrames = 16 * 1024 * 1024 / 4;
	uint32 frames = 0;
	Common::Array<AmigaToneEvent> events;
	for (uint i = 0; i < count; ++i) {
		AmigaToneEvent event;
		event.frames = stream.readUint32BE();
		event.reset = stream.readByte();
		const byte reserved = stream.readByte();
		const uint16 reservedWord = stream.readUint16BE();
		if (!event.frames || event.frames > maxFrames - frames || event.reset > 15 || reserved || reservedWord)
			return false;
		frames += event.frames;
		for (AmigaToneVoice &voice : event.voices) {
			voice.period = stream.readUint16BE();
			voice.volume = stream.readByte();
			voice.stride = stream.readByte();
			voice.offset = stream.readUint16BE();
			voice.length = stream.readUint16BE();
			if (voice.period < 16 || voice.period > 32767 || voice.volume > 64 || voice.stride > 8 || !voice.length ||
				uint64(voice.offset) + (uint64(voice.length - 1) << voice.stride) >= wave.size())
				return false;
		}
		events.push_back(event);
	}
	if (stream.err())
		return false;
	Common::Array<byte> pcm;
	pcm.resize(frames * 4);
	Common::Array<int16> samples;
	samples.resize(frames * 2);
	AmigaToneRenderer renderer(wave, filterMode);
	uint32 frame = 0;
	for (const AmigaToneEvent &event : events) {
		renderer.render(event, samples.data() + frame * 2);
		frame += event.frames;
	}
	for (uint i = 0; i < samples.size(); ++i)
		WRITE_LE_UINT16(pcm.data() + i * 2, uint16(samples[i]));
	output.swap(pcm);
	return true;
}

} // namespace MacVenture

#endif
