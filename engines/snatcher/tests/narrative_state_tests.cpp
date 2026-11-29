/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../narrative_state.h"
#include "../event_state.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
namespace {
unsigned checks;
void check(bool value, const char *reason) {
	++checks;
	if (!value)
		throw std::runtime_error(reason);
}
Snatcher::Scenario parsed(const std::vector<uint8_t> &code) {
	Snatcher::Scenario value;
	std::string error;
	check(Snatcher::parseScenario(code.data(), code.size(), value, error), "snapshot fixture grammar");
	return value;
}
struct Random : Snatcher::NarrativeRandomSource {
	unsigned calls;
	Random() : calls(0) {}
	bool next(uint16_t &value, std::string &) {
		++calls;
		value = 0;
		return true;
	}
};
} // namespace
int runNarrativeStateTests() {
	using namespace Snatcher;
	std::string error, disc(64, 'a');
	ControlState control(0);
	ControlSnapshot controlState;
	check(control.snapshot(controlState, error), "empty control safe boundary");
	check(control.beginChoice(7, error) == kChoiceOffered && control.respond(1, error) && control.beginPass(error) && control.beginChoice(7, error) == kChoiceEntered, "active choice scope fixture");
	check(!control.snapshot(controlState, error), "mid-choice scope cannot serialize as safe boundary");
	check(control.endChoice(error) && control.snapshot(controlState, error), "completed choice scope serializable");
	ControlState copied;
	check(copied.restore(controlState, error) && copied.selectedPath() == std::vector<uint16_t>(1, 7) && copied.activationMode(), "choice path and activation mode restore");
	ControlSnapshot badControl = controlState;
	badControl.activations = {2};
	check(!copied.restore(badControl, error) && copied.selectedPath() == controlState.selected, "invalid activation floor restore transactional");
	badControl = controlState;
	badControl.activations = {1, 1};
	check(!copied.restore(badControl, error), "activation depths strictly increase");
	badControl = controlState;
	badControl.available.resize(32);
	check(!validateControlSnapshot(badControl, error), "control count bounded");
	std::vector<Scenario> scenarios(39);
	scenarios[0] = parsed({0x30, 0x27, 0x38, 0, 7, 0x30, 0x25, 0x14, 0, 0, 0x44, 0, 12});
	EventScheduler events;
	SemanticTrace trace;
	NarrativeRuntime runtime(scenarios, events, trace);
	NarrativeSnapshot initial;
	check(runtime.start(Cursor(57, 0), std::vector<uint8_t>(352, 0), error) && runtime.snapshot(disc, initial, error) && initial.status == kRuntimeRunning && initial.work.size() == 1, "capture native running entry work");
	NativeSaveSection section;
	check(encodeNarrativeState(initial, section, error) && section.id == kSaveNarrative && section.required, "versioned native narrative section");
	NarrativeSnapshot decoded;
	check(decodeNarrativeState(section, disc, decoded, error) && decoded.work.size() == 1 && decoded.scenarioStamps == initial.scenarioStamps, "running codec roundtrip");
	EventSnapshot emptyEvents = events.snapshot();
	EventScheduler recreatedEvents;
	SemanticTrace recreatedTrace;
	NarrativeRuntime recreated(scenarios, recreatedEvents, recreatedTrace);
	std::vector<EventRebind> bindings;
	check(recreated.restore(decoded, disc, emptyEvents, bindings, error) && bindings.empty() && recreatedEvents.generation() > emptyEvents.generation && recreated.run() == kRuntimeChoices, "recreated native interpreter runs saved work");
	check(runtime.run() == kRuntimeChoices, "original interpreter reaches choices");
	NarrativeSnapshot choices;
	check(runtime.snapshot(disc, choices, error) && choices.control.available == std::vector<uint16_t>(1, 7) && choices.work.empty(), "capture semantic choice boundary");
	NarrativeSnapshot invalidControl = choices;
	invalidControl.control.available[0] = 99;
	uint32_t priorGeneration = recreatedEvents.generation();
	check(!recreated.restore(invalidControl, disc, events.snapshot(), bindings, error) && recreatedEvents.generation() == priorGeneration, "unavailable source command identity rejects transactionally");
	invalidControl = choices;
	invalidControl.control.selected.push_back(99);
	check(!recreated.restore(invalidControl, disc, events.snapshot(), bindings, error), "selected command identity must occur in loaded source catalog");
	invalidControl = choices;
	invalidControl.control.history.push_back(0xfffe);
	check(!recreated.restore(invalidControl, disc, events.snapshot(), bindings, error), "historical cursor must be a decoded catalog node");
	// Historical command identities may belong to a different loaded resource.
	scenarios[1] = parsed({0x38, 0, 9, 0x2d});
	check(runtime.snapshot(disc, choices, error), "refresh source identity after adding historical resource fixture");
	invalidControl = choices;
	invalidControl.control.selected.push_back(9);
	invalidControl.control.history.push_back(0);
	check(recreated.restore(invalidControl, disc, events.snapshot(), bindings, error), "historical command and cursor preserve their source domains across resources");
	invalidControl = choices;
	invalidControl.control.available[0] = 9;
	check(!recreated.restore(invalidControl, disc, events.snapshot(), bindings, error), "current available commands cannot borrow another resource's identities");
	events.pause(true);
	check(encodeNarrativeState(choices, section, error) && decodeNarrativeState(section, disc, decoded, error) && recreated.restore(decoded, disc, events.snapshot(), bindings, error) && recreatedEvents.paused() && !recreated.chooseReference(7, error), "paused menu owner restores without accepting input");
	recreatedEvents.pause(false);
	events.pause(false);
	check(recreated.chooseReference(7, error) && recreated.run() == kRuntimeWaiting, "restore choices then real reference selection");
	check(runtime.chooseReference(7, error) && runtime.run() == kRuntimeWaiting && recreated.packed() == runtime.packed(), "restored selection state matches uninterrupted execution");
	NarrativeSnapshot waiting;
	check(runtime.snapshot(disc, waiting, error) && waiting.requests.size() == 1, "capture pending dialogue ownership");
	EventSnapshot waitingEvents = events.snapshot();
	EventToken old = waiting.requests[0].token;
	NativeSaveSection eventSection;
	check(encodeNarrativeState(waiting, section, error) && encodeEventState(waitingEvents, eventSection, error), "encode independently owned narrative/event sections");
	NativeSaveEnvelope envelope;
	envelope.sections = {section, eventSection};
	std::vector<uint8_t> save;
	check(encodeNativeSave(envelope, disc, {kSaveNarrative, kSaveEvents}, save, error), "SNSV paired owner envelope");
	NativeSaveEnvelope loaded;
	check(!decodeNativeSave(save.data(), save.size(), std::string(64, 'b'), {kSaveNarrative, kSaveEvents}, loaded, error), "disc mismatch rejects at SNSV boundary");
	check(decodeNativeSave(save.data(), save.size(), disc, {kSaveNarrative, kSaveEvents}, loaded, error) && loaded.sections.size() == 2, "SNSV reopen owner payloads");
	EventSnapshot loadedEvents;
	check(decodeNarrativeState(loaded.sections[0], disc, decoded, error) && decodeEventState(loaded.sections[1], loadedEvents, error), "decode section identities after reopen");
	check(recreated.restore(decoded, disc, loadedEvents, bindings, error) && bindings.size() == 1 && recreated.status() == kRuntimeWaiting && recreated.requests()[0].token == bindings[0].current, "pending owner token rebound after recreation");
	check(!recreatedEvents.complete(old, false, error) && recreatedEvents.awaiting(bindings[0].current), "old owner callback cannot resume restored narrative");
	check(recreatedEvents.complete(bindings[0].current, false, error) && recreated.resumeCompleted(error) && recreated.status() == kRuntimePassFinished, "actual fresh owner completion continues native interpreter");
	check(!recreatedEvents.complete(bindings[0].current, false, error), "duplicate restored completion rejected");
	uint32_t stableGeneration = recreatedEvents.generation();
	NarrativeSnapshot bad = waiting;
	bad.requests[0].second = 13;
	check(!recreated.restore(bad, disc, waitingEvents, bindings, error) && recreatedEvents.generation() == stableGeneration && recreated.status() == kRuntimePassFinished, "source dialogue operand mismatch rejects without mutating live owners");
	bad = waiting;
	bad.requests[0].kind = kRequestPcm;
	check(!recreated.restore(bad, disc, waitingEvents, bindings, error) && recreatedEvents.generation() == stableGeneration, "source request kind mismatch rejects transactionally");
	bad = waiting;
	bad.requests[0].token.id++;
	check(!recreated.restore(bad, disc, waitingEvents, bindings, error), "missing event association rejects");
	bad = waiting;
	bad.requests.clear();
	check(!recreated.restore(bad, disc, waitingEvents, bindings, error), "orphan scheduler event cannot be dropped or guessed");
	bad = waiting;
	bad.cursor.node = 0xfffffff0;
	check(!recreated.restore(bad, disc, waitingEvents, bindings, error), "non-node cursor rejected");
	bad = waiting;
	bad.scenarioStamps[0] ^= 1;
	check(!recreated.restore(bad, disc, waitingEvents, bindings, error), "changed decoded source rejects");
	check(!recreated.restore(waiting, std::string(64, 'b'), waitingEvents, bindings, error), "payload disc mismatch rejected independently");
	// Every truncation and invalid version leaves the output owner snapshot intact.
	check(encodeNarrativeState(waiting, section, error), "encode corruption fixture");
	NarrativeSnapshot unchanged = choices;
	for (size_t size = 0; size < section.bytes.size(); ++size) {
		NativeSaveSection truncated = section;
		truncated.bytes.resize(size);
		check(!decodeNarrativeState(truncated, disc, unchanged, error) && unchanged.status == choices.status && unchanged.control.available == choices.control.available, "all narrative truncations reject transactionally");
	}
	NativeSaveSection damaged = section;
	damaged.version = 2;
	check(!decodeNarrativeState(damaged, disc, unchanged, error), "unknown narrative schema version");
	damaged = section;
	damaged.bytes[5] = 1;
	check(!decodeNarrativeState(damaged, disc, unchanged, error), "reserved narrative header flags");
	damaged = section;
	damaged.bytes.push_back(0);
	check(!decodeNarrativeState(damaged, disc, unchanged, error), "trailing narrative payload bytes");
	// Posted completion remains posted, not a second pending job.
	check(events.complete(old, false, error), "post original dialogue completion");
	check(runtime.snapshot(disc, waiting, error) && recreated.restore(waiting, disc, events.snapshot(), bindings, error) && !recreatedEvents.awaiting(bindings[0].current) && recreated.resumeCompleted(error) && recreated.status() == kRuntimePassFinished, "posted FIFO completion survives owner recreation");
	// Delivered requests are omitted while another owner still remains pending.
	scenarios[0] = parsed({0x30, 0x25, 4, 0, 5, 0x44, 0, 12});
	check(runtime.start(Cursor(57, 0), std::vector<uint8_t>(352, 0), error) && runtime.run() == kRuntimeWaiting && runtime.requests().size() == 2, "multiple owner request fixture");
	old = runtime.requests()[0].token;
	check(events.complete(old, false, error) && runtime.resumeCompleted(error) && runtime.status() == kRuntimeWaiting && runtime.snapshot(disc, waiting, error) && waiting.requests.size() == 1 && waiting.requests[0].kind == kRequestDialogue, "snapshot retains only actual outstanding owner");
	check(recreated.restore(waiting, disc, events.snapshot(), bindings, error) && bindings.size() == 1 && recreatedEvents.complete(recreated.requests()[0].token, false, error) && recreated.resumeCompleted(error) && recreated.status() == kRuntimePassFinished, "partial-delivery restore continues once remaining owner completes");
	// Pending cross-resource continuation is semantic, independent of requests.
	scenarios[0] = parsed({0x30, 0x25, 4, 0, 5, 0x2c, 0x21, 0, 58, 0, 0});
	scenarios[1] = parsed({0x14, 0, 0});
	check(runtime.start(Cursor(57, 0), std::vector<uint8_t>(352, 0), error) && runtime.run() == kRuntimeWaiting && runtime.snapshot(disc, waiting, error) && waiting.hasPending && waiting.pending == Cursor(58, 0), "capture pending cross-resource continuation");
	check(recreated.restore(waiting, disc, events.snapshot(), bindings, error) && recreatedEvents.complete(recreated.requests()[0].token, false, error) && recreated.resumeCompleted(error) && recreated.status() == kRuntimeRunning && recreated.run() == kRuntimePassFinished, "restored completion follows actual pending handoff");
	uint16_t value = 0;
	check(readPacked(recreated.packed(), 0, value, error) && value == 1, "restored handoff executes target source mutation");
	// Cross-resource return stacks survive at a real running boundary.
	scenarios[0] = parsed({0x0b, 0x21, 0, 58, 0, 0});
	scenarios[1] = parsed({0x3a});
	check(runtime.start(Cursor(57, 0), std::vector<uint8_t>(352, 0), error) && runtime.run() == kRuntimeRunning && runtime.snapshot(disc, initial, error) && initial.returns == std::vector<Cursor>(1, Cursor(57, 0)), "capture cross-resource return stack");
	check(recreated.restore(initial, disc, events.snapshot(), bindings, error) && recreated.run() == kRuntimeRunning && recreated.snapshot(disc, decoded, error) && decoded.entry == Cursor(57, 0) && decoded.returns.empty(), "restored source return consumes semantic stack");
	// RNG state is never serialized or silently reconstructed.
	scenarios[0] = parsed({0x3e, 0, 15, 0x14, 0, 0});
	Random random;
	runtime.setRandomSource(&random);
	check(runtime.start(Cursor(57, 0), std::vector<uint8_t>(352, 0), error) && runtime.snapshot(disc, initial, error) && initial.randomOwnerAttached, "record external RNG rebind requirement only");
	check(recreated.restore(initial, disc, events.snapshot(), bindings, error) && recreated.randomOwnerNeedsRebind() && recreated.run() == kRuntimeUnsupported && random.calls == 0, "restored interpreter cannot draw guessed RNG state");
	check(recreated.restore(initial, disc, events.snapshot(), bindings, error), "repeat restore RNG fixture");
	recreated.setRandomSource(&random);
	check(!recreated.randomOwnerNeedsRebind() && recreated.run() == kRuntimePassFinished && random.calls == 1, "explicit external RNG rebinding permits exactly one draw");
	// Cancellation disposition is retained rather than converted to success.
	scenarios[0] = parsed({0x44, 0, 1});
	runtime.setRandomSource(nullptr);
	check(runtime.start(Cursor(57, 0), std::vector<uint8_t>(352, 0), error) && runtime.run() == kRuntimeWaiting && events.complete(runtime.requests()[0].token, true, error) && runtime.snapshot(disc, waiting, error), "capture pending cancellation");
	check(recreated.restore(waiting, disc, events.snapshot(), bindings, error) && !recreated.resumeCompleted(error) && recreated.status() == kRuntimeError, "restored cancellation preserves unresolved narrative cancellation contract");
	check(!recreated.snapshot(disc, initial, error), "error boundary cannot advertise safe gameplay snapshot");
	// Native semantic operations preserve source identity and real command events.
	for (unsigned sub = 9; sub <= 11; ++sub) {
		scenarios[0] = parsed({0x42, 0x22, 0, uint8_t(sub), 0, uint8_t(sub - 9)});
		check(runtime.start(Cursor(57, 0), std::vector<uint8_t>(352, 0), error) && runtime.run() == kRuntimeWaiting && runtime.snapshot(disc, waiting, error), "semantic native owner snapshot");
		EventSnapshot pending = events.snapshot();
		check(pending.pending.size() == 1 && pending.pending[0].kind == kCommandEvent, "semantic native owner has command event");
		check(encodeNarrativeState(waiting, section, error) && decodeNarrativeState(section, disc, decoded, error) && recreated.restore(decoded, disc, pending, bindings, error) && recreated.requests()[0].kind == RequestKind(kRequestCoordinatorControl + sub - 9), "semantic owner versioned roundtrip/rebind");
		NarrativeSnapshot forged = decoded;
		forged.requests[0].first ^= 1;
		check(!recreated.restore(forged, disc, pending, bindings, error), "semantic native source operand binding rejects forgery");
		forged = decoded;
		forged.requests[0].kind = sub == 11 ? kRequestCoordinatorControl : kRequestPresentationBookmark;
		check(!recreated.restore(forged, disc, pending, bindings, error), "semantic native source kind binding rejects forgery");
		check(recreatedEvents.complete(recreated.requests()[0].token, false, error) && recreated.resumeCompleted(error) && recreated.status() == kRuntimePassFinished, "semantic native owner completion resumes once");
	}
	const uint16_t settingFields[] = {0x971a, 0x9718, 0x971c, 0x971e, 0x78e2, 0x79ee, 0xffff};
	for (unsigned field = 0; field < kNarrativeSettingCount; ++field) {
		uint16_t address = settingFields[field];
		scenarios[0] = parsed({0x42, 0x24, 0, 6, uint8_t(field == 3 ? 0x23 : 0x22), uint8_t(address >> 8), uint8_t(address), 0, 1});
		check(runtime.start(Cursor(57, 0), std::vector<uint8_t>(352, 0), error) && runtime.run() == kRuntimeWaiting && runtime.snapshot(disc, waiting, error), "typed setting snapshot");
		auto pending = events.snapshot();
		check(encodeNarrativeState(waiting, section, error) && decodeNarrativeState(section, disc, decoded, error) && recreated.restore(decoded, disc, pending, bindings, error) && recreated.requests()[0].kind == kRequestSemanticSetting, "typed setting codec and scheduler rebind");
		auto forged = decoded;
		forged.requests[0].first = uint16_t((field + 1) % kNarrativeSettingCount);
		check(!recreated.restore(forged, disc, pending, bindings, error), "typed setting owner forgery rejected");
		forged = decoded;
		forged.requests[0].second ^= 1;
		check(!recreated.restore(forged, disc, pending, bindings, error), "typed setting source value forgery rejected");
		forged = decoded;
		forged.requests[0].first = kNarrativeSettingCount;
		check(!validateNarrativeSnapshot(forged, error), "out-of-domain semantic owner rejects before serialization");
	}
	scenarios[0] = parsed({0x30, 0x25, 0x42, 0x22, 0, 1, 0, 1, 0x14, 0, 0});
	check(runtime.start(Cursor(57, 0), std::vector<uint8_t>(352, 0), error), "source-time original save capture fixture");
	runtime.establishFreshProgression();
	check(runtime.run() == kRuntimeWaiting && runtime.packed()[0] == 0x80 && runtime.requests().size() == 1 && runtime.requests()[0].gameSave.packed[0] == 0, "original save captures packed state before subsequent same-pass mutations");
	check(runtime.snapshot(disc, waiting, error) && encodeNarrativeState(waiting, section, error) && section.bytes[4] == 4 && decodeNarrativeState(section, disc, decoded, error), "version4 retains the source-time original-save capture");
	check(recreated.restore(decoded, disc, events.snapshot(), bindings, error) && recreated.requests()[0].gameSave.packed[0] == 0 && recreated.packed()[0] == 0x80, "source-time capture and current story remain distinct after recreation");
	{
		NarrativeSnapshot extended = waiting;
		extended.requests.clear();
		for (unsigned i = 0; i < kNativeEventCapacity; ++i) {
			RuntimeRequest request = waiting.requests[0];
			request.token = EventToken(1000 + i, 11);
			extended.requests.push_back(request);
		}
		NativeSaveSection large;
		NarrativeSnapshot loaded;
		check(encodeNarrativeState(extended, large, error) && large.bytes[4] == 5 && decodeNarrativeState(large, disc, loaded, error) && loaded.requests.size() == kNativeEventCapacity, "all legal request owners roundtrip through version5 two-byte count");
		auto mislabeled = large;
		mislabeled.bytes[4] = 4;
		check(!decodeNarrativeState(mislabeled, disc, loaded, error), "legacy narrative cannot reinterpret an extended count");
	}
	NarrativeSnapshot invalidCapture = decoded;
	invalidCapture.requests[0].gameSave.packed.pop_back();
	check(!recreated.restore(invalidCapture, disc, events.snapshot(), bindings, error), "truncated original-save capture rejects before mutation");
	NativeSaveSection oldCapture = section;
	oldCapture.bytes[4] = 3;
	check(!decodeNarrativeState(oldCapture, disc, initial, error), "older narrative formats cannot silently discard a new save capture");
	scenarios[0] = parsed({0x2b, 0, 0});
	check(runtime.start(Cursor(0x39, 0), std::vector<uint8_t>(352, 0), error) && runtime.run() == kRuntimeRunning && runtime.snapshot(disc, initial, error) && initial.menuSelectionResetPending, "snapshot retains accepted transfer selection reset");
	check(encodeNarrativeState(initial, section, error) && section.bytes[4] == 2 && decodeNarrativeState(section, disc, decoded, error) && decoded.menuSelectionResetPending, "SNNR2 roundtrip pending selection reset without changing outer section version");
	check(recreated.restore(decoded, disc, events.snapshot(), bindings, error) && recreated.consumeMenuSelectionReset() && !recreated.consumeMenuSelectionReset(), "restored selection reset is consumed exactly once");
	check(runtime.consumeMenuSelectionReset() && runtime.snapshot(disc, initial, error) && encodeNarrativeState(initial, section, error) && section.bytes[4] == 1 && decodeNarrativeState(section, disc, decoded, error) && !decoded.menuSelectionResetPending, "consumed reset preserves legacy SNNR1 encoding and decoding");
	NativeSaveSection forged = section;
	forged.bytes[8 + 64 + 1 + 39 * 8 + 1] |= 8;
	check(!decodeNarrativeState(forged, disc, decoded, error), "legacy SNNR1 rejects unversioned new reset flag");
	scenarios[0] = parsed({0x30, 0x25, 0x3d, 0x14, 2, 0x25, 0x42, 0x22, 0, 11, 0, 0, 0x25, 0x3d, 0x15, 3, 0x25, 0x42, 0x22, 0, 11, 0, 1, 0x3d, 0x14, 2});
	check(runtime.start(Cursor(57, 0), std::vector<uint8_t>(352, 0), error) && runtime.run() == kRuntimeWaiting && runtime.requests().size() == 4 && runtime.snapshot(disc, waiting, error) && waiting.bookmarkKnown && waiting.bookmarkedPresentation == 0x1402 && waiting.lastPresentation == 0x1402, "bookmark restore changes producer cache before subsequent scene deduplication");
	check(encodeNarrativeState(waiting, section, error) && section.bytes[4] == 3 && decodeNarrativeState(section, disc, decoded, error) && decoded.bookmarkKnown && decoded.bookmarkedPresentation == 0x1402, "SNNR3 source bookmark latch roundtrip");
	check(recreated.restore(decoded, disc, events.snapshot(), bindings, error) && recreated.lastPresentation() == 0x1402, "fresh runtime restores source bookmark cache ownership");
	auto invalidLatch = decoded;
	invalidLatch.bookmarkedPresentation = 0x8000;
	check(!validateNarrativeSnapshot(invalidLatch, error), "unknown bookmarked resource rejected");
	auto oldSchema = section;
	oldSchema.bytes[4] = 2;
	check(!decodeNarrativeState(oldSchema, disc, decoded, error), "legacy SNNR2 cannot silently consume new bookmark state");
	std::printf("narrative state contracts: %u checks, 0 failures\n", checks);
	return 0;
}
int runOriginalStateCorpus(const std::string &folder, const std::string &disc) {
	using namespace Snatcher;
	std::string error;
	unsigned accepted = 0, unsupported = 0, requests = 0;
	unsigned kinds[kRequestGameSave + 1] = {0};
	for (unsigned index = 0; index < 39; ++index) {
		char filename[32];
		std::snprintf(filename, sizeof(filename), "/SP%02u.BIN", index);
		std::ifstream file((folder + filename).c_str(), std::ios::binary);
		std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		std::vector<Scenario> scenarios(39);
		if (!file && !file.eof())
			return 2;
		if (!parseScenario(bytes.data(), bytes.size(), scenarios[index], error))
			return 2;
		EventScheduler beforeEvents, afterEvents;
		SemanticTrace beforeTrace, afterTrace;
		NarrativeRuntime before(scenarios, beforeEvents, beforeTrace), after(scenarios, afterEvents, afterTrace);
		for (const Node &node : scenarios[index].nodes) {
			switch (node.opcode) {
			case 0:
			case 4:
			case 5:
			case 0x0a:
			case 0x0d:
			case 0x0f:
			case 0x3d:
			case 0x41:
			case 0x42:
			case 0x43:
			case 0x44:
			case 0x45:
			case 0x46:
			case 0x47:
			case 0x48:
			case 0x49:
			case 0x4a:
				break;
			default:
				continue;
			}
			if (!before.start(Cursor(uint16_t(57 + index), node.offset), std::vector<uint8_t>(352, 0), error))
				return 3;
			RuntimeStatus status = before.run();
			if (status == kRuntimeUnsupported) {
				++unsupported;
				continue;
			}
			if (status != kRuntimeWaiting && status != kRuntimePassFinished) {
				std::fprintf(stderr, "unexpected corpus status %u:%u: %s\n", 57 + index, node.offset, before.diagnostic().c_str());
				return 4;
			}
			NarrativeSnapshot captured, decoded;
			NativeSaveSection section;
			std::vector<EventRebind> rebind;
			if (!before.snapshot(disc, captured, error) || !encodeNarrativeState(captured, section, error) || !decodeNarrativeState(section, disc, decoded, error) || !after.restore(decoded, disc, beforeEvents.snapshot(), rebind, error)) {
				std::fprintf(stderr, "snapshot corpus failure %u:%u: %s\n", 57 + index, node.offset, error.c_str());
				return 5;
			}
			if (after.status() != before.status() || after.packed() != before.packed() || after.requests().size() != before.requests().size() || after.lastPresentation() != before.lastPresentation())
				return 6;
			for (size_t i = 0; i < before.requests().size(); ++i) {
				const RuntimeRequest &a = before.requests()[i];
				const RuntimeRequest &b = after.requests()[i];
				if (a.kind != b.kind || !(a.owner == b.owner) || a.first != b.first || a.second != b.second || a.queue != b.queue || a.operands != b.operands || a.token == b.token || !afterEvents.awaiting(b.token))
					return 7;
				++kinds[a.kind];
				++requests;
			}
			++accepted;
		}
	}
	std::printf("{\"status\":\"PASS\",\"producer_snapshots_exact\":%u,\"pending_requests_exact\":%u,\"unsupported_producer_contexts\":%u,\"request_kind_counts\":[", accepted, requests, unsupported);
	for (unsigned i = 0; i <= kRequestGameSave; ++i)
		std::printf("%s%u", i ? "," : "", kinds[i]);
	std::printf("]}\n");
	return 0;
}
int main(int argc, char **argv) {
	try {
		if (argc == 4 && std::string(argv[1]) == "--original")
			return runOriginalStateCorpus(argv[2], argv[3]);
		if (argc != 1)
			return 2;
		return runNarrativeStateTests();
	} catch (const std::exception &error) {
		std::fprintf(stderr, "narrative state test failure: %s\n", error.what());
		return 1;
	}
}
