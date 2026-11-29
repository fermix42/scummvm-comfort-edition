/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../fm_player.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <cstdlib>
#include <new>
namespace {
bool countAssetAllocations = false;
size_t assetAllocations = 0;
} // namespace
void *operator new(size_t n) {
	if (countAssetAllocations && n >= 4096)
		++assetAllocations;
	if (void *p = std::malloc(n ? n : 1))
		return p;
	throw std::bad_alloc();
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, size_t) noexcept { std::free(p); }

using namespace Snatcher;
namespace {
unsigned checks = 0;
void check(bool b, const char *message) {
	++checks;
	if (!b) {
		std::fprintf(stderr, "FAIL FM player %u: %s\n", checks, message);
		std::exit(1);
	}
}
void put(std::vector<uint8_t> &b, size_t at, uint32_t value, unsigned n) {
	for (unsigned i = 0; i < n; ++i)
		b[at + i] = uint8_t(value >> ((n - i - 1) * 8));
}
struct Sink : FmSynthSink {
	std::vector<unsigned> resetEvents;
	std::vector<unsigned> keyEvents;
	std::vector<std::vector<unsigned>> carrierEvents;
	unsigned writes = 0, on = 0, off = 0;
	uint16_t lastFrequency = 0;
	uint8_t lastLevels[4] = {0, 0, 0, 0};
	bool reset(std::string &) override {
		++writes;
		return true;
	}
	bool instrument(unsigned, const FmInstrument &, std::string &) override {
		++writes;
		return true;
	}
	bool frequency(unsigned, uint16_t value, std::string &) override {
		lastFrequency = value;
		++writes;
		return true;
	}
	bool levels(unsigned, const uint8_t v[4], std::string &) override {
		for (unsigned i = 0; i < 4; ++i)
			lastLevels[i] = v[i];
		++writes;
		return true;
	}
	bool fastRelease(unsigned c, std::string &) override {
		resetEvents.push_back(0x2000 | (c << 8));
		++writes;
		++off;
		return true;
	}
	bool carrierLevels(unsigned c, const uint8_t values[4], uint8_t mask, std::string &) override {
		carrierEvents.push_back({c, mask, values[0], values[1], values[2], values[3]});
		++writes;
		for (unsigned i = 0; i < 4; ++i)
			if (mask & (1u << i))
				lastLevels[i] = values[i];
		return true;
	}
	bool key(unsigned c, bool value, std::string &) override {
		keyEvents.push_back((c << 1) | unsigned(value));
		++writes;
		if (value)
			++on;
		else
			++off;
		return true;
	}
	bool pan(unsigned c, uint8_t v, std::string &) override {
		resetEvents.push_back(0x1000 | (c << 8) | v);
		++writes;
		return true;
	}
	bool lfo(uint8_t, std::string &) override {
		++writes;
		return true;
	}
	bool renderPcm(uint32_t, std::vector<int16_t> &, std::string &) override { return false; }
	uint32_t sampleRate() const override { return 44100; }
};
void assets(std::vector<uint8_t> &main, std::vector<uint8_t> &fm, const std::vector<uint8_t> &seq) {
	main.assign(0x6600, 0);
	fm.assign(0x4000, 0);
	for (unsigned i = 0; i < 256; ++i) {
		put(fm, i * 4, 1024 + i * 26, 4);
		fm[1024 + i * 26] = 7;
	}
	for (unsigned i = 0; i < 128; ++i)
		put(main, 0x5fca + 2 * i, 0x200 + i * 4, 2);
	for (unsigned i = 0; i < 120; ++i)
		main[0x60ca + i] = 4;
	for (unsigned i = 0; i < 64; ++i) {
		main[0x3dc0 + i] = uint8_t(i);
		main[0x4332 + i] = uint8_t((i % 3 + 1) << 6);
	}
	main[0x4952] = 0x80;
	main[0x4953] = 0xc0;
	main[0x4954] = 0x40;
	main[0x4955] = 0;
	size_t at = 0x6142 + 63 * 8;
	main[at] = 1;
	put(main, 0x5586, uint32_t(seq.size() + 4), 2);
	put(fm, 0x2846, 4, 4);
	put(fm, 0x284a, 4, 4);
	for (size_t i = 0; i < seq.size(); ++i)
		fm[0x284e + i] = seq[i];
	put(fm, 0x1e00, 4, 4);
	put(fm, 0x1e04, 8, 4);
	put(fm, 0x1e08, 20, 4);
	const uint8_t effect[] = {0xe2, 0, 30, 250, 127, 100, 255};
	for (unsigned i = 0; i < sizeof(effect); ++i) {
		fm[0x1e0c + i] = effect[i];
		fm[0x1e18 + i] = effect[i];
	}
	for (unsigned cmd = 1; cmd <= 3; ++cmd) {
		at = 0x6142 + cmd * 8;
		main[at + 2] = 9;
		main[at + 3] = uint8_t(5 - cmd);
	}
	at = 0x6142 + 50 * 8;
	main[at + 1] = 1;
	main[at + 2] = 8;
	main[at + 3] = 1;
}
std::vector<uint8_t> read(const char *path) {
	std::ifstream in(path, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
} // namespace
int main(int argc, char **argv) {
	std::string error;
	std::vector<uint8_t> main, fm;
	Sink sink;
	FmPlayer player;
	std::vector<FmDrumEvent> drums;
	if (argc == 7 && std::string(argv[1]) == "--render") {
		main = read(argv[2]);
		fm = read(argv[3]);
		NativeFmSynthRenderer native;
		check(native.init(error) && player.load(main.data(), main.size(), fm.data(), fm.size(), error) && player.start(uint16_t(std::strtoul(argv[4], nullptr, 0)), native, error), "render native source load");
		std::ofstream out(argv[6], std::ios::binary);
		check(bool(out), "private raw PCM output opens");
		uint64_t phase = 0;
		unsigned count = unsigned(std::strtoul(argv[5], nullptr, 0));
		for (unsigned tick = 0; tick < count; ++tick) {
			check(player.tick(native, drums, error), error.c_str());
			phase += UINT64_C(44100) * 10000000;
			uint32_t frames = uint32_t(phase / 599227434);
			phase %= 599227434;
			std::vector<int16_t> pcm;
			check(native.renderPcm(frames, pcm, error), error.c_str());
			for (int16_t v : pcm) {
				out.put(char(uint16_t(v) & 255));
				out.put(char(uint16_t(v) >> 8));
			}
		}
		check(bool(out), "private stereo44100 signed16LE output completes");
		return 0;
	}
	if (argc == 6 && std::string(argv[1]) == "--drums") {
		main = read(argv[2]);
		fm = read(argv[3]);
		check(player.load(main.data(), main.size(), fm.data(), fm.size(), error) && player.start(uint16_t(std::strtoul(argv[4], nullptr, 0)), sink, error), "percussion trace source load");
		unsigned count = unsigned(std::strtoul(argv[5], nullptr, 0));
		std::puts("tick,track,id,level5");
		for (unsigned tick = 0; tick < count; ++tick) {
			check(player.tick(sink, drums, error), error.c_str());
			for (const FmDrumEvent &event : drums)
				std::printf("%u,%u,%u,%u\n", tick + 1, unsigned(event.track), unsigned(event.id), unsigned(event.level5));
		}
		return 0;
	}
	if (argc == 6 && std::string(argv[1]) == "--trace") {
		main = read(argv[2]);
		fm = read(argv[3]);
		check(player.load(main.data(), main.size(), fm.data(), fm.size(), error) && player.start(uint16_t(std::strtoul(argv[4], nullptr, 0)), sink, error), "trace source load");
		unsigned count = unsigned(std::strtoul(argv[5], nullptr, 0));
		std::puts("tick,track,command,tempo,fraction,duration,remaining,gate,previous_gate,gate_remaining,note_level,instrument,transpose,pitch,volume,release,cursor,pan,pan_cycle,pan_countdown,pan_index,slide_ticks,slide_delay,slide_target,slide_increment,vibrato_delay,vibrato_phase,frequency_pitch");
		for (unsigned tick = 0; tick < count; ++tick) {
			check(player.tick(sink, drums, error), error.c_str());
			for (unsigned i = 0; i < 10; ++i) {
				const FmTrackState &t = *player.track(i);
				std::printf("%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%zu,%u,%u,%u,%u,%u,%u,%u,%d,%u,%u,%u\n", tick + 1, i, t.command, t.tempo, t.tempoFraction, t.duration, t.remaining, t.gate, t.previousGate, t.gateRemaining, t.noteLevel, t.instrument, t.transpose, t.pitch, t.volume, t.release, t.reader.cursor(), t.pan, t.panPeriod, t.panCountdown, t.panIndex, t.slideTicks, t.slideDelay, t.slideTarget, t.slideIncrement, t.vibratoWait, t.vibratoPhase, t.frequencyPitch);
			}
		}
		return 0;
	}
	if (argc == 4 && std::string(argv[1]) == "--original") {
		main = read(argv[2]);
		fm = read(argv[3]);
		check(player.load(main.data(), main.size(), fm.data(), fm.size(), error), "original source load");
		unsigned supported = 0, unsupported = 0;
		for (unsigned cmd = 1; cmd <= 122; ++cmd) {
			player.stop(sink, error);
			if (!player.start(uint16_t(cmd), sink, error)) {
				std::printf("UNAVAILABLE\t%u\t%s\n", cmd, error.c_str());
				continue;
			}
			unsigned ticks = 0, drumEvents = 0;
			bool ok = true;
			for (; ticks < 3600 && player.active(); ++ticks) {
				if (!player.tick(sink, drums, error)) {
					ok = false;
					break;
				}
				drumEvents += unsigned(drums.size());
			}
			std::printf("PROGRAM\t%u\t%u\t%u\t%u\t%u\t%s\n", cmd, unsigned(ok), ticks, drumEvents, unsigned(player.active()), ok ? "" : error.c_str());
			if (ok)
				++supported;
			else
				++unsupported;
		}
		std::printf("CORPUS\t%u\t%u\n", supported, unsupported);
		return 0;
	}
	assets(main, fm, {0xea, 255, 0xee, 127, 0xe2, 0, 19, 4, 64, 100, 255});
	check(player.load(main.data(), main.size(), fm.data(), fm.size(), error), "native tables load");
	check(player.start(63, sink, error) && player.musicActive(), "native music accepted without fake terminal");
	check(!player.load(main.data(), main.size(), fm.data(), fm.size(), error), "live source replacement requires explicit stop");
	unsigned before = sink.on;
	check(player.tick(sink, drums, error) && sink.on == before + 1 && player.track(0)->remaining == 4, "source tempo carry emits actual note");
	check(player.track(0)->gateRemaining == 2 && sink.lastLevels[0] == 13, "source gate and nonlinear carrier attenuation");
	check(player.tick(sink, drums, error) && player.track(0)->gateRemaining == 2, "source tempo fraction noncarry preserves musical gate");
	check(player.tick(sink, drums, error) && player.track(0)->gateRemaining == 1, "musical gate decrements only on carry");
	before = sink.off;
	check(player.tick(sink, drums, error) && sink.off == before + 1, "actual gate keyoff at source count");
	check(player.tick(sink, drums, error) && player.active(), "penultimate duration remains owned");
	check(player.tick(sink, drums, error) && !player.active(), "actual terminal retires source track");
	check(player.primaryCompletionSerial() == 1 && player.secondaryCompletionSerial() == 0, "natural final music track publishes primary completion once");
	check(player.tick(sink, drums, error) && player.primaryCompletionSerial() == 1, "inactive playback cannot duplicate natural completion");
	check(player.start(1, sink, error) && player.start(2, sink, error), "two secondary overlays for EOF publication");
	for (unsigned n = 0; n < 1000 && player.active(); ++n)
		check(player.tick(sink, drums, error), "overlay natural terminal updates");
	check(!player.active() && player.secondaryCompletionSerial() == 1 && player.primaryCompletionSerial() == 1, "only final overlay EOF publishes secondary completion");
	check(player.start(1, sink, error) && player.stop(sink, error) && player.secondaryCompletionSerial() == 1, "explicit cancellation is not a natural EOF notification");
	check(player.start(63, sink, error) && player.start(242, sink, error) && player.primaryCompletionSerial() == 1, "explicit source stop does not fabricate natural music EOF");
	check((player.completionPublication() & 192) == 64, "latest terminal overwrites earlier primary notification");
	assets(main, fm, {0xea, 255, 0xee, 127, 0xe2, 0, 19, 4, 64, 100, 255});
	check(player.load(main.data(), main.size(), fm.data(), fm.size(), error) && player.start(63, sink, error) && player.start(1, sink, error), "overlapping source completion publication fixture");
	for (unsigned n = 0; n < 6; ++n)
		check(player.tick(sink, drums, error), "primary terminal before overlay");
	check(player.primaryCompletionSerial() == 1 && player.secondaryCompletionSerial() == 0 && (player.completionPublication() & 192) == 128, "primary publication does not falsely finish live overlay");
	uint64_t primaryPublication = player.completionPublicationGeneration();
	for (unsigned n = 0; n < 1000 && player.active(); ++n)
		check(player.tick(sink, drums, error), "later overlay terminal");
	check(player.completionPublicationGeneration() == primaryPublication + 1 && (player.completionPublication() & 192) == 64, "unconsumed secondary publication replaces primary flags instead of OR");
	check(player.start(63, sink, error), "combined primary and secondary terminal flags fixture");
	while (player.active())
		check(player.tick(sink, drums, error), "combined terminal source updates");
	check((player.completionPublication() & 192) == 192, "final FM music terminal with no overlays publishes both flags");
	uint8_t retained = player.completionPublication();
	uint64_t generation = player.completionPublicationGeneration();
	for (unsigned repeat = 0; repeat < 16; ++repeat) {
		check(player.start(63, sink, error), "serial wrap source program");
		while (player.active())
			check(player.tick(sink, drums, error), "serial wrap terminal update");
	}
	check(player.completionPublicationGeneration() == generation + 16 && player.completionPublication() == retained, "sixteen unpublished notifications alias original four-bit serial despite monotonic provenance");
	assets(main, fm, {0xea, 255, 0xee, 127, 0xe2, 0, 19, 4, 64, 100, 255});
	const std::vector<uint8_t> shortSeq = {0xea, 255, 0xee, 127, 0xe2, 0, 19, 4, 64, 100, 255}, longSeq = {0xea, 255, 0xee, 127, 0xe2, 0, 19, 8, 64, 100, 255};
	main[0x6142 + 63 * 8 + 1] = 1;
	put(main, 0x5586, uint32_t(8 + shortSeq.size() + longSeq.size()), 2);
	put(fm, 0x284a, 8, 4);
	put(fm, 0x284e, uint32_t(8 + shortSeq.size()), 4);
	for (unsigned i = 0; i < shortSeq.size(); ++i)
		fm[0x2852 + i] = shortSeq[i];
	for (unsigned i = 0; i < longSeq.size(); ++i)
		fm[0x2852 + shortSeq.size() + i] = longSeq[i];
	check(player.load(main.data(), main.size(), fm.data(), fm.size(), error) && player.start(63, sink, error), "nonfinal FM terminal fixture");
	for (unsigned n = 0; n < 6; ++n)
		check(player.tick(sink, drums, error), "nonfinal terminal update");
	check(player.musicActive() && player.primaryCompletionSerial() == 0 && player.completionPublicationGeneration() == 1 && (player.completionPublication() & 192) == 64, "nonfinal FM terminal still publishes secondary no-overlay flag");
	while (player.active())
		check(player.tick(sink, drums, error), "remaining FM channel source updates");
	check(player.completionPublicationGeneration() == 2 && (player.completionPublication() & 192) == 192, "final FM terminal publishes both source flags");
	assets(main, fm, shortSeq);
	main[0x6142 + 63 * 8 + 2] = 4;
	check(player.load(main.data(), main.size(), fm.data(), fm.size(), error) && player.start(63, sink, error) && player.start(1, sink, error) && player.start(2, sink, error), "underlying channel terminal with both overlays");
	for (unsigned n = 0; n < 6; ++n)
		check(player.tick(sink, drums, error), "underlying terminal progression");
	check(!player.track(4)->active && !player.track(8)->active && player.track(9)->active && player.secondaryCompletionSerial() == 0 && (player.completionPublication() & 192) == 128, "underlying physical4 EOF drops only its paired overlay before publication");
	check(player.stop(sink, error), "finish source completion fixtures");
	check(player.start(243, sink, error), "origin mono source command");
	player.setGains(192, 112);
	check(player.stop(sink, error), "clear source tracks retains semantic origin");
	FmReplayOrigin origin = player.replayOrigin();
	FmPlayer reconstructed;
	Sink replaySink;
	check(reconstructed.load(main.data(), main.size(), fm.data(), fm.size(), error) && reconstructed.restoreReplayOrigin(origin, error) && reconstructed.semanticDigest() == player.semanticDigest(), "post-reset origin preserves counters publication mono and nondefault gains exactly");
	uint64_t originDigest = reconstructed.semanticDigest();
	FmReplayOrigin impossible = origin;
	impossible.version = 2;
	check(!reconstructed.restoreReplayOrigin(impossible, error) && reconstructed.semanticDigest() == originDigest, "unknown origin schema rejects transactionally");
	impossible = origin;
	impossible.warmup = 1;
	check(!reconstructed.restoreReplayOrigin(impossible, error) && reconstructed.semanticDigest() == originDigest, "non-cleared driver origin rejects");
	check(player.start(63, sink, error) && reconstructed.start(63, replaySink, error), "same new source command after retained origin");
	std::vector<FmDrumEvent> replayDrums;
	for (unsigned n = 0; n < 60; ++n)
		check(player.tick(sink, drums, error) && reconstructed.tick(replaySink, replayDrums, error) && player.semanticDigest() == reconstructed.semanticDigest() && player.activeVoiceMask() == reconstructed.activeVoiceMask() && drums.size() == replayDrums.size(), "post-reset logical voices sequence events and publication continuation exact");
	player.stop(sink, error);
	FmPerformanceData data;
	check(readFmPerformanceData(main.data(), main.size(), data, error), "performance source data");
	uint16_t frequency = 0;
	check(fmPitchFrequency(data, 0x1300, frequency, error) && frequency == 0x24c, "source integer pitch lookup");
	check(fmPitchFrequency(data, 0x1380, frequency, error) && frequency == 0x24e, "source fractional interpolation");
	check(fmPitchFrequency(data, 0x7800, frequency, error), "source full byte index includes bounded adjacent Main data");
	for (unsigned pitch = 0; pitch < 65536; ++pitch) {
		unsigned note = pitch >> 8;
		size_t at = 0x5fca + note * 2;
		uint16_t raw = uint16_t(unsigned(main[at]) * 256 + main[at + 1] + ((unsigned(main[0x60ca + note]) * (pitch & 255)) >> 8));
		check(fmPitchFrequency(data, uint16_t(pitch), frequency, error) && frequency == (raw & 0x3fff), "independent complete source lookup window and reserved-bit normalization");
	}
	check(!readFmPerformanceData(main.data(), 0x61c9, data, error), "truncated data rejected");
	for (unsigned level = 0; level < 128; ++level)
		for (unsigned volume = 0; volume < 128; ++volume) {
			int raw = int(level) - (127 - int(volume));
			unsigned expected = raw < 0 ? 0 : raw >= 128 ? 127
														 : (unsigned(raw) >> 1) + 64;
			check(fmChannelLevel(uint8_t(level), 0, uint16_t(volume << 8), 0, 255, 255, false) == expected, "independent nonlinear volume domain");
		}
	assets(main, fm, {0xea, 255, 0xee, 127, 0xe2, 0, 0xe6, 19, 2, 127, 100, 0xe7, 0, 255, 1});
	check(player.load(main.data(), main.size(), fm.data(), fm.size(), error) && player.start(63, sink, error), "native pitch and volume loop entry");
	for (unsigned i = 0; i < 10; ++i)
		check(player.tick(sink, drums, error), "source accumulating loop update");
	check(player.active() && player.track(0)->reader.loopPitch() > 0 && player.track(0)->reader.loopVolume() < 0, "source loop deltas retained without fabricated completion");
	check(player.stop(sink, error) && !player.active(), "explicit cancellation stops every source owner");
	assets(main, fm, {0xea, 255, 0xe2, 0, 0xf9, 1, 19, 2, 127, 100, 255});
	check(player.load(main.data(), main.size(), fm.data(), fm.size(), error) && player.start(63, sink, error), "unqualified ramp fixture enters source owner");
	before = sink.writes;
	uint64_t ticks = player.updates();
	check(!player.tick(sink, drums, error) && player.updates() == ticks && sink.writes == before && !error.empty(), "unknown musical arithmetic cannot partially produce events or complete");
	player.stop(sink, error);
	assets(main, fm, {0xea, 255, 0xe2, 0, 19, 100, 127, 100, 255});
	check(player.load(main.data(), main.size(), fm.data(), fm.size(), error) && player.start(63, sink, error), "native source priority fixture");
	bool accepted;
	check(player.start(1, sink, accepted, error) && accepted && player.track(9)->active, "effect claims overlay5");
	check(player.start(2, sink, accepted, error) && accepted && player.track(8)->active, "lower priority falls back to overlay4");
	before = sink.writes;
	check(player.start(3, sink, accepted, error) && !accepted && sink.writes == before, "both higher priority overlays reject without false callback");
	check(player.start(50, sink, accepted, error) && accepted && player.track(8)->command == 50 && player.track(9)->command == 50, "two-channel source effect replaces both owners");
	player.setGains(0, 255);
	uint8_t prior = player.track(0)->remaining;
	check(player.tick(sink, drums, error) && player.track(0)->remaining == prior && !player.track(0)->active && player.track(8)->active, "source low master gain retires music while overlays continue");
	player.setGains(255, 255);
	check(player.tick(sink, drums, error), "source gain restoration resumes owner");
	check(player.start(242, sink, accepted, error) && accepted && !player.active(), "source F2 retires music and overlays");
	before = sink.writes;
	check(player.start(243, sink, accepted, error) && accepted && player.start(244, sink, accepted, error) && accepted && sink.writes == before, "source mono commands defer generator writes until next pan");
	for (unsigned cmd = 245; cmd < 256; ++cmd)
		check(player.start(uint16_t(cmd), sink, accepted, error) && accepted && sink.writes == before, "source explicit RTS controls accepted without fake synthesis");
	check(player.start(240, sink, accepted, error) && !accepted, "source noncontrol gap rejected without ownership");
	check(player.start(241, sink, accepted, error) && accepted && !player.active(), "source F1 full native generator reset");
	// Source5306/54B8..5584 installs effect owners without writing the generator.
	// Music51E4 first calls578A: active music carrier mute, not keyoff.
	// Cached algorithm/TLs survive source assignments. Legacy retains old events.
	for (bool legacy : {false, true}) {
		FmPlayer request;
		Sink observed;
		assets(main, fm, {0xea, 255, 0xe2, 0, 19, 100, 127, 100, 255});
		check(request.load(main.data(), main.size(), fm.data(), fm.size(), error), "request source fixture");
		request.setSourceResetPublication(!legacy);
		check(request.start(50, observed, error), "two-channel ordinary effect request");
		check(observed.writes == (legacy ? 2u : 0u), "ordinary effect admission retains old physical owner until worker reset");
		observed.keyEvents.clear();
		check(request.start(63, observed, error), "music request replaces active overlays");
		if (!legacy) {
			check(observed.keyEvents.empty(), "music clear cannot invent keyoffs, including effect overlays");
		} else
			check(observed.keyEvents.size() > 6, "historical request policy remains explicitly distinct");
	}
	// A second request can arrive while the new descriptor has instrumentFF;
	// source cached algorithm/TLs still belong to its previous installed patch.
	{
		FmPlayer reset;
		Sink observed;
		assets(main, fm, {0xea, 255, 0xe2, 0, 19, 100, 127, 100, 255});
		check(reset.load(main.data(), main.size(), fm.data(), fm.size(), error) && reset.start(63, observed, error) && reset.tick(observed, drums, error), "cached patch source fixture");
		observed.keyEvents.clear();
		observed.carrierEvents.clear();
		check(reset.start(63, observed, error) && observed.keyEvents.empty() && observed.carrierEvents.size() == 1, "music replacement attenuates active carriers without keyoff");
		check(observed.carrierEvents[0] == std::vector<unsigned>({0, 15, 127, 127, 127, 127}) && reset.track(0)->instrument == 255 && reset.track(0)->cachedAlgorithm == 7, "new descriptor preserves actual previous patch cache");
		observed.carrierEvents.clear();
		check(reset.start(242, observed, error) && observed.carrierEvents.size() == 1 && observed.carrierEvents[0][1] == 15, "F2 uses retained patch before any new instrument event");
		check(!reset.replayOrigin().valid, "nonzero cached patch cannot masquerade as a cleared replay origin");
		check(reset.stop(observed, error) && reset.replayOrigin().valid, "real clear resets patch cache for supported origin");
	}
	{
		FmPlayer reset;
		Sink observed;
		const std::vector<uint8_t> sequence = {0xea, 255, 0xe2, 0, 19, 100, 127, 100, 255};
		assets(main, fm, sequence);
		main[0x6142 + 63 * 8 + 1] = 5;
		put(main, 0x5586, uint32_t(sequence.size() + 24), 2);
		for (unsigned ch = 0; ch < 6; ++ch)
			put(fm, 0x284a + ch * 4, 24, 4);
		for (size_t i = 0; i < sequence.size(); ++i)
			fm[0x284a + 24 + i] = sequence[i];
		check(reset.load(main.data(), main.size(), fm.data(), fm.size(), error) && reset.start(63, observed, error) && reset.tick(observed, drums, error) && reset.start(50, observed, error) && reset.tick(observed, drums, error), "six music voices and two sounding effect overlays");
		reset.setGains(0, 255);
		observed.keyEvents.clear();
		observed.carrierEvents.clear();
		check(reset.tick(observed, drums, error) && observed.keyEvents.empty() && reset.track(8)->active && reset.track(9)->active, "retiring music never keys off an active effect overlay");
		unsigned muted = 0;
		for (const auto &call : observed.carrierEvents)
			if (call[2] == 127 && call[3] == 127 && call[4] == 127 && call[5] == 127) {
				check(call[0] < 4, "only visible music carriers are attenuated");
				++muted;
			}
		check(muted == 4, "source music clear visits four visible owners while effects retain physical4/5");
	}
	// Independently rooted reset consumer:5A16 clears modulation before57CC.
	for (bool mono : {false, true}) {
		FmPlayer reset;
		Sink observed;
		assets(main, fm, {0xea, 255, 0xe2, 0, 0xf4, 0, 7, 0xf5, 0, 3, 19, 100, 127, 100, 255});
		check(reset.load(main.data(), main.size(), fm.data(), fm.size(), error) && reset.start(63, observed, error) && reset.tick(observed, drums, error) && reset.track(0)->pan == 0xf7, "authored source fixture owns nonzero AMS/FMS before reset");
		if (mono)
			check(reset.start(243, observed, error), "mono source policy before pending reset");
		check(reset.start(242, observed, error), "F2 establishes actual pending reset on all six voices");
		observed.resetEvents.clear();
		check(reset.tick(observed, drums, error) && observed.resetEvents.size() == 12, "inactive pending resets still publish pan then release once");
		for (unsigned ch = 0; ch < 6; ++ch) {
			unsigned expected = ch == 0 || mono ? 0xc0 : 0;
			check(observed.resetEvents[ch * 2] == (0x1000 | (ch << 8) | expected) && observed.resetEvents[ch * 2 + 1] == (0x2000 | (ch << 8)), "all physical channels preserve stereo/mono while clearing modulation before fast release");
			check(reset.track(ch)->pan == expected, "reset source pan state matches its actual publication");
		}
		observed.resetEvents.clear();
		check(reset.tick(observed, drums, error) && observed.resetEvents.empty(), "reset publication cannot repeat after pending flag clears");
	}
	{
		FmPlayer reset;
		Sink observed;
		assets(main, fm, {0xea, 255, 19, 100, 127, 100, 255});
		check(reset.load(main.data(), main.size(), fm.data(), fm.size(), error) && reset.start(50, observed, error), "two source effect slots acquire pending reset");
		reset.setGains(0, 255);
		observed.resetEvents.clear();
		check(reset.tick(observed, drums, error), "effect reset remains serviced while music is retired by gain policy");
		for (unsigned ch = 4; ch < 6; ++ch) {
			size_t at = 0;
			while (at < observed.resetEvents.size() && ((observed.resetEvents[at] >> 8) & 7) != ch)
				++at;
			check(at + 1 < observed.resetEvents.size() && observed.resetEvents[at] == (0x1000 | (ch << 8)) && observed.resetEvents[at + 1] == (0x2000 | (ch << 8)), "muted-music effect path preserves pan reset before fast release");
		}
	}
	// Count resource-sized allocations, not small event recording buffers.
	{
		FmPlayer realtime;
		Sink observed;
		assets(main, fm, {0xea, 255, 0xe2, 0, 19, 100, 127, 100, 255});
		check(realtime.load(main.data(), main.size(), fm.data(), fm.size(), error) && realtime.start(63, observed, error), "allocation fixture owns loaded assets");
		assetAllocations = 0;
		countAssetAllocations = true;
		bool good = true;
		for (unsigned i = 0; i < 8; ++i)
			good = realtime.tick(observed, drums, error) && good;
		countAssetAllocations = false;
		std::printf("FM callback resource allocations across 8 ticks: %zu\n", assetAllocations);
		check(good && assetAllocations == 0, "callback transactions must not copy resource-sized assets");
	}
	{
		std::vector<uint8_t> bytes(65536, 0xff);
		bytes[0] = 0xe0;
		bytes[1] = 1;
		FmSequenceReader reader;
		check(reader.start(bytes, 0, error), "sequence allocation fixture");
		bytes.clear();
		assetAllocations = 0;
		countAssetAllocations = true;
		FmSequenceReader copy = reader;
		FmSequenceEvent event;
		bool good = copy.next(event, error);
		countAssetAllocations = false;
		check(good && assetAllocations == 0 && reader.cursor() == 0 && copy.cursor() == 2, "reader transaction shares owned immutable bytes and isolates cursor");
		check(reader.next(event, error) && reader.cursor() == 2, "reader survives caller data release");
	}
	std::printf("FM player: %u checks,0 failures\n", checks);
	return 0;
}
