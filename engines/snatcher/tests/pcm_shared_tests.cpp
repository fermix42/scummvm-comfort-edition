/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../pcm_shared.h"
#include "../native_archive.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
using namespace Snatcher;
namespace {
unsigned checks = 0;
void check(bool value, const char *message) {
	++checks;
	if (!value) {
		std::fprintf(stderr, "FAIL shared PCM: %s\n", message);
		std::exit(1);
	}
}
struct Backend : AudioBackend {
	uint64_t next = 1;
	bool fail = false;
	std::map<uint64_t, std::shared_ptr<NativeAudioFeed>> feeds;
	std::map<uint64_t, bool> pauses;
	bool play(const std::vector<int16_t> &, const AudioProfile &, AudioRole, uint64_t &, std::string &e) override {
		e = "Unexpected copied playback";
		return false;
	}
	bool playFeed(const std::shared_ptr<NativeAudioFeed> &f, const AudioProfile &, AudioRole role, uint64_t &h, std::string &e) override {
		check(role == kAudioSharedPcm, "one physical shared owner");
		if (fail) {
			e = "Rejected fixture backend";
			return false;
		}
		h = next++;
		feeds[h] = f;
		return true;
	}
	void stop(uint64_t h) override {
		feeds.erase(h);
		pauses.erase(h);
	}
	void pause(uint64_t h, bool p) override { pauses[h] = p; }
	bool active(uint64_t h) const override {
		auto i = feeds.find(h);
		return i != feeds.end() && !i->second->ended();
	}
};
struct Fixture {
	Backend backend;
	AudioController controller;
	AudioActivity activity;
	MusicControl music;
	PcmStreamOwner speech;
	PcmEffectOwner effects;
	std::shared_ptr<ResidentPcmStaging> staging;
	std::vector<uint8_t> source;
	PreparedPcmStream prepared;
	std::string error;
	AudioToken token;
	Fixture(size_t samples = 40000) : controller(backend, 8, 64), speech(controller, activity, &music), effects(controller, activity, &speech), staging(new ResidentPcmStaging(106496)) {
		activity.clearForSoundReset();
		size_t size = (samples + 4 + 2047) / 2048 * 2048;
		source.assign(size, 128);
		std::fill(source.begin(), source.begin() + samples, 144);
		std::fill(source.begin() + samples, source.begin() + samples + 4, 255);
		PcmCatalogEntry entry = {};
		entry.id = 36;
		entry.mode = 2;
		entry.priority = 4;
		entry.level = 32;
		entry.pan = 17;
		entry.length = size;
		check(preparePcmStream(entry, source.data(), source.size(), sourcePcmStreamProfile(), false, prepared, error), "source stream preparation");
		std::shared_ptr<PcmStreamFeed> feed(new PcmStreamFeed);
		check(feed->start(staging, 36, source.data(), source.size(), prepared.pcm, samples, prepared.profile.rate, error), "actual source feed");
		check(speech.start(prepared, AudioOwner(1, 2), 1, token, error, feed), "shared source admission");
		check(backend.feeds.size() == 1 && controller.activeCount() == 2, "physical owner plus logical observer");
	}
	std::vector<int16_t> render(size_t frames) {
		std::vector<int16_t> result;
		while (frames) {
			check(speech.serviceRefills(error), error.c_str());
			auto bus = speech.sharedBus();
			if (!bus || bus->ended())
				break;
			size_t n = std::min(frames, size_t(257));
			std::vector<int16_t> chunk(n * 2);
			size_t got = bus->readFrames(chunk.data(), n);
			check(bus->error().empty(), bus->error().c_str());
			if (!got)
				break;
			result.insert(result.end(), chunk.begin(), chunk.begin() + got * 2);
			frames -= got;
		}
		return result;
	}
	void poll() {
		controller.poll();
		AudioCompletion c;
		while (controller.take(c)) {
			speech.consume(c);
			effects.consume(c);
		}
	}
	PreparedPcmEffect effect(unsigned slot, size_t samples, uint8_t priority = 4) {
		std::vector<uint8_t> data(16 + samples + 4, 255);
		size_t count = samples + 4;
		for (unsigned i = 0; i < 4; ++i)
			data[i] = uint8_t(count >> (24 - 8 * i));
		data[8] = 0x3f;
		data[9] = 0x94;
		for (unsigned i = 10; i < 16; ++i)
			data[i] = 0;
		std::fill(data.begin() + 16, data.begin() + 16 + samples, 160);
		PcmEffect record = {};
		record.id = 1;
		record.step = 1024;
		record.channel = uint8_t(slot);
		record.priority = priority;
		record.level = 32;
		record.pan = 17;
		record.source = kDrumSource;
		PreparedPcmEffect out;
		check(preparePcmEffect(record, data.data(), data.size(), sourcePcmEffectProfile(record), false, 0, out, error), "actual immutable effect preparation");
		return out;
	}
	bool start(const PreparedPcmEffect &e) {
		bool accepted = false;
		AudioToken t;
		check(effects.start(e, 30, AudioOwner(3, 4), 1, accepted, t, error), error.c_str());
		return accepted;
	}
};
} // namespace
void continuationContracts() {
	for (unsigned kind = 0; kind < 5; ++kind) {
		Fixture f(90000);
		f.render(kind == 4 ? 300000 : kind == 0 ? 17
												: 46001);
		if (kind == 2)
			check(f.start(f.effect(1, 30000)), "snapshot overlapping source effect");
		if (kind == 3)
			f.effects.silence();
		auto original = f.speech.sharedBus();
		NativeArchive saved;
		check(original->archive(saved, f.error) && saved.finished(), "active shared bus snapshot");
		ResidentPcmStagingSnapshot stage;
		check(f.staging->snapshot(stage, f.error), "snapshot actual shared allocation");
		auto staging = std::make_shared<ResidentPcmStaging>(106496);
		check(staging->restore(stage, f.error), "restore allocation into separate owner");
		Backend backend;
		PcmIdleContext context;
		context.known = true;
		context.mode = context.copyMode = 1;
		auto restored = std::make_shared<NativePcmBus>(backend, staging, context);
		NativeArchive read(saved.bytes);
		check(restored->archive(read, f.error) && read.finished(), "restore active native bus graph");
		std::vector<int16_t> expected, actual;
		for (unsigned tick = 0; tick < 300; ++tick) {
			check(f.speech.serviceRefills(f.error) && restored->service(f.error), "independent restored source refill");
			int16_t a[514] = {}, b[514] = {};
			size_t x = original->readFrames(a, 257), y = restored->readFrames(b, 257);
			check(x == y && std::equal(a, a + x * 2, b), "fractional transport and overlapping pair continuation exact");
			expected.insert(expected.end(), a, a + x * 2);
			actual.insert(actual.end(), b, b + y * 2);
		}
		check(expected == actual, "whole future PCM matches through source transfer boundaries");
		NativeArchive left, right;
		check(original->archive(left, f.error) && restored->archive(right, f.error) && left.bytes == right.bytes, "future active ownership matches after independent continuation");
	}
}
int main() {
	continuationContracts();
	{
		Fixture f;
		std::vector<int16_t> actual = f.render(50000);
		check(actual.size() == 100000, "normal output extent");
		std::shared_ptr<ResidentPcmStaging> staging(new ResidentPcmStaging(106496));
		std::shared_ptr<PcmStreamFeed> feed(new PcmStreamFeed);
		std::string e;
		check(feed->start(staging, 36, f.source.data(), f.source.size(), f.prepared.pcm, 40000, 16276, e) && feed->publishInitial(e), "independent baseline transport source");
		RationalPcmTransport transport;
		check(transport.start(feed, sourcePcmStreamProfile().exactRate, 44100, e), "baseline exact transport");
		std::vector<int16_t> expected;
		while (expected.size() < actual.size()) {
			check(feed->serviceRefill(e), "baseline refill");
			int16_t frame[514];
			size_t n = transport.readFrames(frame, std::min(size_t(257), (actual.size() - expected.size()) / 2));
			check(n != 0, "baseline real source progress");
			expected.insert(expected.end(), frame, frame + n * 2);
		}
		check(actual == expected, "no-overlap output bit-identical to accepted rational transport");
	}
	{
		Fixture f;
		auto low = f.effect(0, 100, 3);
		check(!f.start(low) && f.speech.priority() == 4, "lower priority source rejection preserves stream");
		check(f.render(100).back() == 64, "rejected effect did not alter output");
		auto e = f.effect(0, 17, 4);
		check(f.start(e) && f.speech.active(), "equal priority replaces pair0 without eager speech cancellation");
		check(f.backend.feeds.size() == 1, "replacement shares original physical owner");
		auto out = f.render(1000);
		check(out.size() < 2000 && !out.empty(), "controlling effect's real endpoint ends all stream pairs");
		f.poll();
		check(!f.speech.active() && f.effects.activeCount() == 0 && f.music.envelope() == kMusicRestore, "single controlling completion restores duck and retires effects");
		uint8_t bits = 0;
		check(f.activity.snapshot(bits, f.error) && bits == 8, "stream completion retains original global effect activity bit");
	}
	{
		Fixture f;
		f.render(46000);
		check(f.start(f.effect(1, 3000)), "slot1 admitted while speech continues");
		auto out = f.render(100);
		check(out.size() == 200 && out.back() == 128, "speech pair reads actual slot1 overwrite, not unchanged independently mixed speech");
		check(f.speech.active(), "slot1 did not cancel speech");
		f.render(10000);
		f.poll();
		check(f.effects.activeCount() == 1, "slot1 endpoint is not monitored as a resident completion in stream mode");
	}
	{
		Fixture f;
		f.render(100);
		f.effects.silence();
		auto quiet = f.render(1000);
		check(quiet.size() == 2000 && std::all_of(quiet.begin(), quiet.end(), [](int16_t s) { return !s; }), "FF freezes existing pairs and produces real commanded silence");
		f.poll();
		check(f.speech.active(), "FF retains speech job");
		check(f.start(f.effect(1, 2000)), "new pair1 request wakes selected pair");
		auto out = f.render(100);
		check(out.back() == 64, "only new pair1 wakes, old speech pair remains disabled");
		f.controller.setPaused(true);
		f.controller.setPaused(false);
		check(f.render(100).back() == 64, "application pause does not resurrect disabled speech pair");
		f.speech.reset();
		f.effects.reset();
		check(f.backend.feeds.empty(), "session teardown releases shared physical owner");
	}
	{
		Fixture f;
		f.render(100);
		auto old = f.speech.token();
		auto e = f.effect(1, 100);
		e.sourceCodes.clear();
		bool accepted = false;
		AudioToken token;
		check(!f.effects.start(e, 30, AudioOwner(), 1, accepted, token, f.error) && !accepted && f.speech.token().id == old.id, "failed source admission preserves old logical owner");
		check(f.render(100).back() == 64, "failed source copy preserves old audible bytes/playheads");
	}
	for (size_t samples : {size_t(98303), size_t(98304), size_t(100000), size_t(220001)}) {
		Fixture f(samples);
		auto prefix = f.render(1);
		auto e = f.effect(1, 17);
		e.effectiveLevel = 0;
		std::fill(e.pcm.begin(), e.pcm.end(), 0);
		check(f.start(e), "long writer admits silent control effect on pair1");
		uint64_t expected = 0;
		check(resampledFrameCount(samples - samples / 32768, sourcePcmStreamProfile().exactRate, 44100, expected, f.error), "closed form source endpoint");
		auto tail = f.render(size_t(expected + 64));
		check(prefix.size() + tail.size() == expected * 2, "promoted long source retains complete rational duration across source/ring wraps");
		f.poll();
		check(!f.speech.active() && f.effects.activeCount() == 1, "long controlling source finishes while selected slot1 priority is retained");
		std::vector<uint8_t> actual, wanted;
		check(f.staging->copyKnownBytes(actual, f.error) && completedPcmStreamPrefix(f.source.data(), f.source.size(), wanted, f.error) && actual == wanted, "long shared copier publishes only exact alternating resource transfer map");
	}
	{
		Fixture f(220001);
		f.render(1);
		auto e = f.effect(1, 17);
		e.effectiveLevel = 0;
		check(f.start(e), "pending-transfer control pair");
		auto bus = f.speech.sharedBus();
		unsigned visits = 0;
		while (!bus->pendingSourceBytes() && visits++ < 2000)
			f.render(257);
		check(bus->pendingSourceBytes() != 0, "copy progress requests actual later resource service");
		ResidentPcmStagingSnapshot before, after;
		check(f.staging->snapshot(before, f.error), "snapshot actual publication before cancellation");
		f.speech.reset();
		f.effects.reset();
		check(bus->pendingSourceBytes() == 0 && bus->service(f.error) && f.staging->snapshot(after, f.error) && before.knownBytes == after.knownBytes && before.generation == after.generation, "cancel drops pending service without publishing invented final bytes");
	}
	{
		Fixture f;
		f.render(100);
		check(f.speech.enterResidentMode(f.error), "mode1 changes shared copier without canceling physical pairs");
		std::vector<uint8_t> bank(40960, 160);
		bank[17000] = 255;
		check(f.staging->replacePrefix(30, bank.data(), bank.size(), f.error), "mode1 publishes actual replacement source");
		auto out = f.render(100);
		check(out.size() == 200 && out.back() == 64 && f.speech.active(), "mode1 preserves actual prefetched speech pair bytes and job");
		auto e = f.effect(0, 17);
		check(f.start(e), "mode1 effect replaces only selected pair");
		f.render(1000);
		f.poll();
		uint8_t bits = 0;
		check(f.speech.active() && f.effects.activeCount() == 0 && f.activity.snapshot(bits, f.error) && (bits & 2) && !(bits & 8), "mode1 pair completion does not invent a stream-mode endpoint or speech-bit clear");
		f.speech.reset();
		f.effects.reset();
		check(f.backend.feeds.empty(), "mode1 held speech ownership releases at real session reset");
	}
	{
		Fixture f;
		f.render(1);
		auto e = f.effect(1, 20000);
		e.source.step = 2048;
		e.profile = sourcePcmEffectProfile(e.source);
		check(f.start(e), "faster pair1 starts with finite source publication");
		auto bus = f.speech.sharedBus();
		std::vector<int16_t> block(80000, 1234);
		size_t frames = bus->readFrames(block.data(), 40000);
		check(frames > 0 && frames < 40000 && !bus->ended() && bus->error().empty(), "one exhausted pair stalls shared owner without EOF");
		size_t first = bus->playbackCursor(0), second = bus->playbackCursor(1);
		for (unsigned i = 0; i < 100; ++i)
			check(bus->readFrames(block.data(), 1) == 0 && bus->playbackCursor(0) == first && bus->playbackCursor(1) == second, "unpublished pair cannot consume the other pair's next frame");
		check(f.speech.serviceRefills(f.error) && bus->readFrames(block.data(), 1) == 1, "actual worker publication resumes the same joint output frame");
	}
	{
		Fixture f;
		auto e = f.effect(1, 100);
		e.profile.gainVerified = false;
		bool admitted = false;
		AudioToken token;
		check(!f.effects.start(e, 30, AudioOwner(), 1, admitted, token, f.error) && !admitted && f.render(100).back() == 64, "shared path preserves calibration admission and old audible output");
		e.profile = sourcePcmEffectProfile(e.source);
		e.profile.exactRate.numerator += 1;
		check(!f.effects.start(e, 30, AudioOwner(), 1, admitted, token, f.error) && !admitted && f.render(100).back() == 64, "shared path rejects an unowned pitch instead of bypassing source transport validation");
	}
	{
		Fixture f;
		std::vector<uint8_t> bytes;
		check(f.staging->copyKnownBytes(bytes, f.error), "owned source prefix for resident overlap");
		PcmEffect record = {};
		record.id = 27;
		record.channel = 1;
		record.priority = 4;
		record.level = 32;
		record.pan = 17;
		record.step = 1024;
		record.source = kResidentSource;
		PreparedPcmEffect e;
		check(preparePcmStagingEffect(record, bytes.data(), bytes.size(), sourcePcmEffectProfile(record), false, 0, e, f.error) && f.start(e), "resident pair binds live staging through shared owner");
		auto foreign = std::make_shared<ResidentPcmStaging>(106496);
		check(f.effects.residentReplacementSafe(30, 40960, f.staging) && !f.effects.residentReplacementSafe(30, 40960, foreign) && !f.effects.residentReplacementSafe(30, 40960), "resident replacement requires actual shared allocation identity");
	}
	{
		Fixture f(12000);
		f.render(100);
		auto e = f.effect(1, 50000);
		e.source.step = 4096;
		e.profile = sourcePcmEffectProfile(e.source);
		check(f.start(e), "faster slot1 writer can overwrite a previously published stream endpoint");
		uint64_t expected = 0;
		check(resampledFrameCount(12000, sourcePcmStreamProfile().exactRate, 44100, expected, f.error), "independent controlling endpoint duration");
		auto out = f.render(size_t(expected + 64));
		check(out.size() / 2 + 100 == expected, "logical controlling endpoint survives another pair's overwrite of its FF byte");
		f.poll();
		check(!f.speech.active() && f.effects.activeCount() == 1 && f.speech.sharedBus()->priority(1) == 4, "controlling endpoint disables output but retains slot1 logical priority");
	}
	{
		Fixture f;
		f.render(1);
		check(f.speech.enterResidentMode(f.error), "retained mode1 owner setup");
		check(f.start(f.effect(0, 17)) && f.start(f.effect(1, 17)), "both physical pairs replaced in mode1");
		f.render(1000);
		f.poll();
		check(f.speech.active() && !f.effects.activeCount() && !f.backend.feeds.empty(), "mode1 retains original logical speech owner and actual playback service after both pairs finish");
		auto silence = f.render(100);
		check(silence.size() == 200 && std::all_of(silence.begin(), silence.end(), [](int16_t n) { return n == 0; }), "disabled mode1 pairs produce commanded silence without fake completion");
		check(f.start(f.effect(1, 1000)) && f.render(100).back() == 64, "later mode1 request wakes its pair after both prior pairs finished");
	}
	{
		Fixture f;
		f.render(1);
		check(f.start(f.effect(1, 17)), "retained priority after stream owner ends");
		f.render(120000);
		f.poll();
		check(!f.speech.active() && f.effects.activeCount() == 1 && f.backend.feeds.empty(), "stream endpoint disables all output without retiring slot1 logical job");
		check(!f.start(f.effect(1, 17, 3)), "disabled retained slot1 still rejects lower priority");
		check(f.start(f.effect(1, 17, 4)) && f.render(100).back() == 64, "equal priority reacquires actual output and wakes only selected mode0 pair");
		f.poll();
		check(f.effects.activeCount() == 1, "mode0 retains endpoint priority until the actual resident-mode monitor");
		check(f.speech.enterResidentMode(f.error), "real mode1 switch changes completion monitor");
		f.render(100);
		f.poll();
		check(!f.effects.activeCount(), "mode1 releases the actual completed retained pair");
		PcmIdleContext context;
		check(f.speech.captureIdleContext(context, f.error) && context.known && context.mode == 1 && context.copyMode == 1, "quiescent snapshot retains source copier context");
	}
	{
		Fixture f;
		f.render(120000);
		f.poll();
		PcmIdleContext context;
		check(!f.speech.active() && f.speech.captureIdleContext(context, f.error) && context.known && context.mode == 0 && context.copyMode == 2, "completed speech preserves mode0 and source loop context without a fake active job");
		Backend b;
		AudioController c(b);
		AudioActivity a;
		a.clearForSoundReset();
		PcmStreamOwner restored(c, a);
		PcmEffectOwner effects(c, a, &restored);
		std::shared_ptr<NativePcmBus> bus;
		check(restored.prepareIdleContext(context, f.staging, bus, f.error) && bus && b.feeds.empty(), "idle restoration allocates no dummy sound handle");
		restored.commitIdleContext(context, bus);
		auto e = f.effect(1, 17);
		bool accepted = false;
		AudioToken token;
		check(effects.start(e, 30, AudioOwner(), 1, accepted, token, f.error) && accepted && b.feeds.size() == 1, "restored mode0 acquires real output only for a new accepted pair");
		std::vector<int16_t> out(200);
		check(bus->readFrames(out.data(), 100) == 100 && out.back() == 64, "restored mode0 retains actual source endpoint/loop behavior");
		c.poll();
		check(effects.activeCount() == 1, "restored global mode is not silently replaced with resident completion");
	}
	{
		std::string error;
		for (unsigned kind = 0; kind < 3; ++kind) {
			PcmIdleContext c;
			c.known = kind != 0;
			c.mode = kind == 2 ? 1 : 0;
			c.copyMode = kind == 1 ? 2 : (kind == 2 ? 1 : 0);
			std::vector<uint8_t> bytes;
			check(encodePcmIdleContext(c, bytes, error) && bytes == std::vector<uint8_t>({0, 0, 0, 1, uint8_t(kind != 0), uint8_t(kind == 2 ? 1 : 0), uint8_t(kind == 1 ? 2 : (kind == 2 ? 1 : 0))}), "typed idle context has fixed independently specified seven-byte extent");
			PcmIdleContext restored;
			check(decodePcmIdleContext(bytes, restored, error) && restored.known == c.known && restored.mode == c.mode && restored.copyMode == c.copyMode, "idle context preserves exact source modes");
			for (unsigned field : {3u, 4u, 5u, 6u}) {
				auto bad = bytes;
				bad[field] = 255;
				PcmIdleContext unchanged = c;
				check(!decodePcmIdleContext(bad, unchanged, error) && unchanged.known == c.known && unchanged.mode == c.mode && unchanged.copyMode == c.copyMode, "invalid/future context rejects transactionally");
			}
			bytes.pop_back();
			check(!decodePcmIdleContext(bytes, restored, error), "truncated idle context rejects");
		}
	}
	{
		Backend b;
		AudioController c(b);
		AudioActivity a;
		a.clearForSoundReset();
		PcmStreamOwner source(c, a);
		PcmEffectOwner effects(c, a, &source);
		auto stage = std::make_shared<ResidentPcmStaging>(106496);
		std::vector<uint8_t> bytes(32768, 160);
		bytes[20000] = 255;
		std::string error;
		check(stage->replacePrefix(30, bytes.data(), bytes.size(), error) && source.enterResidentMode(error, stage), "fresh resident load establishes the same shared native owner without a sound handle");
		check(b.feeds.empty(), "idle resident context allocates no dummy playback");
		PcmEffect r = {};
		r.id = 27;
		r.channel = 0;
		r.priority = 4;
		r.level = 32;
		r.pan = 17;
		r.step = 1024;
		r.source = kResidentSource;
		PreparedPcmEffect e;
		check(preparePcmStagingEffect(r, bytes.data(), bytes.size(), sourcePcmEffectProfile(r), false, 0, e, error), "resident prepared source remains actual staging bytes");
		bool accepted = false;
		AudioToken token;
		check(effects.start(e, 30, AudioOwner(), 1, accepted, token, error) && accepted, "fresh resident effect routes to shared source owner");
		auto bus = source.sharedBus();
		std::vector<int16_t> output(512);
		unsigned visits = 0;
		while (!bus->ended() && visits++ < 1000) {
			check(source.serviceRefills(error), error.c_str());
			bus->readFrames(output.data(), 256);
		}
		check(bus->ended() && bus->priority(0) == 0, "real resident endpoint retires source priority before metadata delivery");
		r.priority = 3;
		check(preparePcmStagingEffect(r, bytes.data(), bytes.size(), sourcePcmEffectProfile(r), false, 0, e, error) && effects.start(e, 30, AudioOwner(), 1, accepted, token, error) && accepted, "completed priority cannot be revived by stale unconsumed slot metadata");
	}
	std::printf("PASS %u shared PCM ownership checks\n", checks);
	return 0;
}
