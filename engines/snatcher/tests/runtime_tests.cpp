/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../runtime.h"
#include "../state_codec.h"
#include <cstdio>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>
namespace {
struct TestRandom : Snatcher::NarrativeRandomSource {
	uint16_t draw;
	unsigned calls;
	bool available;
	TestRandom(uint16_t value) : draw(value), calls(0), available(true) {}
	bool next(uint16_t &value, std::string &error) {
		++calls;
		if (!available) {
			error = "test RNG owner unavailable";
			return false;
		}
		value = draw;
		return true;
	}
};
unsigned checks;
void check(bool v, const char *m) {
	++checks;
	if (!v) {
		std::fprintf(stderr, "FAILED: %s\n", m);
		std::fflush(stderr);
		throw std::runtime_error(m);
	}
}
Snatcher::Scenario parsed(const std::vector<uint8_t> &b) {
	Snatcher::Scenario s;
	std::string e;
	check(Snatcher::parseScenario(b.data(), b.size(), s, e) && !s.unknownCode, "runtime fixture grammar");
	return s;
}
} // namespace
namespace {
struct TestQueries : Snatcher::NarrativeQuerySource {
	std::vector<Snatcher::NarrativeQuery> calls;
	bool available = true;
	bool read(Snatcher::NarrativeQuery field, uint16_t &value, std::string &error) override {
		calls.push_back(field);
		if (!available) {
			error = "test semantic query unavailable";
			return false;
		}
		value = uint16_t(0x8100 + unsigned(field));
		return true;
	}
};
} // namespace
int runRuntimeTests() {
	using namespace Snatcher;
	checks = 0;
	EventScheduler events;
	SemanticTrace trace;
	std::string e;
	EventToken a, b;
	SemanticEvent event;
	check(events.create(kDialogueEvent, Cursor(0x39, 1), a, e) && events.create(kAudioEvent, Cursor(0x39, 2), b, e), "event create");
	check(events.complete(b, false, e) && events.complete(a, false, e), "post order");
	check(!events.complete(a, false, e), "no duplicate completion");
	events.pause(true);
	check(!events.take(event), "paused delivery");
	events.pause(false);
	check(events.take(event) && event.token == b, "completion order first");
	check(events.take(event) && event.token == a, "completion order second");
	check(events.transition(e) && !events.complete(a, false, e), "stale generation");
	std::vector<EventToken> tokens;
	for (unsigned i = 0; i < kNativeEventCapacity; ++i) {
		EventToken token;
		check(events.create(kCommandEvent, Cursor(), token, e), "bounded event create");
		tokens.push_back(token);
	}
	check(!events.create(kCommandEvent, Cursor(), a, e), "event bound");
	check(events.transition(e) && events.pending() == 0, "transition discards stale pending");
	std::vector<Scenario> scenarios(39);
	scenarios[0] = parsed({0x30, 0x25, 0x14, 0, 0, 0x25, 0x0e, 0, 0, 0x13, 0, 0});
	NarrativeRuntime r(scenarios, events, trace);
	trace.enable(true);
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished, "state list executes");
	uint16_t value;
	readPacked(r.packed(), 0, value, e);
	check(value == 0, "ordered set saturated increment clear");
	check(!trace.entries().empty(), "trace recorded");
	// Long source action lists must be built atomically, then drained by real owners.
	std::vector<uint8_t> burst;
	for (unsigned i = 0; i < 128; ++i) {
		if (i != 127)
			burst.push_back(0x25);
		burst.push_back(0x05);
		burst.push_back(0);
		burst.push_back(uint8_t(i));
	}
	scenarios[0] = parsed(burst);
	check(r.start(Cursor(57, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests().size() == 128 && events.pending() == 128, "long action list exceeds old artificial64 bound without early dispatch");
	for (unsigned i = 0; i < 128; ++i)
		check(r.requests()[i].first == i && events.awaiting(r.requests()[i].token), "long action list preserves every operand and unresolved owner in source order");
	for (unsigned i = 0; i < 127; ++i)
		check(events.complete(r.requests()[i].token, false, e), "real long-list owner completion");
	check(r.resumeCompleted(e) && r.status() == kRuntimeWaiting && events.pending() == 1, "long list cannot continue before its final real owner");
	check(events.complete(r.requests().back().token, false, e) && r.resumeCompleted(e) && r.status() == kRuntimePassFinished, "long list finishes exactly once after actual last completion");
	for (unsigned slot = 1; slot <= 4; ++slot) {
		scenarios[0] = parsed({0x42, 0x22, 0, 1, 0, uint8_t(slot)});
		check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests().size() == 1, "original four-slot save dispatch retains pending backend ownership");
		const RuntimeRequest request = r.requests()[0];
		check(request.kind == kRequestGameSave && request.queue == 30 && request.first == slot && request.second == 0xffff && request.operands.empty() && events.pending() == 1, "source save slot is a typed queue30 operand, never a success result");
		check(r.run() == kRuntimeWaiting && events.pending() == 1, "save service cannot finish without the owning backend acknowledgement");
		check(events.complete(request.token, false, e) && r.resumeCompleted(e) && r.run() == kRuntimePassFinished, "owned save acknowledgement resumes the original continuation exactly once");
	}
	for (unsigned slot : {0u, 5u}) {
		scenarios[0] = parsed({0x42, 0x22, 0, 1, 0, uint8_t(slot)});
		check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeUnsupported && events.pending() == 0, "unrecovered save slots stay explicit instead of aliasing supported files");
	}
	scenarios[0] = parsed({0x30, 0x27, 0x38, 0, 7, 0x14, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeChoices, "offer choice");
	check(r.control().availableChoices()[0] == 7, "text identity");
	events.pause(true);
	check(!r.choose(1, e) && !r.cancelChoice(e) && r.control().selectedPath().empty(), "paused input preserves choice state");
	events.pause(false);
	check(r.choose(1, e) && r.run() == kRuntimePassFinished, "choice body");
	readPacked(r.packed(), 0, value, e);
	check(value == 1, "choice gated mutation");
	check(!r.choose(1, e), "repeated input cannot select after traversal");
	scenarios[0] = parsed({0x30, 0x25, 0x34, 0, 3, 0x0e, 0, 1, 0x2d});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e), "repeat cell start");
	events.pause(true);
	check(r.run() == kRuntimeRunning && r.packed()[0] == 0, "pause preserves dispatch state");
	events.pause(false);
	check(r.run() == kRuntimePassFinished, "repeat cell executes");
	readPacked(r.packed(), 1, value, e);
	check(value == 3, "repeat cell count three");
	scenarios[0] = parsed({0x34, 0, 3, 0x0e, 0, 1});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished, "bare repeat body once");
	readPacked(r.packed(), 1, value, e);
	check(value == 1, "bare terminal does not multiply");
	scenarios[0] = parsed({0x40, 0, 0, 0x34, 0, 1, 0x14, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished, "indexed absent key returns");
	readPacked(r.packed(), 0, value, e);
	check(value == 0, "indexed absent case no mutation");
	std::vector<uint8_t> selected(352, 0);
	writePacked(selected, 0, 1, e);
	check(r.start(Cursor(0x39, 0), selected, e) && r.run() == kRuntimePassFinished, "indexed matching body");
	scenarios[0] = parsed({0x0a, 0, 97});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests()[0].kind == kRequestFm && r.requests()[0].first == 97, "FM request namespace remains explicit event");
	scenarios[0] = parsed({0x30, 0x25, 0x0b, 0x21, 0, 0x3a, 0, 0, 0x3a});
	scenarios[1] = parsed({0x2d});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeRunning && trace.entries().back().category == "handoff" && trace.entries().back().cursor == Cursor(0x39, 0), "resource return replaces an existing pending handoff");
	scenarios[0] = parsed({0x30, 0x25, 0x0c, 0, 6, 0x2d, 0x30, 0x14, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished, "local call return");
	readPacked(r.packed(), 0, value, e);
	check(value == 1, "local mutation survives return");
	scenarios[0] = parsed({0x44, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting, "dialogue creates wait");
	check(r.requests().size() == 1, "request owner");
	check(events.complete(r.requests()[0].token, false, e) && r.resumeCompleted(e) && r.status() == kRuntimePassFinished, "semantic completion");
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting, "repeat dialogue start");
	check(events.complete(r.requests()[0].token, true, e) && !r.resumeCompleted(e) && r.status() == kRuntimeError, "unknown cancellation cannot progress");
	for (unsigned sub = 9; sub <= 11; ++sub) {
		for (uint16_t operand : {uint16_t(0), uint16_t(1), uint16_t(2), uint16_t(0xffff)}) {
			scenarios[0] = parsed({0x42, 0x22, 0, uint8_t(sub), uint8_t(operand >> 8), uint8_t(operand), 0x2d});
			check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests().size() == 1, "native semantic owner request waits");
			const RuntimeRequest &request = r.requests()[0];
			check(request.kind == RequestKind(kRequestCoordinatorControl + sub - 9) && request.first == operand && request.second == ((sub == 11 && !operand) ? 0xffff : 0) && !request.queue && request.operands.empty(), "native semantic operand retained without fake queue");
			check(events.pending() == 1, "unbound native semantic owner never fabricates completion");
		}
	}
	// The mode request is produced in the same pass as earlier deferred work.
	// Its source-order position must survive until the consumer reaches it.
	scenarios[0] = parsed({0x30, 0x25, 0x4a, 0, 60, 0x42, 0x22, 0, 9, 0, 1});
	check(r.start(Cursor(57, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests().size() == 2, "deferred delay and application handoff share one source pass");
	check(r.requests()[0].kind == kRequestCommand && r.requests()[0].queue == 16 && r.requests()[0].second == 60 && r.requests()[1].kind == kRequestCoordinatorControl && r.requests()[1].first == 1, "earlier queue16 owner precedes handoff exactly");
	check(events.awaiting(r.requests()[0].token) && events.awaiting(r.requests()[1].token), "application intent does not acknowledge queued work");
	check(events.complete(r.requests()[0].token, false, e) && r.resumeCompleted(e) && r.status() == kRuntimeWaiting && events.awaiting(r.requests()[1].token), "drained prefix leaves actual handoff owner pending");
	check(events.complete(r.requests()[1].token, false, e) && r.resumeCompleted(e) && r.status() == kRuntimePassFinished, "application owner acknowledges only at its source boundary");
	scenarios[0] = parsed({0x30, 0x25, 0x3d, 0x14, 2, 0x25, 0x42, 0x22, 0, 11, 0, 0, 0x3d, 0x15, 3});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests().size() == 3 && r.requests()[1].kind == kRequestPresentationBookmark && r.requests()[1].second == 0x1402 && r.lastPresentation() == 0x1503, "bookmark captures source presentation latch before later queued producer");

	scenarios[0] = parsed({0x41, 0, 11});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeUnsupported && r.diagnostic().find("resource 57 node 0") != std::string::npos, "useful unsupported diagnostic");
	scenarios[0] = parsed({0x45, 0, 29});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests().size() == 1 && r.requests()[0].kind == kRequestActorAction && r.requests()[0].first == 29 && r.requests()[0].second == 3, "actor completion wait is typed");
	scenarios[0] = parsed({0, 0x23, 0, 16, 0, 2});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests()[0].first == 16 && r.requests()[0].second == 2, "actor action tuple order");
	scenarios[0] = parsed({0x45, 0, 64});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeUnsupported, "invalid actor never becomes completed request");
	for (uint8_t op : {uint8_t(13), uint8_t(15), uint8_t(71), uint8_t(72), uint8_t(73), uint8_t(74)}) {
		std::vector<uint8_t> code(1, op);
		if (op == 13 || op == 15 || op == 74) {
			code.push_back(0x12);
			code.push_back(0x34);
		}
		scenarios[0] = parsed(code);
		check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests()[0].kind == kRequestCommand, "unresolved queue consumer retained as pending typed request");
	}
	scenarios[0] = parsed({0x1d, 0, 15, 0x3c, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished, "query current entry accepted as contextual operand");
	readPacked(r.packed(), 15, value, e);
	check(value == 0, "current entry query zero root");
	scenarios[0] = parsed({0x1d, 0, 15, 0x15, 0, 1});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished, "history query missing entry");
	readPacked(r.packed(), 15, value, e);
	check(value == 0xffff, "missing history preserves FFFF sentinel");
	scenarios[0] = parsed({0x1d, 0, 15, 0x11, 0x3c, 0, 0, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished, "contextual query nested in pure arithmetic");
	readPacked(r.packed(), 15, value, e);
	check(value == 0xffff, "contextual result composes natively");
	scenarios[0] = parsed({0x30, 0x25, 0x0c, 0, 6, 0x2d, 0x30, 0x1d, 0, 15, 0x3c, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished, "local query body returns");
	readPacked(r.packed(), 15, value, e);
	check(value == 6, "query current local entry reflects call ownership");
	scenarios[0] = parsed({0x41, 0, 2});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests()[0].queue == 33, "native subtype routes original queue without pretending completion");
	for (unsigned mode = 0; mode < 15; ++mode) {
		scenarios[0] = parsed({0x42, 0x23, 0, 4, 0, uint8_t(mode)});
		check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests().size() == 1 && r.requests()[0].queue == 24 && r.requests()[0].operands == std::vector<uint16_t>(1, uint16_t(mode)), "encounter request retains source setup mode and unresolved consumer");
		check(events.pending() == 1, "encounter entry never fabricates completion");
	}
	scenarios[0] = parsed({0x42, 0x24, 0, 6, 0x22, 0x79, 0xf0, 0, 2});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && !r.progressionSection(value) && r.run() == kRuntimePassFinished && r.progressionSection(value) && value == 2, "typed progression marker established by source setter");
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && !r.progressionSection(value), "arbitrary restart does not retain an assumed progression marker");
	const uint16_t settingFields[] = {0x971a, 0x9718, 0x971c, 0x971e, 0x78e2, 0x79ee, 0xffff};
	for (unsigned field = 0; field < kNarrativeSettingCount; ++field)
		for (uint16_t originalValue : {uint16_t(0), uint16_t(1), uint16_t(255), uint16_t(0xffff)}) {
			uint16_t address = settingFields[field];
			scenarios[0] = parsed({0x42, 0x24, 0, 6, uint8_t(field == 3 ? 0x23 : 0x22), uint8_t(address >> 8), uint8_t(address), uint8_t(originalValue >> 8), uint8_t(originalValue), 0x2d});
			check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests().size() == 1, "typed semantic setting owner waits");
			const auto &request = r.requests()[0];
			check(request.kind == kRequestSemanticSetting && request.first == field && request.second == originalValue && !request.queue && request.operands.empty() && events.pending() == 1, "typed setting identity/value without arbitrary memory write or fabricated completion");
		}
	scenarios[0] = parsed({0x42, 0x24, 0, 6, 0x22, 0x79, 0xf2, 0, 2});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeUnsupported && !r.progressionSection(value), "unknown native address remains unsupported without guest-memory fallback");
	// Native suffix reset preserves the preceding state and high5bits at boundary.
	scenarios[0] = parsed({0x41, 0, 12});
	std::vector<uint8_t> resetState(352, 0xff);
	check(r.start(Cursor(0x39, 0), resetState, e) && r.run() == kRuntimePassFinished, "native suffix reset executes");
	check(std::equal(r.packed().begin(), r.packed().begin() + 53, resetState.begin()) && r.packed()[53] == 0xf8 && std::count(r.packed().begin() + 54, r.packed().end(), 0) == 298, "native suffix reset exact boundary and extent");
	scenarios[0] = parsed({0x42, 0x22, 0, 8, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests()[0].kind == kRequestActorAction && r.requests()[0].first == 1 && r.requests()[0].second == 2, "native subtype8 default actor start");
	scenarios[0] = parsed({0x42, 0x24, 0, 8, 0x1f, 0, 1, 0x22, 0, 9, 0x12, 0x34});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests()[0].queue == 21 && r.requests()[0].operands == std::vector<uint16_t>({9, 0x1234}), "native subtype8 two-word queue operand ordering");
	scenarios[0] = parsed({0x42, 0x24, 0, 13, 0x1f, 0x12, 0x34, 0x1e, 0x56, 0x78, 0x9a, 0xbc});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests()[0].queue == 27 && r.requests()[0].operands == std::vector<uint16_t>({0x1234, 0x5678, 0x9abc}), "native subtype13 three-word queue operand ordering");
	scenarios[0] = parsed({0x42, 0x22, 0, 8, 0, 1});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeUnsupported && r.requests().empty(), "short subtype8 nonzero packet never reads beyond construct");
	scenarios[0] = parsed({0x3e, 0x10, 0x0f, 0x25, 0x1c, 0, 15, 0x11, 0x11, 0x1c, 0, 15, 0x22, 0x22});
	r.setRandomSource(nullptr);
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeUnsupported && r.packed() == std::vector<uint8_t>(352, 0), "random selection requires explicit shared owner");
	TestRandom random(0);
	r.setRandomSource(&random);
	for (unsigned i = 0; i < 256; ++i) {
		random.draw = uint16_t(i * 257);
		unsigned expected = i < 128 ? 1 : 2;
		check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished, "random list selection executes native body");
		readPacked(r.packed(), 15, value, e);
		check(value == (expected == 1 ? 0x1111 : 0x2222), "random list chosen body effect");
		readPacked(r.packed(), 0x100f, value, e);
		check(value == expected, "random list stores original one-based index after body");
	}
	check(random.calls == 256, "one shared RNG draw per selection");
	for (uint16_t draw : {uint16_t(0x7fff), uint16_t(0x8000)}) {
		random.draw = draw;
		check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished, "random exact bucket boundary executes");
		readPacked(r.packed(), 0x100f, value, e);
		check(value == (draw == 0x7fff ? 1 : 2), "random exact bucket boundary result");
	}
	scenarios[0] = parsed({0x3e, 0, 15, 0x1c, 0, 15, 0xee, 0xee});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished, "random body aliases output selector");
	readPacked(r.packed(), 15, value, e);
	check(value == 1, "random result write follows body side effect");
	random.available = false;
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeUnsupported && r.packed() == std::vector<uint8_t>(352, 0), "unavailable RNG owner does not run a guessed branch");
	r.setRandomSource(nullptr);
	scenarios[0] = parsed({0x30, 0x25, 0x3d, 0x16, 4, 0x3d, 0x16, 4});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.lastPresentation() == 0xffff && r.run() == kRuntimeWaiting && r.requests().size() == 1 && r.lastPresentation() == 0x1604, "identical full presentation words queue once in one traversal");
	scenarios[0] = parsed({0x30, 0x25, 0x3d, 0x16, 4, 0x3d, 0x16, 5});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests().size() == 2 && r.lastPresentation() == 0x1605, "different lists in same presentation resource remain ordered requests");
	scenarios[0] = parsed({0x30, 0x25, 0x3d, 0x16, 4, 0x38, 0, 7, 0x3d, 0x16, 4});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting, "presentation before first menu");
	check(events.complete(r.requests()[0].token, false, e) && r.resumeCompleted(e) && r.status() == kRuntimeChoices && r.choose(1, e) && r.run() == kRuntimePassFinished && r.requests().empty() && r.lastPresentation() == 0x1604, "menu restart preserves presentation cache without forced request completion");
	scenarios[0] = parsed({0x30, 0x25, 0x3d, 0x16, 4, 0x2c, 0x21, 0, 0x3a, 0, 0});
	scenarios[1] = parsed({0x3d, 0x16, 4});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting, "presentation before resource continuation");
	check(events.complete(r.requests()[0].token, false, e) && r.resumeCompleted(e) && r.status() == kRuntimeRunning && r.run() == kRuntimePassFinished && r.requests().empty() && r.lastPresentation() == 0x1604, "resource handoff retains full presentation cache");
	scenarios[0] = parsed({0x30, 0x25, 0x3d, 0x16, 4, 0x0c, 0, 8, 0x30, 0x3d, 0x16, 4});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && r.requests().size() == 1 && r.lastPresentation() == 0x1604, "local call uses the same presentation cache without resetting owner state");
	SemanticTrace t1, t2;
	t1.enable(true);
	t2.enable(true);
	for (unsigned i = 0; i < 300; ++i) {
		t1.record(Cursor(0x39, i), "fixture", i);
		t2.record(Cursor(0x39, i), "fixture", i);
	}
	check(t1.entries().size() == 256 && t1.dropped() == 44, "bounded trace");
	for (size_t i = 0; i < t1.entries().size(); ++i)
		check(t1.entries()[i].sequence == t2.entries()[i].sequence && t1.entries()[i].cursor == t2.entries()[i].cursor, "trace deterministic");
	std::vector<uint8_t> encoded, restored, packed(352, 0x5a);
	std::string disc(64, 'a');
	check(encodeStateFragment(packed, disc, encoded, e) && decodeStateFragment(encoded.data(), encoded.size(), disc, restored, e) && restored == packed, "versioned fragment roundtrip");
	check(!decodeStateFragment(encoded.data(), encoded.size(), std::string(64, 'b'), restored, e) && restored.empty(), "fragment disc identity");
	encoded[100] ^= 1;
	check(!decodeStateFragment(encoded.data(), encoded.size(), disc, restored, e), "fragment corruption");
	check(!decodeStateFragment(encoded.data(), 100, disc, restored, e), "fragment truncation");
	encoded[4] = 2;
	check(!decodeStateFragment(encoded.data(), encoded.size(), disc, restored, e), "fragment unsupported version");
	NarrativeQuery hitQuery;
	check(decodeNarrativeQuery(0x790a, hitQuery) && hitQuery == kQueryShootingTypeSetHits && decodeNarrativeQuery(0x790c, hitQuery) && hitQuery == kQueryShootingTypeClearHits, "source type-set790A and type-clear790C counters remain distinct");
	TestQueries queries;
	const uint16_t queryFields[] = {0x79e0, 0x79e2, 0x79e4, 0x79e6, 0x79e8, 0x7908, 0x790c, 0x790a, 0x790e, 0x7910, 0x7916, 0x7918, 0x7972, 0x96dc, 0xcdac};
	for (unsigned q = 0; q < kNarrativeQueryCount; ++q) {
		NarrativeQuery field = kQueryStorageStatus;
		check(decodeNarrativeQuery(queryFields[q], field) && unsigned(field) == q, "typed external field mapping");
		scenarios[0] = parsed({0x1d, 0, 15, 0x42, 0x23, 0, 5, uint8_t(queryFields[q] >> 8), uint8_t(queryFields[q])});
		r.setQuerySource(nullptr);
		check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeUnsupported && r.packed()[0] == 0, "unknown typed query owner cannot mutate or fabricate zero");
		r.setQuerySource(&queries);
		check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished && readPacked(r.packed(), 15, value, e) && value == uint16_t(0x8100 + q), "query word participates in native expression assignment");
	}
	NarrativeQuery untouched = kQueryStorageStatus;
	check(!decodeNarrativeQuery(0x7a00, untouched) && untouched == kQueryStorageStatus, "unknown external fields do not become guest-memory queries");
	scenarios[0] = parsed({0x1d, 0, 15, 0x31, 0x42, 0x23, 0, 5, 0x79, 0xe2, 0x42, 0x23, 0, 5, 0x79, 0xe4});
	queries.calls.clear();
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished && queries.calls == std::vector<NarrativeQuery>({kQueryResponseWord0, kQueryResponseWord1}), "external expression reads preserve left-to-right source ordering");
	queries.available = false;
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeUnsupported && r.packed()[0] == 0, "known subsystem with unavailable result keeps assignment unchanged");
	r.setQuerySource(nullptr);
	queries.available = true;
	queries.calls.clear();
	r.setQuerySource(&queries);
	scenarios[0] = parsed({0x30, 0x25, 0x38, 0, 7, 0x2d, 0x1a, 0x42, 0x23, 0, 5, 0x79, 0xe0, 0x14, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeUnsupported && queries.calls.empty() && r.diagnostic().find("inherited evaluator word") != std::string::npos, "disabled source request gate cannot invent prior evaluator value or read owner");
	r.setQuerySource(nullptr);

	scenarios[0] = parsed({0x36, 0x14, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished && r.packed()[0] == 0, "root activation source skips body and zero depth");
	scenarios[0] = parsed({0x38, 0, 7, 0x30, 0x25, 0x36, 0x0e, 0, 3, 0x38, 0, 8, 0x2d});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeChoices && r.chooseReference(7, e) && r.run() == kRuntimeChoices && r.control().availableChoices() == std::vector<uint16_t>{8}, "first activation traversal offers nested choice");
	check(readPacked(r.packed(), 3, value, e) && value == 1, "activation inline body executes on first advancing depth");
	check(r.cancelChoice(e) && r.run() == kRuntimeChoices && r.control().availableChoices() == std::vector<uint16_t>{8} && readPacked(r.packed(), 3, value, e) && value == 1, "reused activation traversal skips inline mutation and still offers sibling list");
	scenarios[0] = parsed({0x3f, 0, 0, 0x25, 0x2d, 0x38, 0, 7, 0x2d});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished && r.control().availableChoices().empty(), "empty progressive pass is a completed traversal");
	events.pause(true);
	check(!r.continueTraversal(e) && r.status() == kRuntimePassFinished, "paused coordinator cannot begin another traversal");
	events.pause(false);
	check(r.continueTraversal(e) && r.status() == kRuntimeRunning && r.run() == kRuntimeChoices && r.control().availableChoices() == std::vector<uint16_t>({7}), "later coordinator traversal offers source-state-dependent command after empty pass");
	check(!r.continueTraversal(e) && r.status() == kRuntimeChoices, "choice owner cannot be bypassed by traversal restart");
	check(r.chooseReference(7, e) && r.run() == kRuntimePassFinished && r.continueTraversal(e) && r.run() == kRuntimeChoices, "accepted command repeats through source empty-pass truncation and activation reset");
	scenarios[0] = parsed({0x44, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeWaiting && !r.continueTraversal(e) && r.status() == kRuntimeWaiting, "pending dialogue cannot be bypassed by empty traversal API");
	// Source168C2 clears remembered root choice only on committed pending entry.
	scenarios[0] = parsed({0x2b, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && !r.consumeMenuSelectionReset(), "fresh runtime has no unconsumed transfer reset");
	check(r.run() == kRuntimeRunning && r.consumeMenuSelectionReset() && !r.consumeMenuSelectionReset(), "self entry transfer publishes one consumed reset");
	check(r.run() == kRuntimeRunning && r.consumeMenuSelectionReset(), "repeated self transfer publishes new reset");
	scenarios[0] = parsed({0x30, 0x25, 0x0c, 0, 6, 0x2d, 0x30, 0x14, 0, 0});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimePassFinished && !r.consumeMenuSelectionReset(), "inline local call does not commit pending entry or reset selection");
	scenarios[0] = parsed({0x38, 0, 7, 0x2d});
	check(r.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), e) && r.run() == kRuntimeChoices && !r.consumeMenuSelectionReset(), "ordinary root menu opening does not reset remembered selection");
	check(r.chooseReference(7, e) && r.run() == kRuntimePassFinished && !r.consumeMenuSelectionReset(), "ordinary choice traversal preserves root selection context");
	std::printf("runtime/events/trace/state: %u checks PASS\n", checks);
	return 0;
}
int runNativeActionCorpus(const std::string &folder, bool extended = false) {
	using namespace Snatcher;
	std::vector<Scenario> all;
	std::string error;
	for (unsigned i = 0; i < 39; ++i) {
		char file[32];
		std::snprintf(file, sizeof(file), "/SP%02u.BIN", i);
		std::ifstream f((folder + file).c_str(), std::ios::binary);
		std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
		Scenario scene;
		if (!f && !f.eof())
			return 2;
		if (!parseScenario(data.data(), data.size(), scene, error))
			return 2;
		all.push_back(scene);
	}
	EventScheduler events;
	SemanticTrace trace;
	NarrativeRuntime runtime(all, events, trace);
	unsigned count = 0;
	for (unsigned i = 0; i < 39; ++i)
		for (const Node &n : all[i].nodes) {
			const Node *tuple = n.opcode == 0x41 ? &n : n.opcode == 0x42 && n.children.size() == 1 ? all[i].at(n.children[0])
																								   : nullptr;
			if (!tuple || tuple->fields.empty())
				continue;
			unsigned subtype = tuple->fields[0].value;
			if (subtype == 6) {
				const Node *pair = tuple->children.size() == 1 ? all[i].at(tuple->children[0]) : nullptr;
				if (!pair || pair->fields.size() != 2 || pair->fields[0].value != 0x79f0)
					continue;
			} else if (subtype != 8 && subtype != 13 && !(n.opcode == 0x41 && subtype == 12) && !(extended && subtype == 4))
				continue;
			std::vector<uint8_t> state(352, 0xff);
			if (!runtime.start(Cursor(uint16_t(57 + i), n.offset), state, error))
				return 3;
			RuntimeStatus status = runtime.run();
			if (subtype == 6) {
				uint16_t value = 0;
				if (status != kRuntimePassFinished || !runtime.progressionSection(value))
					return 4;
				std::printf("action\t%u\t%u\t%u\tsection\t%u\n", 57 + i, n.offset, subtype, unsigned(value));
			} else if (subtype == 12) {
				if (status != kRuntimePassFinished)
					return 4;
				std::printf("action\t%u\t%u\t%u\treset\t%u\t%u\n", 57 + i, n.offset, subtype, unsigned(runtime.packed()[53]), unsigned(std::count(runtime.packed().begin() + 54, runtime.packed().end(), 0)));
			} else {
				if (status != kRuntimeWaiting || runtime.requests().size() != 1)
					return 4;
				const RuntimeRequest &request = runtime.requests()[0];
				std::printf("action\t%u\t%u\t%u\t%u\t%u\t%u\t%u", 57 + i, n.offset, subtype, unsigned(request.kind), request.queue, request.first, request.second);
				for (uint16_t value : request.operands)
					std::printf("\t%u", value);
				std::printf("\n");
			}
			++count;
		}
	std::printf("native_action_corpus=%u\n", count);
	return 0;
}
int runNativeQueryCorpus(const std::string &folder) {
	using namespace Snatcher;
	std::vector<Scenario> all;
	std::string error;
	for (unsigned i = 0; i < 39; ++i) {
		char file[32];
		std::snprintf(file, sizeof(file), "/SP%02u.BIN", i);
		std::ifstream input((folder + file).c_str(), std::ios::binary);
		std::vector<uint8_t> data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
		Scenario source;
		if (!parseScenario(data.data(), data.size(), source, error))
			return 2;
		all.push_back(source);
	}
	EventScheduler events;
	SemanticTrace trace;
	trace.enable(true);
	NarrativeRuntime runtime(all, events, trace);
	TestQueries queries;
	runtime.setQuerySource(&queries);
	unsigned count = 0;
	for (unsigned i = 0; i < 39; ++i)
		for (const Node &node : all[i].nodes) {
			const Node *tuple = node.opcode == 0x42 && node.children.size() == 1 ? all[i].at(node.children[0]) : nullptr;
			if (!tuple || tuple->opcode != 0x23 || tuple->fields.size() != 2 || tuple->fields[0].value != 5)
				continue;
			queries.calls.clear();
			if (!runtime.start(Cursor(uint16_t(57 + i), node.offset), std::vector<uint8_t>(352, 0), error) || runtime.run() != kRuntimePassFinished || queries.calls.size() != 1)
				return 3;
			NarrativeQuery expected;
			if (!decodeNarrativeQuery(tuple->fields[1].value, expected) || queries.calls[0] != expected)
				return 4;
			std::printf("query\t%u\t%u\t%u\t%u\n", 57 + i, node.offset, unsigned(expected), 0x8100 + unsigned(expected));
			++count;
		}
	std::printf("native_query_corpus=%u\n", count);
	return count == 163 ? 0 : 5;
}
#ifdef SNATCHER_RUNTIME_TEST_MAIN
int main(int argc, char **argv) {
	runRuntimeTests();
	if (argc == 3 && std::string(argv[1]) == "--queries")
		return runNativeQueryCorpus(argv[2]);
	if (argc == 1)
		return 0;
	if (argc == 3 && std::string(argv[1]) == "--native-actions")
		return runNativeActionCorpus(argv[2]);
	if (argc == 3 && std::string(argv[1]) == "--phase7-native-actions")
		return runNativeActionCorpus(argv[2], true);
	if ((argc != 3 && argc != 4 && argc != 5) || std::string(argv[1]) != "--original")
		return 2;
	using namespace Snatcher;
	std::vector<Scenario> all;
	std::string error;
	for (unsigned i = 0; i < 39; ++i) {
		char file[32];
		std::snprintf(file, sizeof(file), "/SP%02u.BIN", i);
		std::ifstream f((std::string(argv[2]) + file).c_str(), std::ios::binary);
		std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
		Scenario s;
		if (!parseScenario(data.data(), data.size(), s, error))
			return 1;
		all.push_back(s);
	}
	EventScheduler events;
	SemanticTrace trace;
	trace.enable(true);
	NarrativeRuntime r(all, events, trace);
	std::vector<uint8_t> state(352, 0);
	// Actual SP06 conditional and both independently verified branches.
	for (unsigned i = 0; i < 2; ++i) {
		writePacked(state, 15, uint16_t(i), error);
		check(r.start(Cursor(0x3f, 4610), state, error) && r.run() == kRuntimeWaiting, "original SP06 branch");
		check(r.requests().size() == 1 && r.requests()[0].owner.node == (i ? 4618u : 4624u), "original SP06 actual dialogue destination");
	}
	state.assign(352, 0);
	check(r.start(Cursor(0x3a, 2857), state, error) && r.run() == kRuntimePassFinished, "original local body");
	for (uint16_t selector : {576, 592, 608}) {
		uint16_t v;
		check(readPacked(r.packed(), selector, v, error) && v == 1, "original SP01 state effect");
	}
	// A controlled original-data route; its initial entry/state are fixture inputs.
	check(r.start(Cursor(0x3a, 0), state, error) && r.run() == kRuntimeWaiting, "SP01 original dialogue request");
	check(r.requests().size() == 1 && r.requests()[0].second == 1207, "original dialogue identity");
	check(events.complete(r.requests()[0].token, false, error) && r.resumeCompleted(error) && r.status() == kRuntimeRunning, "original continuation after supplied completion");
	RuntimeStatus status = r.run();
	check(status == kRuntimeChoices, "original menu constructed");
	const std::vector<uint16_t> choices = r.control().availableChoices();
	auto outer = std::find(choices.begin(), choices.end(), 8);
	check(outer != choices.end(), "original outer choice exists");
	check(r.choose(unsigned(outer - choices.begin() + 1), error) && r.run() == kRuntimeChoices, "original nested menu");
	const std::vector<uint16_t> innerChoices = r.control().availableChoices();
	auto inner = std::find(innerChoices.begin(), innerChoices.end(), 285);
	check(inner != innerChoices.end(), "original inner choice exists");
	check(r.choose(unsigned(inner - innerChoices.begin() + 1), error), "original selected choice");
	status = r.run();
	for (unsigned guard = 0; status == kRuntimeRunning && guard < 16; ++guard)
		status = r.run();
	std::printf("original route status=%u cursor=%u:%u diagnostic=%s\n", unsigned(status), r.cursor().resource, r.cursor().node, r.diagnostic().c_str());
	for (const TraceEntry &t : trace.entries())
		std::printf("%llu\t%u\t%u\t%s\t%u\t%u\n", (unsigned long long)t.sequence, t.cursor.resource, t.cursor.node, t.category.c_str(), t.a, t.b);
	if (argc >= 4) {
		std::ifstream oracle(argv[3]);
		unsigned resource, node, expected;
		size_t count = 0;
		while (oracle >> resource >> node >> expected) {
			uint32_t end;
			check(r.logicalSkip(Cursor(uint16_t(resource), node), end) && end == expected, "full original logical skip");
			++count;
		}
		check(count == 67704, "full logical oracle count");
		std::printf("logical_skip_exact=%zu\n", count);
	}
	if (argc == 5) {
		std::ifstream oracle(argv[4]);
		unsigned resource, node, wrapped, count;
		size_t n = 0;
		while (oracle >> resource >> node >> wrapped >> count) {
			std::vector<Cursor> items;
			check(r.logicalList(Cursor(uint16_t(resource), node), items) && items.size() == count && uint8_t(items.size()) == wrapped, "full original logical list count");
			++n;
		}
		check(n == 20520, "logical list oracle count");
		std::printf("logical_lists_exact=%zu\n", n);
	}
	return 0;
}
#endif
