/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "narrative_state.h"
#include "native_archive.h"
namespace Snatcher {
namespace {
bool discValid(const std::string &disc) { return disc.size() == 64 && disc.find_first_not_of("0123456789abcdef") == std::string::npos; }
void put(std::vector<uint8_t> &out, uint64_t value, unsigned bytes) {
	while (bytes)
		out.push_back(uint8_t(value >> (--bytes * 8)));
}
void cursorPut(std::vector<uint8_t> &out, Cursor value) {
	put(out, value.resource, 2);
	put(out, value.node, 4);
}
struct Reader {
	const std::vector<uint8_t> &bytes;
	size_t cursor;
	bool good;
	Reader(const std::vector<uint8_t> &b) : bytes(b), cursor(8), good(true) {}
	uint64_t get(unsigned n) {
		if (cursor > bytes.size() || n > bytes.size() - cursor) {
			good = false;
			return 0;
		}
		uint64_t value = 0;
		while (n--)
			value = value << 8 | bytes[cursor++];
		return value;
	}
	Cursor location() {
		uint16_t resource = uint16_t(get(2));
		uint32_t node = uint32_t(get(4));
		return Cursor(resource, node);
	}
};
EventKind eventKind(RequestKind kind) { return kind == kRequestDialogue ? kDialogueEvent : kind == kRequestPresentation                           ? kAnimationEvent
																					   : (kind == kRequestActorAction || kind >= kRequestCommand) ? kCommandEvent
																																				  : kAudioEvent; }
void hashWord(uint64_t &hash, uint64_t value, unsigned bytes) {
	while (bytes) {
		hash ^= uint8_t(value >> (--bytes * 8));
		hash *= UINT64_C(1099511628211);
	}
}
bool choiceReference(const Scenario &scenario, uint16_t reference) {
	for (const Node &node : scenario.nodes)
		if (node.opcode == 0x38 && node.fields.size() == 1 && node.fields[0].value == reference)
			return true;
	return false;
}
bool sourceRequest(const RuntimeRequest &request, const Scenario &scenario) {
	const Node *node = scenario.at(request.owner.node);
	if (!node)
		return false;
	const Node &n = *node;
	if (request.kind == kRequestDialogue) {
		if (n.opcode == 0x44)
			return n.fields.size() == 1 && request.first == 0 && request.second == n.fields[0].value;
		const Node *tuple = n.opcode == 0x43 && n.children.size() == 1 ? scenario.at(n.children[0]) : nullptr;
		return tuple && tuple->opcode == 0x20 && tuple->fields.size() == 2 && request.first == tuple->fields[0].value && request.second == tuple->fields[1].value;
	}
	if (request.kind == kRequestAudioWait)
		return n.opcode == 0x46 && !request.first && !request.second;
	if (request.kind == kRequestPcm || request.kind == kRequestEffect || request.kind == kRequestPresentation || request.kind == kRequestFm) {
		unsigned opcode = request.kind == kRequestPcm ? 4 : request.kind == kRequestEffect     ? 5
														: request.kind == kRequestPresentation ? 0x3d
																							   : 0x0a;
		return n.opcode == opcode && n.fields.size() == 1 && request.first == n.fields[0].value && !request.second;
	}
	if (request.kind == kRequestActorAction) {
		if (n.opcode == 0x45)
			return n.fields.size() == 1 && request.first == n.fields[0].value && request.second == 3;
		const Node *tuple = n.children.size() == 1 ? scenario.at(n.children[0]) : nullptr;
		if (!tuple || tuple->fields.size() != 2)
			return false;
		if (n.opcode == 0 && tuple->opcode == 0x23)
			return request.first == tuple->fields[0].value && request.second == tuple->fields[1].value;
		return n.opcode == 0x42 && tuple->opcode == 0x22 && tuple->fields[0].value == 8 && !tuple->fields[1].value && request.first == 1 && request.second == 2;
	}
	if (request.kind == kRequestSemanticSetting) {
		const Node *tuple = n.opcode == 0x42 && n.children.size() == 1 ? scenario.at(n.children[0]) : nullptr;
		const Node *pair = tuple && tuple->children.size() == 1 ? scenario.at(tuple->children[0]) : nullptr;
		NarrativeSetting setting;
		return tuple && tuple->opcode == 0x24 && tuple->fields.size() == 1 && tuple->fields[0].value == 6 && pair && (pair->opcode == 0x22 || pair->opcode == 0x23) && pair->fields.size() == 2 && pair->children.empty() && decodeNarrativeSetting(pair->fields[0].value, setting) && request.first == uint16_t(setting) && request.second == pair->fields[1].value;
	}
	if (request.kind >= kRequestCoordinatorControl && request.kind <= kRequestPresentationBookmark) {
		const Node *tuple = n.opcode == 0x42 && n.children.size() == 1 ? scenario.at(n.children[0]) : nullptr;
		return tuple && (tuple->opcode == 0x22 || tuple->opcode == 0x23) && tuple->fields.size() == 2 && tuple->children.empty() && tuple->fields[0].value == 9 + unsigned(request.kind - kRequestCoordinatorControl) && request.first == tuple->fields[1].value && (request.kind == kRequestPresentationBookmark && !request.first ? (request.second == 0xffff || (request.second >> 8) < 97) : !request.second);
	}
	if (request.kind == kRequestGameSave) {
		const Node *tuple = n.opcode == 0x42 && n.children.size() == 1 ? scenario.at(n.children[0]) : nullptr;
		return tuple && tuple->opcode == 0x22 && tuple->fields.size() == 2 && tuple->children.empty() && tuple->fields[0].value == 1 && tuple->fields[1].value >= 1 && tuple->fields[1].value <= 4 && request.first == tuple->fields[1].value && request.queue == 30 && request.operands.empty() && request.gameSave.known && scenario.at(request.gameSave.entry) && (request.second == 0xffff || (request.second >> 8) < 97);
	}
	if (request.kind != kRequestCommand)
		return false;
	uint16_t queue = 0;
	std::vector<uint16_t> operands;
	if (n.opcode == 0x0d || n.opcode == 0x0f || n.opcode == 0x47 || n.opcode == 0x48 || n.opcode == 0x49 || n.opcode == 0x4a) {
		queue = n.opcode == 0x0d ? 14 : n.opcode == 0x0f ? 28
									: n.opcode == 0x47   ? 19
									: n.opcode == 0x48   ? 11
									: n.opcode == 0x49   ? 25
														 : 16;
		if (n.opcode == 0x0d || n.opcode == 0x0f || n.opcode == 0x4a) {
			if (n.fields.size() != 1)
				return false;
			operands.push_back(n.fields[0].value);
		}
	} else if (n.opcode == 0x41 && n.fields.size() == 1) {
		uint16_t sub = n.fields[0].value;
		if (sub != 0 && sub != 2 && sub != 3)
			return false;
		queue = sub == 0 ? 4 : sub == 2 ? 33
										: 31;
	} else if (n.opcode == 0x42 && n.children.size() == 1) {
		const Node *tuple = scenario.at(n.children[0]);
		if (!tuple || tuple->fields.empty())
			return false;
		uint16_t sub = tuple->fields[0].value;
		if (tuple->opcode == 0x23 && tuple->fields.size() == 2 && sub == 4) {
			queue = 24;
			operands.push_back(tuple->fields[1].value);
		} else if (tuple->opcode == 0x22 && tuple->fields.size() == 2 && sub == 7) {
			queue = 29;
			operands.push_back(tuple->fields[1].value ? 1 : 0);
		} else if (tuple->opcode == 0x24 && tuple->children.size() == 1 && (sub == 8 || sub == 13)) {
			const Node *head = scenario.at(tuple->children[0]);
			const Node *pair = head && head->children.size() == 1 ? scenario.at(head->children[0]) : nullptr;
			if (!head || head->opcode != 0x1f || head->fields.size() != 1 || !pair || pair->opcode != (sub == 8 ? 0x22 : 0x1e) || pair->fields.size() != 2)
				return false;
			queue = sub == 8 ? 21 : 27;
			if (sub == 13)
				operands.push_back(head->fields[0].value);
			operands.push_back(pair->fields[0].value);
			operands.push_back(pair->fields[1].value);
		} else
			return false;
	} else
		return false;
	return request.queue == queue && request.operands == operands;
}
} // namespace
uint64_t narrativeScenarioStamp(const Scenario &scenario) {
	uint64_t hash = UINT64_C(14695981039346656037);
	hashWord(hash, scenario.size, 8);
	hashWord(hash, scenario.codeBytes, 8);
	hashWord(hash, scenario.textBytes, 8);
	hashWord(hash, scenario.nodes.size(), 4);
	for (const Node &node : scenario.nodes) {
		hashWord(hash, node.offset, 4);
		hashWord(hash, node.end, 4);
		hashWord(hash, node.opcode, 1);
		hashWord(hash, node.hasReference, 1);
		hashWord(hash, node.reference, 2);
		hashWord(hash, node.fields.size(), 4);
		for (const Field &field : node.fields) {
			hashWord(hash, field.type, 1);
			hashWord(hash, field.offset, 4);
			hashWord(hash, field.value, 2);
		}
		hashWord(hash, node.children.size(), 4);
		for (uint32_t child : node.children)
			hashWord(hash, child, 4);
	}
	return hash;
}
bool rebindNarrativeScenario(NarrativeSnapshot &state, unsigned index, const Scenario &previous, const Scenario &current, std::string &error) {
	error.clear();
	if (index >= state.scenarioStamps.size() || state.scenarioStamps[index] != narrativeScenarioStamp(previous)) {
		error = "narrative variant source fingerprint mismatch";
		return false;
	}
	const uint16_t resource = uint16_t(57 + index);
	auto compatible = [&](Cursor cursor) {if(cursor.resource!=resource)return true;const Node* a=previous.at(cursor.node);const Node* b=current.at(cursor.node);if(!a||!b||a->offset!=b->offset||a->end!=b->end||a->opcode!=b->opcode||a->hasReference!=b->hasReference||a->reference!=b->reference||a->children!=b->children||a->fields.size()!=b->fields.size())return false;for(size_t i=0;i<a->fields.size();++i)if(a->fields[i].type!=b->fields[i].type||a->fields[i].offset!=b->fields[i].offset||a->fields[i].value!=b->fields[i].value)return false;return true; };
	if (!compatible(state.cursor) || !compatible(state.entry) || (state.hasPending && !compatible(state.pending))) {
		error = "narrative variant changes an active instruction";
		return false;
	}
	for (const auto &w : state.work)
		if (!compatible(w.cursor)) {
			error = "narrative variant changes pending work";
			return false;
		}
	for (Cursor c : state.returns)
		if (!compatible(c)) {
			error = "narrative variant changes a return instruction";
			return false;
		}
	for (const auto &r : state.requests)
		if (!compatible(r.owner)) {
			error = "narrative variant changes a request owner";
			return false;
		}
	state.scenarioStamps[index] = narrativeScenarioStamp(current);
	return true;
}
bool validateNarrativeSnapshot(const NarrativeSnapshot &state, std::string &error) {
	error.clear();
	if (!discValid(state.disc) || state.scenarioStamps.size() != 39 || (state.status == kRuntimeIdle ? !state.packed.empty() : state.packed.size() != 352) || !validateControlSnapshot(state.control, error)) {
		if (error.empty())
			error = "narrative snapshot identity/source/state extent";
		return false;
	}
	if (state.status == kRuntimeIdle) {
		if (!(state.cursor == Cursor()) || !(state.entry == Cursor()) || state.hasPending || !state.work.empty() || !state.locals.empty() || !state.returns.empty() || !state.requests.empty() || !state.control.available.empty() || !state.control.selected.empty() || state.bookmarkKnown || state.progressionKnown) {
			error = "Dormant narrative has active story owners";
			return false;
		}
		return true;
	}
	if ((state.bookmarkKnown && state.bookmarkedPresentation != 0xffff && (state.bookmarkedPresentation >> 8) >= 97) || (!state.bookmarkKnown && state.bookmarkedPresentation != 0xffff)) {
		error = "narrative bookmark latch domain";
		return false;
	}
	if (state.status != kRuntimeRunning && state.status != kRuntimeChoices && state.status != kRuntimeWaiting && state.status != kRuntimePassFinished) {
		error = "narrative snapshot is not a safe native traversal boundary";
		return false;
	}
	if (state.work.size() > 1 || !state.locals.empty() || state.returns.size() > 9 || state.requests.size() > kNativeEventCapacity) {
		error = "narrative snapshot stack/request boundary";
		return false;
	}
	if (state.status == kRuntimeRunning ? (state.work.size() != 1 || !(state.work[0].cursor == state.entry) || state.work[0].action || state.work[0].saved) : !state.work.empty()) {
		error = "narrative snapshot incomplete traversal work";
		return false;
	}
	if (state.control.current != state.entry.node || state.entry.node >= 0xffff || state.control.pending != (state.hasPending ? state.pending.node : 0xffff) || (state.hasPending && state.pending.node >= 0xffff) || (!state.hasPending && !(state.pending == Cursor()))) {
		error = "narrative snapshot continuation ownership";
		return false;
	}
	if ((state.status == kRuntimeChoices) != !state.control.available.empty() && state.status != kRuntimeWaiting) {
		error = "narrative snapshot menu boundary";
		return false;
	}
	if (state.status != kRuntimeWaiting && !state.requests.empty()) {
		error = "narrative snapshot requests outside event wait";
		return false;
	}
	for (size_t i = 0; i < state.requests.size(); ++i) {
		const RuntimeRequest &request = state.requests[i];
		if (request.kind < kRequestDialogue || request.kind > kRequestGameSave || !request.token.id || !request.token.generation || request.operands.size() > 3) {
			error = "narrative snapshot request domain";
			return false;
		}
		if (request.kind == kRequestSemanticSetting && request.first >= kNarrativeSettingCount) {
			error = "narrative snapshot setting identity domain";
			return false;
		}
		if (request.kind == kRequestCommand) {
			if (request.queue != request.first || request.second != (request.operands.empty() ? 0 : request.operands[0])) {
				error = "narrative snapshot command setup ownership";
				return false;
			}
		} else if (!request.operands.empty() || request.queue != (request.kind == kRequestActorAction ? 9 : request.kind == kRequestGameSave ? 30
																																			 : 0)) {
			error = "narrative snapshot request payload kind";
			return false;
		}
		const GameSaveContext &capture = request.gameSave;
		if (request.kind == kRequestGameSave) {
			if (!capture.known || capture.entry >= 65535 || capture.packed.size() != 352 || capture.history.size() > 3 || (!capture.progressionKnown && capture.progression)) {
				error = "original save capture domain";
				return false;
			}
		} else if (capture.known || capture.progressionKnown || capture.entry || capture.progression || !capture.packed.empty() || !capture.history.empty()) {
			error = "unowned original save capture";
			return false;
		}
		for (size_t j = 0; j < i; ++j)
			if (request.token == state.requests[j].token) {
				error = "narrative snapshot duplicate request token";
				return false;
			}
	}
	return true;
}
bool encodeNarrativeState(const NarrativeSnapshot &state, NativeSaveSection &section, std::string &error) {
	if (!validateNarrativeSnapshot(state, error))
		return false;
	if (state.status == kRuntimeIdle) {
		NativeArchive a;
		uint64_t magic = UINT64_C(0x534e4e4901000000);
		a.field(magic);
		for (char c : state.disc) {
			uint8_t v = uint8_t(c);
			a.field(v);
		}
		for (uint64_t v : state.scenarioStamps)
			a.field(v);
		NativeSaveSection idle(kSaveNarrative);
		idle.required = true;
		idle.bytes.swap(a.bytes);
		section = idle;
		return true;
	}
	NativeSaveSection out(kSaveNarrative);
	out.required = true;
	const uint8_t magic[] = {'S', 'N', 'N', 'R', 1, 0, 0, 0};
	out.bytes.assign(magic, magic + 8);
	if (state.menuSelectionResetPending)
		out.bytes[4] = 2;
	if (state.bookmarkKnown)
		out.bytes[4] = 3;
	for (const auto &request : state.requests)
		if (request.kind == kRequestGameSave)
			out.bytes[4] = 4;
	if (state.requests.size() > 64)
		out.bytes[4] = 5;
	out.bytes.insert(out.bytes.end(), state.disc.begin(), state.disc.end());
	put(out.bytes, state.scenarioStamps.size(), 1);
	for (uint64_t stamp : state.scenarioStamps)
		put(out.bytes, stamp, 8);
	put(out.bytes, state.status, 1);
	put(out.bytes, (state.hasPending ? 1 : 0) | (state.progressionKnown ? 2 : 0) | (state.randomOwnerAttached ? 4 : 0) | (state.menuSelectionResetPending ? 8 : 0) | (state.bookmarkKnown ? 16 : 0), 1);
	put(out.bytes, state.progressionSection, 2);
	put(out.bytes, state.lastPresentation, 2);
	if (state.bookmarkKnown)
		put(out.bytes, state.bookmarkedPresentation, 2);
	cursorPut(out.bytes, state.cursor);
	cursorPut(out.bytes, state.entry);
	cursorPut(out.bytes, state.pending);
	out.bytes.insert(out.bytes.end(), state.packed.begin(), state.packed.end());
	put(out.bytes, state.control.current, 2);
	put(out.bytes, state.control.pending, 2);
	put(out.bytes, state.control.activationMode, 1);
	const std::vector<uint16_t> *vectors[] = {&state.control.available, &state.control.selected, &state.control.activations, &state.control.history};
	for (const std::vector<uint16_t> *values : vectors) {
		put(out.bytes, values->size(), 1);
		for (uint16_t value : *values)
			put(out.bytes, value, 2);
	}
	put(out.bytes, state.work.size(), 2);
	put(out.bytes, state.locals.size(), 1);
	put(out.bytes, state.returns.size(), 1);
	put(out.bytes, state.requests.size(), out.bytes[4] >= 5 ? 2 : 1);
	for (const NarrativeWork &work : state.work) {
		cursorPut(out.bytes, work.cursor);
		put(out.bytes, work.action, 1);
		put(out.bytes, work.saved, 4);
	}
	for (uint32_t local : state.locals)
		put(out.bytes, local, 4);
	for (Cursor value : state.returns)
		cursorPut(out.bytes, value);
	for (const RuntimeRequest &request : state.requests) {
		put(out.bytes, request.kind, 1);
		cursorPut(out.bytes, request.owner);
		put(out.bytes, request.first, 2);
		put(out.bytes, request.second, 2);
		put(out.bytes, request.token.id, 8);
		put(out.bytes, request.token.generation, 4);
		put(out.bytes, request.queue, 2);
		put(out.bytes, request.operands.size(), 1);
		for (uint16_t value : request.operands)
			put(out.bytes, value, 2);
		if (request.kind == kRequestGameSave) {
			const auto &c = request.gameSave;
			put(out.bytes, c.progressionKnown ? 1 : 0, 1);
			put(out.bytes, c.entry, 2);
			put(out.bytes, c.progression, 2);
			put(out.bytes, c.history.size(), 1);
			for (uint16_t value : c.history)
				put(out.bytes, value, 2);
			out.bytes.insert(out.bytes.end(), c.packed.begin(), c.packed.end());
		}
	}
	section = out;
	return true;
}
bool decodeNarrativeState(const NativeSaveSection &section, const std::string &disc, NarrativeSnapshot &state, std::string &error) {
	error.clear();
	const std::vector<uint8_t> &bytes = section.bytes;
	if (section.id == kSaveNarrative && section.version == 1 && bytes.size() == 384 && bytes[0] == 'S' && bytes[1] == 'N' && bytes[2] == 'N' && bytes[3] == 'I') {
		NativeArchive a(bytes);
		uint64_t magic = 0;
		a.field(magic);
		NarrativeSnapshot idle;
		idle.status = kRuntimeIdle;
		for (unsigned i = 0; i < 64; ++i) {
			uint8_t v = 0;
			a.field(v);
			idle.disc.push_back(char(v));
		}
		for (unsigned i = 0; i < 39; ++i) {
			uint64_t v = 0;
			a.field(v);
			idle.scenarioStamps.push_back(v);
		}
		if (magic != UINT64_C(0x534e4e4901000000) || !a.finished() || idle.disc != disc || !validateNarrativeSnapshot(idle, error))
			return false;
		state = idle;
		return true;
	}
	if (section.id != kSaveNarrative || section.version != 1 || bytes.size() < 775 || bytes.size() > (bytes[4] >= 5 ? 262144 : bytes[4] == 4 ? 65536
																																			 : 16384) ||
		bytes[0] != 'S' || bytes[1] != 'N' || bytes[2] != 'N' || bytes[3] != 'R' || (bytes[4] != 1 && bytes[4] != 2 && bytes[4] != 3 && bytes[4] != 4 && bytes[4] != 5) || bytes[5] || bytes[6] || bytes[7] || !discValid(disc)) {
		error = "narrative payload header/version/extent";
		return false;
	}
	Reader reader(bytes);
	NarrativeSnapshot next;
	for (unsigned i = 0; i < 64; ++i)
		next.disc.push_back(char(reader.get(1)));
	if (next.disc != disc) {
		error = "narrative payload belongs to another disc";
		return false;
	}
	size_t stamps = size_t(reader.get(1));
	if (stamps != 39) {
		error = "narrative source stamp count";
		return false;
	}
	for (size_t i = 0; i < stamps; ++i)
		next.scenarioStamps.push_back(reader.get(8));
	next.status = RuntimeStatus(reader.get(1));
	unsigned flags = unsigned(reader.get(1));
	if (flags > (bytes[4] == 1 ? 7u : bytes[4] == 2 ? 15u
													: 31u)) {
		error = "narrative payload flags";
		return false;
	}
	next.bookmarkKnown = (flags & 16) != 0;
	next.menuSelectionResetPending = (flags & 8) != 0;
	next.hasPending = (flags & 1) != 0;
	next.progressionKnown = (flags & 2) != 0;
	next.randomOwnerAttached = (flags & 4) != 0;
	next.progressionSection = uint16_t(reader.get(2));
	next.lastPresentation = uint16_t(reader.get(2));
	if (next.bookmarkKnown)
		next.bookmarkedPresentation = uint16_t(reader.get(2));
	next.cursor = reader.location();
	next.entry = reader.location();
	next.pending = reader.location();
	for (unsigned i = 0; i < 352; ++i)
		next.packed.push_back(uint8_t(reader.get(1)));
	next.control.current = uint16_t(reader.get(2));
	next.control.pending = uint16_t(reader.get(2));
	unsigned activation = unsigned(reader.get(1));
	if (activation > 1) {
		error = "narrative payload activation flag";
		return false;
	}
	next.control.activationMode = activation != 0;
	std::vector<uint16_t> *vectors[] = {&next.control.available, &next.control.selected, &next.control.activations, &next.control.history};
	const unsigned limits[] = {31, 15, 8, 3};
	for (unsigned i = 0; i < 4; ++i) {
		size_t count = size_t(reader.get(1));
		if (count > limits[i]) {
			error = "narrative payload control capacity";
			return false;
		}
		for (size_t j = 0; j < count; ++j)
			vectors[i]->push_back(uint16_t(reader.get(2)));
	}
	size_t work = size_t(reader.get(2)), locals = size_t(reader.get(1)), returns = size_t(reader.get(1)), requests = size_t(reader.get(bytes[4] >= 5 ? 2 : 1));
	if (work > 1 || locals || returns > 9 || requests > (bytes[4] >= 5 ? kNativeEventCapacity : 64)) {
		error = "narrative payload stack/request capacity";
		return false;
	}
	for (size_t i = 0; i < work; ++i) {
		NarrativeWork item;
		item.cursor = reader.location();
		item.action = uint8_t(reader.get(1));
		item.saved = uint32_t(reader.get(4));
		next.work.push_back(item);
	}
	for (size_t i = 0; i < returns; ++i)
		next.returns.push_back(reader.location());
	for (size_t i = 0; i < requests; ++i) {
		RuntimeRequest request;
		request.kind = RequestKind(reader.get(1));
		request.owner = reader.location();
		request.first = uint16_t(reader.get(2));
		request.second = uint16_t(reader.get(2));
		request.token.id = reader.get(8);
		request.token.generation = uint32_t(reader.get(4));
		request.queue = uint16_t(reader.get(2));
		size_t operands = size_t(reader.get(1));
		if (operands > 3) {
			error = "narrative payload operand capacity";
			return false;
		}
		for (size_t j = 0; j < operands; ++j)
			request.operands.push_back(uint16_t(reader.get(2)));
		if (request.kind == kRequestGameSave) {
			if (bytes[4] < 4) {
				error = "original save capture requires narrative version4";
				return false;
			}
			auto &c = request.gameSave;
			c.known = true;
			unsigned known = unsigned(reader.get(1));
			if (known > 1)
				reader.good = false;
			c.progressionKnown = known != 0;
			c.entry = uint16_t(reader.get(2));
			c.progression = uint16_t(reader.get(2));
			unsigned count = unsigned(reader.get(1));
			if (count > 3) {
				error = "original save capture history extent";
				return false;
			}
			for (unsigned j = 0; j < count; ++j)
				c.history.push_back(uint16_t(reader.get(2)));
			for (unsigned j = 0; j < 352; ++j)
				c.packed.push_back(uint8_t(reader.get(1)));
		}
		next.requests.push_back(request);
	}
	if (!reader.good || reader.cursor != bytes.size()) {
		error = "narrative payload truncated/trailing bytes";
		return false;
	}
	if (!validateNarrativeSnapshot(next, error))
		return false;
	state = next;
	return true;
}
bool NarrativeRuntime::snapshot(const std::string &disc, NarrativeSnapshot &state, std::string &error) const {
	NarrativeSnapshot next;
	next.disc = disc;
	next.packed = _packed;
	if (!_control.snapshot(next.control, error))
		return false;
	for (const Scenario &scenario : _scenarios)
		next.scenarioStamps.push_back(narrativeScenarioStamp(scenario));
	next.cursor = _cursor;
	next.entry = _entry;
	next.pending = _hasPending ? _pending : Cursor();
	next.status = _status;
	next.hasPending = _hasPending;
	next.menuSelectionResetPending = _menuSelectionResetPending;
	next.progressionKnown = _progressionKnown;
	next.progressionSection = _progressionSection;
	next.lastPresentation = _lastPresentation;
	next.bookmarkKnown = _bookmarkKnown;
	next.bookmarkedPresentation = _bookmarkedPresentation;
	next.randomOwnerAttached = _random != nullptr || _randomRebindRequired;
	for (const Work &work : _work)
		next.work.push_back(NarrativeWork(work.cursor, work.action, work.saved));
	next.locals = _locals;
	next.returns = _returns;
	EventSnapshot events = _events.snapshot();
	for (const RuntimeRequest &request : _requests)
		for (const SemanticEvent &event : events.pending)
			if (request.token == event.token)
				next.requests.push_back(request);
	if (events.pending.size() != next.requests.size()) {
		error = "narrative snapshot has an external unbound scheduler owner";
		return false;
	}
	if (!validateNarrativeSnapshot(next, error))
		return false;
	state = next;
	return true;
}
bool NarrativeRuntime::restore(const NarrativeSnapshot &state, const std::string &disc, const EventSnapshot &savedEvents, std::vector<EventRebind> &rebind, std::string &error) {
	rebind.clear();
	if (!validateNarrativeSnapshot(state, error) || !validateEventSnapshot(savedEvents, error))
		return false;
	if (state.disc != disc || !discValid(disc) || state.scenarioStamps.size() != _scenarios.size()) {
		error = "narrative restore disc/source identity mismatch";
		return false;
	}
	for (size_t i = 0; i < _scenarios.size(); ++i)
		if (state.scenarioStamps[i] != narrativeScenarioStamp(_scenarios[i])) {
			error = "narrative restore scenario structure changed";
			return false;
		}
	if (state.status != kRuntimeIdle && (!node(state.cursor) || !node(state.entry) || (state.hasPending && !node(state.pending)))) {
		error = "narrative restore cursor is not a decoded node";
		return false;
	}
	for (Cursor cursor : state.returns)
		if (!node(cursor)) {
			error = "narrative restore return cursor is not a decoded node";
			return false;
		}
	const Scenario *current = scenario(state.entry.resource);
	for (uint16_t reference : state.control.available)
		if (!choiceReference(*current, reference)) {
			error = "narrative restore available command identity absent from current source";
			return false;
		}
	// Selected paths can survive a resource handoff, and original history stores
	// only cursor words, without resource IDs. Validate their actual retained
	// domains across the loaded catalog rather than guessing a historical owner.
	for (uint16_t reference : state.control.selected) {
		bool found = false;
		for (const Scenario &source : _scenarios)
			if (choiceReference(source, reference)) {
				found = true;
				break;
			}
		if (!found) {
			error = "narrative restore selected command identity absent from source catalog";
			return false;
		}
	}
	for (uint16_t cursor : state.control.history) {
		bool found = false;
		for (const Scenario &source : _scenarios)
			if (source.at(cursor)) {
				found = true;
				break;
			}
		if (!found) {
			error = "narrative restore historical cursor absent from source catalog";
			return false;
		}
	}
	if ((state.status == kRuntimeWaiting ? savedEvents.pending.empty() : !savedEvents.pending.empty()) || savedEvents.pending.size() != state.requests.size()) {
		error = "narrative restore scheduler wait boundary mismatch";
		return false;
	}
	for (const RuntimeRequest &request : state.requests) {
		const Scenario *source = scenario(request.owner.resource);
		if (!source || !sourceRequest(request, *source)) {
			error = "narrative restore request does not match decoded source operands";
			return false;
		}
		unsigned matches = 0;
		for (const SemanticEvent &event : savedEvents.pending)
			if (request.token == event.token && request.owner == event.owner && eventKind(request.kind) == event.kind)
				++matches;
		if (matches != 1) {
			error = "narrative restore request has no matching scheduler event";
			return false;
		}
	}
	EventScheduler stagedEvents = _events;
	std::vector<EventRebind> bindings;
	if (!stagedEvents.restore(savedEvents, bindings, error))
		return false;
	ControlState control;
	if (!control.restore(state.control, error))
		return false;
	std::vector<RuntimeRequest> requests = state.requests;
	for (RuntimeRequest &request : requests) {
		bool found = false;
		for (const EventRebind &binding : bindings)
			if (request.token == binding.previous) {
				request.token = binding.current;
				found = true;
				break;
			}
		if (!found) {
			error = "narrative restore request token rebind missing";
			return false;
		}
	}
	std::vector<Work> work;
	for (const NarrativeWork &item : state.work)
		work.push_back(Work(item.cursor, item.action, item.saved));
	_events = stagedEvents;
	_control = control;
	_packed = state.packed;
	_work.swap(work);
	_locals = state.locals;
	_returns = state.returns;
	_requests.swap(requests);
	_cursor = state.cursor;
	_entry = state.entry;
	_pending = state.pending;
	_hasPending = state.hasPending;
	_menuSelectionResetPending = state.menuSelectionResetPending;
	_status = state.status;
	_progressionKnown = state.progressionKnown;
	_progressionSection = state.progressionSection;
	_lastPresentation = state.lastPresentation;
	_bookmarkKnown = state.bookmarkKnown;
	_bookmarkedPresentation = state.bookmarkedPresentation;
	_random = nullptr;
	_queries = nullptr;
	_randomRebindRequired = state.randomOwnerAttached;
	_diagnostic.clear();
	rebind.swap(bindings);
	_trace.record(_cursor, "narrative_restored", _events.generation());
	return true;
}
} // namespace Snatcher
