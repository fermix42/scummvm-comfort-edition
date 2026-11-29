/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../fm_synth.h"
#include "../fm_audio.h"
#include <cstdio>
#include <cstdlib>
using namespace Snatcher;
namespace {
unsigned checks;
void check(bool ok, const char *why) {
	++checks;
	if (!ok) {
		std::fprintf(stderr, "Synth state failure: %s\n", why);
		std::exit(1);
	}
}
FmInstrument tone() {
	FmInstrument v = {};
	v.source[0] = 7;
	v.algorithm = 7;
	for (unsigned op = 0; op < 4; ++op) {
		uint8_t *p = v.source + 1 + 6 * op;
		p[0] = 1;
		p[1] = 24;
		p[2] = 31;
		p[5] = 15;
	}
	return v;
}
} // namespace
int main() {
	std::string error;
	for (unsigned legacy : {1u, 2u, 3u})
		check(fmHistoryEventsAllowed(legacy, 32768) && !fmHistoryEventsAllowed(legacy, 32769), "legacy event bound retained");
	check(fmHistoryEventsAllowed(4, 32769) && fmHistoryEventsAllowed(4, 65536) && !fmHistoryEventsAllowed(4, 65537), "V4 complete event history finite64K boundary");
	check(!fmHistoryEventsAllowed(0, 0) && !fmHistoryEventsAllowed(9, 0) && !fmHistoryEventsAllowed(4, UINT64_MAX), "unknown/overflow event domains reject");
	check(fmHistoryEventsAllowed(6, 65536) && fmHistoryFramesAllowed(6, 3810240000), "V6 PCM lane retains finite history domain");
	check(fmHistoryEventsAllowed(7, 65536) && fmHistoryFramesAllowed(7, 3810240000), "V7 source reset policy retains finite history domain");
	check(fmHistoryEventLimit(6) * 11 + 20000 + 1472 * 4 + 1024 < 1024 * 1024, "max V4 events plus bounded checkpoint fits1MiB section");
	for (unsigned legacy : {1u, 2u}) {
		check(fmHistoryFramesAllowed(legacy, 158760000) && !fmHistoryFramesAllowed(legacy, 158760001), "historical V1/V2 one-hour boundary retained");
	}
	check(fmHistoryFramesAllowed(3, 158760001) && fmHistoryFramesAllowed(3, 3810240000) && !fmHistoryFramesAllowed(3, 3810240001), "V3 explicitly extends to finite24-hour semantic domain");
	check(fmHistoryFramesAllowed(4, 3810240000) && !fmHistoryFramesAllowed(4, 3810240001), "V4 resource binding preserves V3 finite24-hour domain");
	check(!fmHistoryFramesAllowed(0, 0) && !fmHistoryFramesAllowed(9, 0) && !fmHistoryFramesAllowed(3, UINT64_MAX), "unknown format and overflowing frame domains reject");
	for (bool coupled : {false, true})
		for (uint32_t rate : {8000u, 44100u, 48000u, 192000u}) {
			NativeFmSynthRenderer source(rate, coupled), restored(rate, coupled);
			check(source.instrument(0, tone(), error) && source.pan(0, 0xc7, error) && source.frequency(0, 0x2400, error) && source.lfo(15, error) && source.key(0, true, error), "native tone with pending writes");
			for (unsigned prefix : {0u, 1u, 17u, 735u, 736u, 4096u}) {
				std::vector<int16_t> discard, a, b;
				if (prefix)
					check(source.renderPcm(prefix, discard, error), "phase-changing prefix");
				std::vector<uint8_t> state;
				check(source.snapshotState(state, error) && restored.restoreState(state, error), error.c_str());
				check(source.renderPcm(4411, a, error) && restored.renderPcm(4411, b, error) && a == b, "typed checkpoint preserves envelopes oscillator resampling coupling and queued writes");
				std::vector<uint8_t> before, after;
				check(restored.snapshotState(before, error), "snapshot valid continuation");
				for (unsigned at : {0u, 4u, 9u, unsigned(state.size() / 2), unsigned(state.size() - 1)}) {
					auto corrupt = state;
					corrupt[at] ^= 1;
					check(!restored.restoreState(corrupt, error) && restored.snapshotState(after, error) && before == after, "malformed checkpoint rejects without mutating live synth");
				}
				check(!restored.restoreState(state, error, source.renderedFrames() + 1) && restored.snapshotState(after, error) && before == after, "frame-ownership mismatch rejects before replacing native generator");
				auto structurallyCorrupt = state;
				unsigned queued = unsigned(state[171]) * 256 + state[172];
				size_t generatorAt = 173 + queued * 3;
				for (unsigned k = 0; k < 4; ++k)
					structurallyCorrupt[generatorAt + k] = 255;
				uint64_t checksum = UINT64_C(14695981039346656037);
				for (size_t k = 0; k < structurallyCorrupt.size() - 8; ++k)
					checksum = (checksum ^ structurallyCorrupt[k]) * UINT64_C(1099511628211);
				for (unsigned k = 0; k < 8; ++k)
					structurallyCorrupt[structurallyCorrupt.size() - 8 + k] = uint8_t(checksum >> ((7 - k) * 8));
				check(!restored.restoreState(structurallyCorrupt, error) && restored.snapshotState(after, error) && before == after, "range-invalid generator state rejects even with repaired integrity checksum");
				auto truncated = state;
				truncated.pop_back();
				check(!restored.restoreState(truncated, error), "truncated typed extent rejects");
				NativeFmSynthRenderer wrongRate(rate == 44100 ? 48000 : 44100, coupled), wrongDomain(rate, !coupled);
				check(!wrongRate.restoreState(state, error) && !wrongDomain.restoreState(state, error), "output rate/domain cannot migrate by reinterpretation");
			}
		}
	NativeFmSynthRenderer replay;
	replay.setReplayDiscard(true);
	check(replay.instrument(0, tone(), error) && replay.key(0, true, error), "discard replay accepts native commands without dependency queue");
	std::vector<int16_t> pcm;
	check(replay.renderPcm(44100, pcm, error) && replay.renderedFrames() == 44100 && !replay.pendingWrites(), "discard advances only native output-frame ownership");
	for (int16_t value : pcm)
		check(value == 0, "discard output is ignored zero staging");
	std::vector<uint8_t> invalid;
	check(!replay.snapshotState(invalid, error), "reconstruction state cannot become a checkpoint");
	std::printf("Native synth continuation: %u checks,0 failures\n", checks);
	return 0;
}
