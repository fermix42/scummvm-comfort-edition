/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../fm_synth.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
using namespace Snatcher;
namespace {
unsigned checks = 0;
void check(bool value, const char *label) {
	++checks;
	if (!value) {
		std::fprintf(stderr, "FM synth failure: %s (%u)\n", label, checks);
		std::exit(1);
	}
}
FmInstrument tone() {
	FmInstrument value = {};
	value.source[0] = 7;
	value.algorithm = 7;
	for (unsigned op = 0; op < 4; ++op) {
		uint8_t *p = value.source + 1 + 6 * op;
		p[0] = 1;
		p[1] = 24;
		p[2] = 31;
		p[3] = 0;
		p[4] = 0;
		p[5] = 15;
	}
	return value;
}
void startTone(FmSynthSink &sink, uint8_t pan, std::string &error) {
	uint8_t levels[4] = {24, 24, 24, 24};
	check(sink.reset(error) && sink.instrument(0, tone(), error) && sink.pan(0, pan, error) && sink.frequency(0, 0x2400, error) && sink.levels(0, levels, error) && sink.key(0, true, error), "source-ordered tone setup");
}
uint64_t digest(const std::vector<int16_t> &samples) {
	uint64_t value = 14695981039346656037ULL;
	for (int16_t sample : samples) {
		value ^= uint8_t(sample);
		value *= 1099511628211ULL;
		value ^= uint8_t(uint16_t(sample) >> 8);
		value *= 1099511628211ULL;
	}
	return value;
}
} // namespace
int main(int argc, char **argv) {
	std::string error;
	std::vector<FmSynthWrite> writes;
	const uint8_t carriers[8] = {8, 8, 8, 8, 10, 14, 14, 15};
	for (unsigned algorithm = 0; algorithm < 8; ++algorithm) {
		check(fmCarrierMask(uint8_t(algorithm)) == carriers[algorithm], "original algorithm carrier masks");
		for (unsigned channel = 0; channel < 6; ++channel) {
			FmInstrument value = {};
			for (unsigned i = 0; i < 25; ++i)
				value.source[i] = uint8_t(i + 1);
			value.source[0] = uint8_t(0x28 + algorithm);
			check(encodeFmInstrument(channel, value, writes, error) && writes.size() == 25, "all6voices and8algorithms patch extent");
			check(writes[0].part == channel / 3 && writes[0].address == 0xb0 + channel % 3 && writes[0].value == value.source[0], "source algorithm and feedback");
			const unsigned offsets[] = {0, 8, 4, 12};
			for (unsigned op = 0; op < 4; ++op)
				for (unsigned parameter = 0; parameter < 6; ++parameter) {
					const FmSynthWrite &w = writes[1 + op * 6 + parameter];
					uint8_t expected = parameter == 1 && (carriers[algorithm] & (1u << op)) ? 255 : value.source[1 + op * 6 + parameter];
					check(w.part == channel / 3 && w.address == 0x30 + offsets[op] + channel % 3 + 16 * parameter && w.value == expected, "source operator permutation, carrier muting and parameter mapping");
				}
		}
	}
	check(fmCarrierMask(8) == 0 && fmCarrierMask(255) == 0, "unknown algorithms are not guessed");
	for (unsigned channel = 0; channel < 6; ++channel) {
		for (uint16_t frequency : {uint16_t(0), uint16_t(1), uint16_t(255), uint16_t(256), uint16_t(0x3fff)}) {
			check(encodeFmFrequency(channel, frequency, writes, error) && writes.size() == 2 && writes[0].part == channel / 3 && writes[0].address == 0xa4 + channel % 3 && writes[0].value == frequency >> 8 && writes[1].address == 0xa0 + channel % 3 && writes[1].value == uint8_t(frequency), "high frequency latch precedes low source frequency");
		}
		check(encodeFmKey(channel, true, writes, error) && writes[0].part == 0 && writes[0].address == 0x28 && writes[0].value == 0xf0 + (channel < 3 ? channel : channel + 1), "source6voice key routing");
		check(encodeFmKey(channel, false, writes, error) && writes[0].value == (channel < 3 ? channel : channel + 1), "keyoff preserves source channel");
		check(encodeFmPan(channel, 0xf7, writes, error) && writes[0].address == 0xb4 + channel % 3 && writes[0].value == 0xf7, "pan andfullhardware modulation field preserved");
		uint8_t levels[4] = {0, 1, 64, 127};
		check(encodeFmLevels(channel, levels, writes, error) && writes[1].address == 0x48 + channel % 3 && writes[2].address == 0x44 + channel % 3, "source operator level permutation");
	}
	for (unsigned channel = 0; channel < 6; ++channel) {
		check(encodeFmFastRelease(channel, writes, error) && writes.size() == 5, "fast release exact source extent");
		for (unsigned op = 0; op < 4; ++op)
			check(writes[op].part == channel / 3 && writes[op].address == 0x80 + 4 * op + channel % 3 && writes[op].value == 0xff, "fast release source RR write order");
		check(writes[4].part == 0 && writes[4].address == 0x28 && writes[4].value == (channel < 3 ? channel : channel + 1), "fast release falls through source keyoff");
	}
	for (unsigned algorithm = 0; algorithm < 8; ++algorithm)
		for (unsigned channel = 0; channel < 6; ++channel) {
			uint8_t levels[4] = {11, 22, 33, 44};
			check(encodeFmCarrierLevels(channel, levels, carriers[algorithm], writes, error), "source carrier-only dynamic level writes");
			unsigned count = 0;
			for (unsigned op = 0; op < 4; ++op)
				if (carriers[algorithm] & (1u << op))
					++count;
			check(writes.size() == count, "modulator level not rewritten by note/gain changes");
			unsigned at = 0;
			const unsigned offsets[] = {0, 8, 4, 12};
			for (int op = 3; op >= 0; --op)
				if (carriers[algorithm] & (1u << op)) {
					const FmSynthWrite &w = writes[at++];
					check(w.part == channel / 3 && w.address == 0x40 + offsets[op] + channel % 3 && w.value == levels[op], "source dynamic carrier writes preserve exact descending operator chronology");
				}
		}
	std::vector<FmSynthWrite> prior = writes;
	check(!encodeFmFrequency(0, 0x4000, writes, error) && writes.size() == prior.size() && writes[0].value == prior[0].value, "invalid frequency rejects transactionally");
	check(!encodeFmKey(6, true, writes, error) && !encodeFmPan(99, 0, writes, error), "invalid channels reject");
	uint8_t bad[4] = {0, 0, 128, 0};
	check(!encodeFmLevels(0, bad, writes, error) && !encodeFmLevels(0, nullptr, writes, error), "invalid attenuation rejects");
	FmOutputCoupling coupling;
	int64_t priorStep = 1000 * 65536;
	check(coupling.process(priorStep, 44100) == priorStep, "coupling step begins at input with no fitted gain");
	for (unsigned i = 0; i < 16384; ++i) {
		int64_t now = coupling.process(INT64_C(1000) * 65536, 44100);
		check(now >= 0 && now <= priorStep, "source-derived coupling decays DC monotonically");
		priorStep = now;
	}
	check(priorStep < 65536, "constant DC decays below one S16 unit");
	coupling.reset();
	check(coupling.process(0, 44100) == 0 && coupling.process(1000 * 65536, 44100) == 1000 * 65536, "coupling reset eliminates previous signal history");
	NativeFmSynthRenderer whole, partitioned;
	startTone(whole, 0xc0, error);
	startTone(partitioned, 0xc0, error);
	std::vector<int16_t> actual, expected, chunk;
	check(whole.renderPcm(44100, expected, error), "one bounded synthetic tone render");
	const unsigned sizes[] = {1, 735, 736, 17, 4096, 3, 31, 882};
	unsigned cursor = 0;
	while (cursor < 44100) {
		unsigned count = sizes[cursor % 8];
		if (count > 44100 - cursor)
			count = 44100 - cursor;
		check(partitioned.renderPcm(count, chunk, error), "variable callback pull");
		actual.insert(actual.end(), chunk.begin(), chunk.end());
		cursor += count;
	}
	check(actual == expected, "sample and bus timing independent of callback partition");
	check(whole.renderedFrames() == 44100 && partitioned.renderedFrames() == 44100 && !whole.pendingWrites(), "render extent and pending writes settle");
	size_t nonzero = 0;
	for (size_t i = 0; i < expected.size(); i += 2) {
		nonzero += expected[i] != 0;
		check(expected[i] == expected[i + 1], "centerpan stereo output equal");
	}
	check(nonzero > 1000, "backend produces real nonzero sound");
	// No render call is a precise pause; reset drops old bus/output state.
	std::vector<int16_t> nextA, nextB;
	check(whole.renderPcm(441, nextA, error) && partitioned.renderPcm(441, nextB, error) && nextA == nextB, "paused owner resumes at identical synthesis state");
	startTone(partitioned, 0xc0, error);
	check(partitioned.renderPcm(44100, actual, error) && actual == expected, "reset/replay drops stale output and is deterministic");
	NativeFmSynthRenderer silent;
	check(silent.renderPcm(4096, actual, error) && std::find_if(actual.begin(), actual.end(), [](int16_t v) { return v != 0; }) == actual.end(), "fresh unkeyed output is digital silence");
	NativeFmSynthRenderer left;
	startTone(left, 0x80, error);
	check(left.renderPcm(44100, actual, error), "left pan render");
	uint64_t energy[2] = {0, 0};
	for (size_t i = 4096; i < actual.size(); ++i)
		energy[i & 1] += uint64_t(int64_t(actual[i]) * actual[i]);
	check(energy[0] > energy[1] * 16, "source pan dominates correct channel; documentedYM2612ladder leakage retained");
	NativeFmSynthRenderer modulated;
	startTone(modulated, 0xc7, error);
	check(modulated.lfo(15, error) && modulated.renderPcm(44100, actual, error) && actual != expected, "full3bitFMS andhardwareLFO generate actual modulation");
	NativeFmSynthRenderer saturated;
	for (unsigned i = 0; i < 4096; ++i)
		check(saturated.pan(0, 0xc0, error), "bounded queue accepts capacity");
	check(saturated.pendingWrites() == 4096 && !saturated.key(0, true, error) && saturated.pendingWrites() == 4096, "queue overflow rejects without partial event");
	check(saturated.reset(error) && !saturated.pendingWrites() && saturated.renderPcm(4096, actual, error) && std::find_if(actual.begin(), actual.end(), [](int16_t v) { return v != 0; }) == actual.end(), "cancellation reset discards queued commands and stale output");
	NativeFmSynthRenderer invalid(0);
	check(!invalid.init(error) && !invalid.renderPcm(1, actual, error), "invalid constructor sample rate rejects without allocation fault");
	prior = writes;
	actual = expected;
	check(!whole.renderPcm(0, actual, error) && actual == expected && !whole.renderPcm(1000001, actual, error) && actual == expected, "render bounds preserve output on failure");
	if (argc == 3 && std::string(argv[1]) == "--tone") {
		std::ofstream out(argv[2], std::ios::binary);
		for (int16_t sample : expected) {
			char bytes[2] = {char(uint16_t(sample)), char(uint16_t(sample) >> 8)};
			out.write(bytes, 2);
		}
		check(bool(out), "private synthetic tone export");
	} else if (argc != 1)
		return 2;
	std::printf("FM synthesis: %u checks,0 failures; tone_frames=44100 nonzero=%zu digest=%llu\n", checks, nonzero, (unsigned long long)digest(expected));
	return 0;
}
