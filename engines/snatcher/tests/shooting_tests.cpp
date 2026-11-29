/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../shooting.h"
#include "../runtime.h"
#include <cstdio>
#include <fstream>
#include <iterator>
namespace {
int checks = 0, failures = 0;
void check(bool ok, const char *s) {
	++checks;
	if (!ok) {
		++failures;
		std::fprintf(stderr, "FAIL shooting: %s\n", s);
	}
}
} // namespace

namespace {
struct EncounterRandom : Snatcher::NarrativeRandomSource {
	std::vector<uint16_t> draws;
	unsigned calls = 0;
	bool available = true;
	bool next(uint16_t &value, std::string &error) override {
		if (!available) {
			error = "fixture random owner unavailable";
			return false;
		}
		value = calls < draws.size() ? draws[calls] : 0;
		++calls;
		return true;
	}
};
std::vector<uint8_t> encounterSource() {
	std::vector<uint8_t> bytes(0x6000, 0);
	for (unsigned i = 0; i < 15; ++i) {
		bytes[0x4b50 + i] = (i == 0 || i == 11) ? 1 : 2;
		bytes[0x4b60 + i] = 7;
		bytes[0x4b70 + i] = 4;
		bytes[0x4b80 + i] = 5;
		bytes[0x4b90 + i] = 7;
		bytes[0x4ba0 + i] = 9;
		bytes[0x4bb0 + i] = 3;
		bytes[0x4bc0 + i] = 4;
		bytes[0x4b40 + i] = uint8_t(20 + i);
	}
	for (unsigned i = 0; i < 32; ++i)
		bytes[0x4c10 + i] = uint8_t(i % 9);
	for (unsigned i = 0; i < 9; ++i) {
		bytes[0x589a + i] = uint8_t(i % 3 + 1);
		bytes[0x58e2 + i] = uint8_t(i % 3 + 1);
	}
	return bytes;
}
Snatcher::ShootingEncounterState encounterState(unsigned mode = 1) {
	Snatcher::ShootingEncounterState s;
	s.initialized = true;
	s.mode = uint8_t(mode);
	s.phase = 2;
	s.timing = 4;
	for (unsigned i = 0; i < 9; ++i) {
		auto &t = s.targets[i];
		t.markersKnown = true;
		t.active = true;
		for (unsigned n = 0; n < 8; ++n)
			t.markers[n] = uint8_t(n * 2 + 1);
		t.markers[0] = 2;
	}
	return s;
}
void encounterTests() {
	using namespace Snatcher;
	std::string error;
	ShootingEncounterData data;
	auto bytes = encounterSource();
	check(readShootingEncounterData(bytes.data(), bytes.size(), data, error) && data.loaded && data.rules.size() == 15, "complete native encounter table ownership");
	ShootingEncounterData unavailable;
	ShootingEncounterState state = encounterState(), old = state;
	check(!initializeShootingEncounter(unavailable, 0, false, 0, state, error) && state.mode == old.mode, "unavailable rules cannot initialize encounter");
	for (unsigned mode = 0; mode < 15; ++mode) {
		state = encounterState();
		state.modeFourteenLatch = 9;
		data.profiles[mode].policy = uint8_t(mode & 1);
		check(initializeShootingEncounter(data, mode, true, 0, state, error) && state.mode == mode && state.alternateInput && state.phase == ((mode == 0 || mode == 11) ? 1 : 2) && state.timing == 4 && state.spawnDelay == 7 && state.modeFourteenLatch == 9, "source post-presentation initialization source controls");
		for (unsigned i = 0; i < 9; ++i)
			check(state.targets[i].record == 2 && state.targets[i].remaining == 0 && !state.targets[i].phaseAndType && state.targets[i].active == (!(mode & 1) || i != 0), "nine target initialization preserves exact first-slot-only active reset");
		check(initializeShootingEncounter(data, mode, false, 77, state, error) && state.timing == 77, "nonzero inherited adjustment survives initialization");
		data.profiles[mode].policy = 0;
	}
	for (unsigned phase = 0; phase < 8; ++phase) {
		state = encounterState();
		auto &t = state.targets[0];
		t.phaseAndType = uint8_t(0x30 | phase);
		t.record = t.markers[phase];
		t.timer = 0;
		EncounterRandom randomSource;
		const unsigned expectedPhase[] = {0, 2, 3, 4, 5, 0, 7, 0};
		check(tickShootingTargets(data, randomSource, state, error) && (state.targets[0].phaseAndType & 15) == expectedPhase[phase], "all eight source target phases progress from actual sequence markers");
		check(randomSource.calls == (phase ? 1u : 0u) && state.activeTargets == (phase ? 1u : 0u), "target random chronology and pre-update active count");
		if (phase == 6)
			check(state.targets[0].record == 13, "source hit transition enters marker6 before marker7 completion");
		if (phase == 5)
			check(state.damage == 1 && state.targets[0].record == 11, "expired high-type target increments source outcome counter");
	}
	for (unsigned timer : {0u, 1u, 0x7fffu, 0x8000u, 0xffffu}) {
		state = encounterState();
		state.targets[0].phaseAndType = 2;
		state.targets[0].record = state.targets[0].markers[2];
		state.targets[0].timer = uint16_t(timer);
		EncounterRandom randomSource;
		const bool advance = timer == 0 || timer == 0xffff;
		check(tickShootingTargets(data, randomSource, state, error) && (state.targets[0].phaseAndType & 15) == (advance ? 3u : 2u) && randomSource.calls == unsigned(advance), "target delay uses signed wrapping decrement rather than wall-time completion");
	}
	state = encounterState();
	state.targets[0].phaseAndType = 2;
	state.targets[0].record = 4;
	EncounterRandom noAnimation;
	check(tickShootingTargets(data, noAnimation, state, error) && state.targets[0].phaseAndType == 2 && state.targets[0].timer == 0 && !noAnimation.calls, "target phase waits for actual animation record marker");
	state = encounterState();
	state.targets[0].phaseAndType = 2;
	state.targets[0].record = state.targets[0].markers[2];
	state.typeSetHits = 6;
	data.profiles[1].policy = 1;
	EncounterRandom forced;
	forced.draws = {1, 2};
	check(tickShootingTargets(data, forced, state, error) && state.targets[0].phaseAndType == 5 && state.targets[0].record == 11 && state.targets[0].timer == 8 && forced.calls == 2, "policy retirement preserves both normal and forced-transition draws");
	state = encounterState();
	state.targets[0].phaseAndType = 3;
	state.targets[0].record = state.targets[0].markers[3];
	state.inputGate = 1;
	state.firePhase = 4;
	EncounterRandom attack;
	check(tickShootingTargets(data, attack, state, error) && state.attackPhase == 1 && state.attackCell == 0, "attack request checks independent input gate, not fire-animation phase");
	state = encounterState();
	state.targets[0].phaseAndType = 0x23;
	state.targets[0].record = state.targets[0].markers[3];
	check(tickShootingTargets(data, attack, state, error) && !state.attackPhase, "special target type cannot produce ordinary attack request");
	data.profiles[1].policy = 0;
	state = encounterState();
	state.targets[0].markersKnown = false;
	old = state;
	EncounterRandom missing;
	check(!tickShootingTargets(data, missing, state, error) && !missing.calls && state.targets[0].phaseAndType == old.targets[0].phaseAndType, "unowned animation markers cannot invent target cadence");
	std::vector<ShootingTemplateState> templates(6);
	for (auto &definition : templates) {
		definition.known = true;
		definition.remaining = 17;
		for (unsigned n = 0; n < 8; ++n)
			definition.markers[n] = uint8_t(n * 2 + 1);
		definition.markers[0] = 2;
	}
	ShootingEncounterEffects effects;
	state = encounterState();
	state.spawnDelay = 0;
	EncounterRandom delay;
	delay.draws = {4, 2};
	check(tickShootingSpawner(data, templates, delay, state, effects, error) && state.spawnPhase == 1 && state.spawnDelay == 28 && delay.calls == 2, "spawner source delay consumes two distribution draws");
	state = encounterState();
	EncounterRandom shortDelay;
	shortDelay.draws = {4, 8};
	check(tickShootingSpawner(data, templates, shortDelay, state, effects, error) && state.spawnDelay == 5, "source second-draw fast retry threshold");
	for (unsigned why = 0; why < 3; ++why) {
		state = encounterState();
		if (why == 0)
			state.typeSetHits = 5;
		if (why == 1)
			state.spawned = 9;
		if (why == 2)
			state.activeTargets = 3;
		EncounterRandom stopped;
		check(tickShootingSpawner(data, templates, stopped, state, effects, error) && !state.spawnPhase && !stopped.calls, "source hit/spawn/active boundaries defer spawning without RNG draws");
	}
	state = encounterState();
	state.activeTargets = 4;
	EncounterRandom over;
	check(tickShootingSpawner(data, templates, over, state, effects, error) && state.spawnPhase == 1 && over.calls == 2, "source simultaneous limit is equality, not invented greater-than clamp");
	state = encounterState();
	state.spawnPhase = 1;
	state.targets[0].phaseAndType = 255;
	EncounterRandom occupied;
	check(tickShootingSpawner(data, templates, occupied, state, effects, error) && state.spawnPhase == 1 && !state.spawned && occupied.calls == 1, "occupied cell retry consumes one draw per source update");
	state = encounterState();
	state.spawnPhase = 1;
	EncounterRandom selection;
	selection.draws = {1};
	check(tickShootingSpawner(data, templates, selection, state, effects, error) && state.spawnPhase == 2 && state.spawned == 1 && state.selectedCell == 1 && state.targets[1].phaseAndType == 0x10 && effects.templates.empty(), "ordinary spawn selects free native cell without fabricated template");
	check(tickShootingSpawner(data, templates, selection, state, effects, error) && !state.spawnPhase && state.targets[1].phaseAndType == 0x11 && state.targets[1].record == 2 && state.targets[1].active, "subsequent update activates actual source marker");
	for (unsigned mode : {0u, 2u, 4u, 11u}) {
		state = encounterState(mode);
		state.spawnPhase = 1;
		state.variant = 2;
		state.targets[0].record = 77;
		EncounterRandom chosen;
		chosen.draws = {0, 2};
		check(tickShootingSpawner(data, templates, chosen, state, effects, error) && effects.templates.size() == 1 && state.targets[0].remaining == 17 && state.targets[0].markersKnown, "mode-selected source template copied through typed ownership");
		check(state.targets[0].record == ((mode == 0 || mode == 11) ? 2 : 77), "only source modes0/11 explicitly reset copied-template record");
		if (mode == 2)
			check(state.targets[0].phaseAndType == 0x70 && state.variant == 0 && effects.templates[0].index == 3, "source two-bit mode variant toggles with chosen cell row");
	}
	state = encounterState(10);
	state.spawnPhase = 1;
	EncounterRandom special;
	special.draws = {1};
	check(tickShootingSpawner(data, templates, special, state, effects, error) && state.specialTargets == 1 && !state.spawned && state.targets[1].phaseAndType == 0x20, "source special target has separate budget accounting");
	state = encounterState(4);
	state.spawnPhase = 1;
	templates[0].known = false;
	old = state;
	EncounterRandom noTemplate;
	check(!tickShootingSpawner(data, templates, noTemplate, state, effects, error) && state.spawnPhase == old.spawnPhase && !state.spawned && effects.templates.empty(), "unknown template cannot fabricate target appearance");
	templates[0].known = true;
	state = encounterState();
	state.typeSetHits = 5;
	state.spawned = 9;
	ShootingOutcome outcome;
	check(evaluateShootingOutcome(data, state, outcome, error) && outcome == kShootingOutcomeReady, "outcome readiness follows source goals and actual quiescent actors");
	state.targets[3].phaseAndType = 7;
	check(evaluateShootingOutcome(data, state, outcome, error) && outcome == kShootingOutcomePending, "active target animation blocks source completion");
	data.profiles[1].policy = 1;
	state.damage = 6;
	check(evaluateShootingOutcome(data, state, outcome, error) && outcome == kShootingOutcomeFailure, "source failure threshold takes precedence over active actors");
	data.profiles[1].policy = 0;
	state = encounterState();
	state.typeSetHits = 5;
	state.spawned = 9;
	state.attackPhase = 1;
	check(evaluateShootingOutcome(data, state, outcome, error) && outcome == kShootingOutcomePending, "pending attack owner blocks ordinary completion");
	data.rules[1].simultaneous = 1;
	check(evaluateShootingOutcome(data, state, outcome, error) && outcome == kShootingOutcomeReady, "source single-simultaneous context bypasses separate attack wait");
	state = encounterState(0);
	state.phase = 1;
	unsigned updates = 0, setup = 0, retire = 0;
	std::vector<uint8_t> sounds;
	while (state.phase == 1 && updates < 200) {
		check(tickShootingCountdown(state, effects, error), "source countdown update");
		setup += effects.countdownActorsSetup;
		retire += effects.countdownActorsRetire;
		sounds.insert(sounds.end(), effects.musicCommands.begin(), effects.musicCommands.end());
		++updates;
	}
	check(updates == 131 && setup == 1 && retire == 1 && sounds == std::vector<uint8_t>({0x11, 0x11, 0x12}) && !state.firePhase && state.phase == 2, "source countdown actual actor setup plus128ticks and three FM requests");
	check(!tickShootingCountdown(state, effects, error), "finished countdown cannot emit duplicate terminal request");
	ShootingCounterSettlement settlement;
	ShootingCounterEffects counterEffects;
	bool counterComplete;
	uint16_t firstCounter = 2, secondCounter = 2;
	check(startShootingCounterSettlement(0, settlement, error) && !startShootingCounterSettlement(0, settlement, error), "counter settlement exact owner start");
	check(tickShootingCounterSettlement(false, firstCounter, secondCounter, settlement, counterEffects, counterComplete, error) && firstCounter == 2 && secondCounter == 2 && !counterComplete && !counterEffects.writeRecords, "odd source counter preserves real counter actors");
	check(tickShootingCounterSettlement(true, firstCounter, secondCounter, settlement, counterEffects, counterComplete, error) && firstCounter == 1 && secondCounter == 1 && counterEffects.writeRecords && !counterComplete, "paired real counter records decrement together");
	check(tickShootingCounterSettlement(true, firstCounter, secondCounter, settlement, counterEffects, counterComplete, error) && firstCounter == 0 && settlement.phase == 0 && !counterComplete, "counter zero is observed by later source phase");
	check(tickShootingCounterSettlement(true, firstCounter, secondCounter, settlement, counterEffects, counterComplete, error) && settlement.phase == 1 && !counterComplete, "zero actual record advances cleanup phase");
	check(tickShootingCounterSettlement(true, firstCounter, secondCounter, settlement, counterEffects, counterComplete, error) && settlement.phase == 2 && firstCounter == 0xffff && secondCounter == 0xffff && counterEffects.hideCounterActors && counterEffects.clearCountdownRecords && !counterComplete, "source hides counter actors and clears independent countdown records");
	check(tickShootingCounterSettlement(true, firstCounter, secondCounter, settlement, counterEffects, counterComplete, error) && counterComplete && !settlement.active && !tickShootingCounterSettlement(true, firstCounter, secondCounter, settlement, counterEffects, counterComplete, error), "counter terminal delivery exactly once");
	state = encounterState(14);
	state.modeFourteenLatch = 1;
	bool cleanup = false;
	for (unsigned i = 1; i <= 256; ++i) {
		check(tickShootingTimedMode(state, effects, cleanup, error) && cleanup == (i == 256) && effects.forcedActorPosition && effects.forcedActor == 22 && effects.forcedX == 112 && effects.forcedY == 56, "source timed mode requests real actor position and only original256-update cleanup");
	}
	check(state.phase == 3 && !tickShootingTimedMode(state, effects, cleanup, error), "timed terminal cleanup cannot be delivered twice");
}

Snatcher::ShootingCoordinatorInput coordinatorInput() {
	using namespace Snatcher;
	ShootingCoordinatorInput input;
	input.profileReady = true;
	input.scrollX = 19;
	input.scrollY = -7;
	input.actors.resize(64);
	for (unsigned i = 0; i < 64; ++i) {
		auto &a = input.actors[i];
		a.owned = a.markersKnown = a.phaseKnown = true;
		a.record = 2;
		a.remaining = 0;
		for (unsigned n = 0; n < 8; ++n)
			a.markers[n] = uint8_t(n * 2 + 2);
		a.markers[0] = 2;
	}
	return input;
}
void applyCoordinatorEffects(const Snatcher::ShootingCoordinatorEffects &out, Snatcher::ShootingCoordinatorInput &input) {
	using namespace Snatcher;
	for (const auto &t : out.templates) {
		auto &to = input.actors[32 + t.cell];
		const auto &from = input.actors[26 + t.index];
		to.markersKnown = from.markersKnown;
		to.remaining = from.remaining;
		for (unsigned i = 0; i < 8; ++i)
			to.markers[i] = from.markers[i];
	}
	for (const auto &m : out.actors) {
		auto &a = input.actors[m.actor];
		if (m.fields & ShootingActorMutation::kActive)
			a.active = m.active;
		if (m.fields & ShootingActorMutation::kFlags)
			a.flags = m.flags;
		if (m.fields & ShootingActorMutation::kRecord)
			a.record = m.record;
		if (m.fields & ShootingActorMutation::kRemaining)
			a.remaining = m.remaining;
		if (m.fields & ShootingActorMutation::kX)
			a.x = m.x;
		if (m.fields & ShootingActorMutation::kY)
			a.y = m.y;
	}
}
void clearedTargetTests() {
	using namespace Snatcher;
	std::string error;
	auto bytes = encounterSource();
	ShootingEncounterData data;
	check(readShootingEncounterData(bytes.data(), bytes.size(), data, error), "clear-alias rules fixture");
	ShootingAimLayout aim = {{32, 112, 192}, {24, 56, 88}};
	ShootingFireLayout layout;
	for (unsigned i = 0; i < 9; ++i) {
		layout.x[i] = uint16_t(10 + i);
		layout.y[i] = uint16_t(30 + i);
	}
	for (unsigned mode = 0; mode < 15; ++mode) {
		if (mode == 14)
			continue;
		data.rules[mode].hitGoal = 1;
		data.rules[mode].spawnLimit = 1;
		data.rules[mode].simultaneous = 1;
		auto input = coordinatorInput();
		ShootingCoordinatorState state;
		check(startShootingCoordinator(data, mode, false, 0, state, error), "all ordinary families establish clear observation owner");
		state.encounter = encounterState(mode);
		state.encounter.typeSetHits = state.encounter.spawned = 1;
		state.encounter.spawnDelay = 1000;
		for (unsigned i = 0; i < 9; ++i) {
			state.encounter.targets[i].phaseAndType = 255;
			input.actors[32 + i].phaseKnown = true;
			input.actors[32 + i].phase = 255;
			input.actors[32 + i].active = false;
		}
		state.encounter.targets[4].phaseAndType = 0x17;
		auto &cleared = input.actors[36];
		cleared.owned = cleared.active = cleared.markersKnown = false;
		cleared.phaseKnown = cleared.cleared = true;
		cleared.phase = 0;
		cleared.record = cleared.remaining = 0;
		const auto before = state;
		EncounterRandom random;
		ShootingCoordinatorEffects out;
		check(tickShootingCoordinator(data, aim, layout, input, random, state, out, error) && state.encounter.targets[4].cleared && !state.encounter.targets[4].phaseAndType && state.encounter.phase == 3 && !random.calls, "actual full-clear phase alias retires target before shared outcome across all14 ordinary modes");
		bool wroteCleared = false;
		for (const auto &action : out.actors)
			if (action.actor == 36)
				wroteCleared = true;
		check(!wroteCleared && !state.encounter.targets[4].markersKnown, "known-cleared target never gains invented markers or active mutation");
		state = before;
		cleared.cleared = false;
		check(!tickShootingCoordinator(data, aim, layout, input, random, state, out, error) && state.encounter.phase == 2 && state.encounter.targets[4].phaseAndType == 0x17, "unknown unowned target cannot masquerade as actual full clear");
		cleared.cleared = true;
		cleared.phase = 7;
		check(!tickShootingCoordinator(data, aim, layout, input, random, state, out, error), "nonzero source phase contradicts full-clear provenance");
		cleared.phase = 0;
		cleared.active = true;
		check(!tickShootingCoordinator(data, aim, layout, input, random, state, out, error), "active unknown target cannot use clear exemption");
		cleared.active = false;
		cleared.phaseKnown = false;
		check(!tickShootingCoordinator(data, aim, layout, input, random, state, out, error), "unknown actual phase cannot clear target state");
		cleared = coordinatorInput().actors[36];
		cleared.phaseKnown = false;
		check(!tickShootingCoordinator(data, aim, layout, input, random, state, out, error), "owned marker program cannot silently fall back to cached target phase");
	}
	ShootingEncounterState state = encounterState();
	state.targets[0] = ShootingTargetState();
	state.targets[0].cleared = true;
	EncounterRandom random;
	check(tickShootingTargets(data, random, state, error) && !state.activeTargets && !random.calls, "known clear counts no active target without reading a fabricated header");
	state.targets[0].phaseAndType = 1;
	check(!tickShootingTargets(data, random, state, error), "pure target owner rejects inconsistent cleared phase");
	state = encounterState(1);
	state.spawnPhase = 1;
	state.targets[0] = ShootingTargetState();
	state.targets[0].cleared = true;
	std::vector<ShootingTemplateState> templates(6);
	ShootingEncounterEffects effects;
	check(!tickShootingSpawner(data, templates, random, state, effects, error) && state.spawnPhase == 1 && !state.spawned, "ordinary spawn cannot revive a cleared slot without real template ownership");
	for (unsigned mode : {0u, 2u, 4u, 11u}) {
		state = encounterState(mode);
		state.spawnPhase = 1;
		state.targets[0] = ShootingTargetState();
		state.targets[0].cleared = true;
		EncounterRandom pick;
		check(!tickShootingSpawner(data, templates, pick, state, effects, error), "copy-template family still rejects missing source template");
		for (auto &definition : templates) {
			definition.known = true;
			definition.markers[0] = 2;
			definition.remaining = 7;
		}
		EncounterRandom valid;
		check(tickShootingSpawner(data, templates, valid, state, effects, error) && !state.targets[0].cleared && state.targets[0].markersKnown && effects.templates.size() == 1, "only selected actual template establishes new marker owner after clear");
		for (auto &definition : templates)
			definition.known = false;
	}
}
void coordinatorTests() {
	using namespace Snatcher;
	std::string error;
	auto bytes = encounterSource();
	ShootingEncounterData data;
	check(readShootingEncounterData(bytes.data(), bytes.size(), data, error), "coordinator original data format fixture");
	for (unsigned i = 0; i < 15; ++i) {
		data.rules[i].aimSound = uint8_t(40 + i);
		data.profiles[i].fireSound = uint8_t(60 + i);
		data.profiles[i].hitTypeSetSound = uint8_t(80 + i);
	}
	for (unsigned i = 0; i < 6; ++i)
		data.healthDestinations[i] = int16_t(100 + i);
	ShootingAimLayout aim = {{32, 112, 192}, {24, 56, 88}};
	ShootingFireLayout layout;
	for (unsigned i = 0; i < 9; ++i) {
		layout.x[i] = uint16_t(10 + i);
		layout.y[i] = uint16_t(30 + i);
	}
	EncounterRandom rng;
	ShootingCoordinatorState state;
	ShootingCoordinatorEffects out;
	auto input = coordinatorInput();
	auto tick = [&]() {for(unsigned i=0;i<9;++i)input.actors[32+i].phase=state.encounter.targets[i].phaseAndType;bool ok=tickShootingCoordinator(data,aim,layout,input,rng,state,out,error);if(ok)applyCoordinatorEffects(out,input);return ok; };
	// SUB12130 branches past BOTH common grid uploads for mode5. Hospital
	// supplies its own plane-A map; copying common names over it hides targets.
	for (unsigned mode : {0u, 1u, 5u, 11u}) {
		ShootingCoordinatorState probe;
		ShootingCoordinatorEffects effects;
		auto owners = coordinatorInput();
		owners.profileReady = true;
		EncounterRandom random;
		check(startShootingCoordinator(data, mode, false, 0, probe, error), "prelude map-owner fixture");
		for (unsigned visit = 0; visit < 3; ++visit)
			check(tickShootingCoordinator(data, aim, layout, owners, random, probe, effects, error), "source prelude visits until graphics dispatch");
		bool patterns = false, names = false, health = false;
		for (const auto &r : effects.resources) {
			patterns = patterns || (r.kind == ShootingResourceAction::kGraphics && r.dataOffset == 0x11ed8 - 0xd400);
			names = names || (r.kind == ShootingResourceAction::kGraphics && r.dataOffset == 0x11ef4 - 0xd400);
			health = health || (r.kind == ShootingResourceAction::kGraphics && r.dataOffset == 0x11ee6 - 0xd400);
		}
		check(patterns == (mode == 1) && names == (mode == 1) && health == (mode == 1 || mode == 5), "mode5 preserves hospital map and patterns while keeping health upload; countdown modes skip common overlays");
	}
	check(startShootingCoordinator(data, 1, false, 0, state, error) && !startShootingCoordinator(data, 1, false, 0, state, error), "coordinator owns exactly one encounter request");
	check(tick() && state.subphase == 1 && out.resources.size() == 2 && out.resources[0].kind == ShootingResourceAction::kProbeInput && out.resources[1].dataOffset == 0x11e7e - 0xd400, "prelude requests native input profile and source palette data");
	input.profileReady = false;
	for (unsigned i = 0; i < 5; ++i)
		check(tick() && state.subphase == 1 && !state.encounter.initialized, "unready actual input profile cannot be bypassed by elapsed time");
	input.profileReady = true;
	check(tick() && state.subphase == 2 && out.resources.size() == 4, "acknowledged profile requests source palette and three graphics jobs");
	check(tick() && state.subphase == 3 && state.capturedScrollX == 19 && state.capturedScrollY == -7, "prelude captures actual native scroll publication");
	check(tick() && state.encounter.initialized && state.encounter.phase == 2 && state.fireTarget == 255 && state.healthRemaining == 6, "original post-presentation initialization starts active common coordinator");
	state.encounter.spawnDelay = 1000;
	input.pressed = 0x40;
	check(tick() && state.encounter.inputGate == 1 && state.aimToggle == 1 && state.aimCell == 4 && input.actors[22].active && out.effects == std::vector<uint8_t>{41}, "ordinary aim toggle drives original actor and sound owners");
	input.pressed = 0;
	input.held = 9;
	check(tick() && state.aimCell == 2 && state.aimX == 192 && state.aimY == 24, "source direction combination maps original nine-cell geometry");
	input.held = 0;
	input.pressed = 0x20;
	check(tick() && state.fire.phase == 4 && state.shots == 1, "fresh ordinary fire edge accepted once");
	input.pressed = 0;
	check(tick() && state.fire.phase == 1 && !input.actors[21].active, "timing threshold retains source deferred fire launch");
	check(tick() && state.fire.phase == 2 && input.actors[21].active && input.actors[21].record == 0 && out.effects == std::vector<uint8_t>{61}, "fire launch installs source position and actual animation record");
	check(tick() && state.fire.phase == 2 && !out.completed, "actual fire record must finish; no timer substitutes");
	input.actors[21].record = 4;
	check(tick() && state.fire.phase == 3, "actual fire animation boundary enters shot resolution");
	state.encounter.targets[4].phaseAndType = 0x12;
	check(tick() && state.encounter.typeSetHits == 1 && !state.encounter.typeClearHits && state.encounter.targets[4].phaseAndType == 0x17 && state.fire.phase == 0 && !input.actors[21].active, "type-set hit updates source790A goal counter and actual target hit phase");
	// Independent explicit source-field regression:790A drives goals, not790C.
	auto goal = encounterState();
	goal.spawned = 9;
	goal.typeClearHits = 5;
	ShootingOutcome outcome;
	check(evaluateShootingOutcome(data, goal, outcome, error) && outcome == kShootingOutcomePending, "type-clear790C cannot satisfy type-set790A goal");
	goal.typeSetHits = 5;
	check(evaluateShootingOutcome(data, goal, outcome, error) && outcome == kShootingOutcomeReady, "type-set790A satisfies original hit goal");
	// Attack/damage use actual actor24 marker, then original health graphics job.
	state.encounter.targets[4].phaseAndType = 0;
	data.profiles[1].policy = 1;
	state.encounter.attackPhase = 1;
	state.encounter.attackCell = 3;
	check(tick() && state.encounter.attackPhase == 2 && input.actors[24].active && input.actors[24].x == layout.x[3] && input.actors[24].y == layout.y[3], "attack launches original template at selected target position");
	input.actors[24].record = 1;
	check(tick() && state.encounter.attackPhase == 2 && !state.encounter.damage, "attack cannot damage before actual sequence marker");
	input.actors[24].record = input.actors[24].markers[0];
	check(tick() && state.encounter.attackPhase == 3, "actual attack marker schedules impact on following update");
	check(tick() && state.encounter.damage == 1 && state.healthRemaining == 5 && state.encounter.inputGate == 57 && !input.actors[24].active && out.resources.back().kind == ShootingResourceAction::kGraphics && out.resources.back().overrideValue && out.resources.back().value == 105, "impact owns six-step health and source graphics destination");
	unsigned calls = rng.calls;
	check(tick() && state.encounter.inputGate == 55 && rng.calls == calls, "stun source non-jitter update consumes no RNG");
	check(tick() && state.encounter.inputGate == 53 && rng.calls == calls + 2 && state.encounter.cooldown >= 24, "stun source jitter consumes Y thenX and actual cooldown");
	// Grid mode's special cell damages on a miss without changing miss counter.
	state.encounter.mode = 10;
	state.encounter.attackPhase = 0;
	state.encounter.inputGate = 0;
	state.fire.phase = 3;
	state.fireTarget = 2;
	state.encounter.targets[2].phaseAndType = 0;
	state.encounter.spawnDelay = 1000;
	data.gridTypes[2] = 3;
	uint16_t misses = state.misses, damage = state.encounter.damage;
	check(tick() && state.encounter.damage == damage + 1 && state.misses == misses && out.effects == std::vector<uint8_t>{0x32}, "source grid reaction damages even ineligible target without fabricated miss or ammo rule");
	// Cheat suppresses both damage paths without skipping attack cleanup or reaction.
	input.infiniteHealth = true;
	damage = state.encounter.damage;
	const auto health = state.healthRemaining;
	state.encounter.mode = 1;
	state.encounter.attackPhase = 3;
	state.encounter.inputGate = 0;
	state.fire.phase = 0;
	check(tick() && state.encounter.damage == damage && state.healthRemaining == health && state.encounter.attackPhase == 0 && !input.actors[24].active, "infinite health preserves attack lifecycle without damage");
	for (const auto &r : out.resources)
		check(r.dataOffset != 0x12ea8 - 0xd400, "cheat emits no health damage graphics");
	state.encounter.mode = 10;
	state.encounter.inputGate = 0;
	state.fire.phase = 3;
	state.fireTarget = 2;
	state.encounter.targets[2].phaseAndType = 0;
	check(tick() && state.encounter.damage == damage && state.healthRemaining == health && out.effects == std::vector<uint8_t>{0x32}, "infinite health suppresses grid reaction damage while preserving reaction");
	for (const auto &r : out.resources)
		check(r.dataOffset != 0x12ea8 - 0xd400, "grid cheat emits no health damage graphics");
	input.infiniteHealth = false;
	state.fire.phase = 3;
	state.fireTarget = 2;
	check(tick() && state.encounter.damage == damage + 1 && state.healthRemaining == health - 1, "turning cheat off restores normal damage");
	// Cleanup waits for actual effect activity, independently of the music fade latch.
	state.encounter.mode = 1;
	state.encounter.damage = 6;
	state.encounter.inputGate = 0;
	state.encounter.attackPhase = 0;
	state.encounter.firePhase = 0;
	state.fire.phase = 0;
	check(tick() && state.encounter.phase == 3 && !out.completed, "failure enters real cleanup instead of completing story event");
	check(tick() && state.encounter.phase == 4 && out.music == std::vector<uint8_t>{255}, "failure posts original fade and palette sequence");
	input.effectBusy = true;
	for (unsigned i = 0; i < 70; ++i)
		check(tick() && state.encounter.phase == 4 && !state.subphase && !out.completed, "actual source effect activity gate is not a synthetic timeout");
	input.effectBusy = false;
	unsigned cleanup = 0;
	while (state.active && cleanup < 90) {
		check(tick(), "complete source cleanup update");
		++cleanup;
	}
	check(!state.active && state.completed && out.completed && out.failed && cleanup == 72, "source failure exits afteractivity plus64/2/2/2 original owner updates");
	check(!tick() && !out.completed, "completed request cannot deliver duplicate narrative completion");
	check(startShootingCoordinator(data, 1, false, state.encounter.timing, state, error) && !state.completed && !state.misses && !state.shots, "scenario-owned retry starts fresh native lifecycle after completed failure");
	for (unsigned i = 0; i < 5; ++i)
		check(tick(), "retry reconstructs source prelude rather than forcing active state");
	state.encounter.typeSetHits = 5;
	state.encounter.spawned = 9;
	for (auto &t : state.encounter.targets)
		t.phaseAndType = 0;
	check(tick() && state.encounter.phase == 3 && !out.completed, "specified ordinary goal requests source successful cleanup");
	check(tick() && out.resources.front().dataOffset == 0x11e92 - 0xd400, "successful outcome publishes source success palette");
	for (unsigned i = 0; state.active && i < 90; ++i)
		check(tick(), "ordinary successful cleanup owns effect activity and later source phases");
	check(state.completed && out.completed && !out.failed, "ordinary victory completes once after actual cleanup");
	// Mode14 legitimately has a source timer; empty ordinary target geometry is unused.
	state = ShootingCoordinatorState();
	input = coordinatorInput();
	data.rules[14].simultaneous = data.rules[14].alternateSimultaneous = 1;
	for (unsigned i = 32; i < 41; ++i)
		input.actors[i] = ShootingActorView();
	check(startShootingCoordinator(data, 14, false, 0, state, error), "timed encounter owns its original variant");
	for (unsigned i = 0; i < 5; ++i)
		check(tick(), "timed prelude does not invent unused ordinary target graphics");
	unsigned active = 0;
	while (state.encounter.phase == 2 && active < 300) {
		check(tick(), "source timed-mode active update");
		++active;
	}
	check(active == 256 && state.encounter.phase == 3 && !out.completed, "source timed-mode timer requests cleanup exactly256 updates");
	input.effectBusy = false;
	for (unsigned i = 0; state.active && i < 90; ++i)
		check(tick(), "timed variant completes original effect activity and cleanup owners");
	check(state.completed && out.completed && !out.failed, "timed variant returns native completion only after cleanup");
}

void absoluteAimTests() {
	using namespace Snatcher;
	std::string error;
	auto bytes = encounterSource();
	ShootingEncounterData data;
	check(readShootingEncounterData(bytes.data(), bytes.size(), data, error), "absolute aim shares original encounter data");
	ShootingAimLayout aim = {{32, 112, 192}, {24, 56, 88}};
	ShootingFireLayout layout;
	for (unsigned i = 0; i < 9; ++i) {
		layout.x[i] = uint16_t(10 + i);
		layout.y[i] = uint16_t(30 + i);
	}
	// Region selection is deferred until launch, never substituted for the mouse
	// position. Validate all pixels and both sides of every original boundary.
	bool exact = true;
	for (int y = 0; y < 256; ++y)
		for (int x = 0; x < 256; ++x) {
			unsigned region = 99, legacy = 99;
			exact = shootingHitRegionAt(int16_t(x), int16_t(y), region, error) && quantizeShootingAim(unsigned(x), unsigned(y), legacy, error) && region == legacy && exact;
		}
	check(exact, "absolute shot containment preserves every original hit-region pixel");
	unsigned untouched = 77;
	check(!shootingHitRegionAt(-1, 0, untouched, error) && untouched == 77 && !shootingHitRegionAt(0, 256, untouched, error), "invalid region lookup is transactional");
	auto input = coordinatorInput();
	EncounterRandom random;
	ShootingCoordinatorState state;
	ShootingCoordinatorEffects out;
	state.active = true;
	state.encounter = encounterState();
	state.encounter.spawnDelay = 1000;
	state.encounter.timing = 16;
	state.encounter.inputGate = 0;
	auto tick = [&]() {for(unsigned i=0;i<9;++i)input.actors[32+i].phase=state.encounter.targets[i].phaseAndType;bool ok=tickShootingCoordinator(data,aim,layout,input,random,state,out,error);if(ok)applyCoordinatorEffects(out,input);return ok; };
	input.absoluteAim = true;
	input.mouseX = 137;
	input.mouseY = 73;
	check(tick() && state.absoluteAim && state.aimX == 137 && state.aimY == 73 && input.actors[22].x == 137 && input.actors[22].y == 73 && state.encounter.inputGate == 1 && !state.shots && !state.encounter.alternateInput, "mouse movement raises original aim gate at exact unsnapped position without firing or alternate difficulty");
	unsigned draws = random.calls;
	for (unsigned i = 0; i < 3; ++i)
		check(tick() && state.aimX == 137 && state.aimY == 73 && input.actors[22].x == 137 && input.actors[22].y == 73 && !state.shots, "mouse rest persists without return to center");
	check(random.calls == draws, "mouse rest does not invent random consumption");
	input.pressed = 0x20;
	check(tick() && state.fire.phase == 4 && state.shots == 1 && !input.actors[21].active, "click only accepts original deferred fire gate");
	input.pressed = 0;
	input.mouseX = 159;
	input.mouseY = 47;
	check(tick() && state.fire.phase == 5 && !input.actors[21].active, "mouse shot preserves first original timing delay");
	input.mouseX = 160;
	input.mouseY = 48;
	check(tick() && state.fire.phase == 1 && !input.actors[21].active, "mouse shot preserves second original timing delay");
	check(tick() && state.fire.phase == 2 && state.fireTarget == 5 && state.aimCell == 4 && input.actors[21].x == 160 && input.actors[21].y == 48, "launch samples exact current absolute point without quantizing aimCell at actual firing time");
	input.mouseX = 1;
	input.mouseY = 1;
	input.actors[21].record = 3;
	check(tick() && state.fire.phase == 2 && state.fireTarget == 5 && !state.encounter.typeSetHits, "moving after launch cannot retarget or bypass real fire animation");
	state.encounter.targets[5].phaseAndType = 0x13;
	input.actors[21].record = 4;
	check(tick() && state.fire.phase == 3 && !state.encounter.typeSetHits, "actual fire marker schedules resolution on original following update");
	check(tick() && state.encounter.typeSetHits == 1 && state.fireTarget == 255 && state.fire.phase == 0 && !state.encounter.damage, "absolute shot uses unchanged source phase/type hit and cleanup");
	input.absoluteAim = false;
	input.held = 8;
	check(tick() && !state.absoluteAim && state.aimX == 192 && state.aimY == 56 && state.shots == 1, "digital direction switches to original source aim table without firing");
	input.held = 0;
	check(tick() && state.aimX == 112 && state.aimY == 56, "digital release retains original center return");
	input.absoluteAim = true;
	input.mouseX = 253;
	input.mouseY = 222;
	check(tick() && state.aimX == 253 && state.aimY == 222 && input.actors[22].x == 253 && input.actors[22].y == 222 && state.shots == 1, "switching back restores exact edge position without firing");
	input.pressed = 0x40;
	check(tick() && state.aimX == 253 && state.aimY == 222 && !state.encounter.inputGate, "explicit aim toggle never recenters absolute cursor");
	input.pressed = 0x20;
	check(tick() && state.encounter.inputGate == 1 && state.fire.phase == 4 && state.shots == 2, "mouse click raises closed gate and uses original fire edge");
	input.pressed = 0;
	auto before = state;
	unsigned beforeCalls = random.calls;
	input.mouseX = -1;
	check(!tick() && state.aimX == before.aimX && state.fire.phase == before.fire.phase && random.calls == beforeCalls && out.actors.empty(), "invalid transformed mouse point rejects without state or RNG mutation");
	input.mouseX = 253;
	input.mouseY = 224;
	check(!tick() && state.aimY == before.aimY, "point below original presentation cannot become a shot");
	input.mouseY = 222;
	state.fire = ShootingFireState();
	state.fireTarget = 255;
	state.inputLocked = true;
	state.encounter.inputGate = 0;
	input.pressed = 0x20;
	check(tick() && !state.fire.phase && state.shots == 2 && !state.encounter.inputGate, "mouse cannot bypass original source input lock");
	// Empty/ineligible source regions remain misses, without target snapping.
	state.inputLocked = false;
	state.fire.phase = 3;
	state.fireTarget = 0;
	state.encounter.targets[0].phaseAndType = 0;
	input.pressed = 0;
	uint16_t misses = state.misses;
	check(tick() && state.misses == uint16_t(misses + 1) && state.encounter.typeSetHits == 1, "empty original region remains a miss rather than snapping to another target");
	state.encounter.inputGate = 3;
	beforeCalls = random.calls;
	uint16_t shots = state.shots;
	check(tick() && state.encounter.inputGate == 1 && random.calls == beforeCalls + 2 && state.shots == shots && state.aimX == 253 && state.aimY == 222, "mouse preserves original recoil gate and two-draw jitter without losing absolute anchor");
	check(tick() && input.actors[22].x == 253 && input.actors[22].y == 222 && state.shots == shots, "after genuine recoil cursor returns to persistent mouse point rather than center");
}
} // namespace
int runShootingTests() {
	using namespace Snatcher;
	checks = failures = 0;
	RandomWords state(0, 0);
	check(drawRandom(state) == 0 && state.second == 1, "explicit zero fixture seed first draw");
	check(drawRandom(state) == 257 && state.second == 258, "explicit zero fixture second draw");
	check(drawRandom(state) == 1284 && state.second == 771, "explicit zero fixture third draw");
	RandomWords carry(0xffff, 0xffff);
	check(drawRandom(carry) == 0xfefe && carry.second == 0xff00, "byte mixing and carry fixture");
	RandomWords wordCarry(0, 0x00ff);
	check(drawRandom(wordCarry) == 0 && wordCarry.second == 0, "word carry fixture");
	const uint16_t expected[][2] = {{0xbfad, 0x78ce}, {0xb3f4, 0x46cf}, {0xbe0a, 0x15d0}, {0xadef, 0xe5d1}, {0x54a6, 0xb6d2}, {0x842f, 0x88d3}, {0x0f8b, 0x5bd4}, {0xcabb, 0x2fd5}, {0x8ac0, 0x04d6}, {0x259a, 0xdad7}, {0x724c, 0xb1d8}, {0x48d6, 0x89d9}, {0x8239, 0x62da}, {0xf876, 0x3cdb}, {0x868e, 0x17dc}, {0x0881, 0xf3dd}};
	RandomWords a(0x1234, 0xabcd);
	for (unsigned i = 0; i < 16; ++i)
		check(drawRandom(a) == expected[i][0] && a.second == expected[i][1], "independent semantic arithmetic fixture sequence");
	RandomWords repeat(0x1234, 0xabcd);
	check(drawRandom(repeat) == expected[0][0] && repeat.second == expected[0][1], "same explicit seed deterministic");
	RandomWords zeroSpan(1, 2), same(1, 2);
	check(drawRandomRange(zeroSpan, 77, 0) == 77 && zeroSpan.first == drawRandom(same) && zeroSpan.second == same.second, "zero range still consumes draw");
	RandomWords wrap(0xffff, 0), direct(0xffff, 0);
	uint16_t value = drawRandom(direct);
	check(drawRandomRange(wrap, 0xffff, 0xffff) == uint16_t(0xffff + ((uint32_t(value) * 0xffff) >> 16)), "scaled range high16 and wrapped lower");
	unsigned cell;
	std::string e;
	const unsigned xs[] = {0, 95, 96, 159, 160, 255}, ys[] = {0, 47, 48, 87, 88, 255};
	for (unsigned i = 0; i < 6; ++i)
		for (unsigned j = 0; j < 6; ++j)
			check(quantizeShootingAim(xs[i], ys[j], cell, e) && cell == i / 2 + 3 * (j / 2), "all quantization boundary pairs");
	check(!quantizeShootingAim(256, 0, cell, e) && !e.empty(), "aim outside normalized domain");
	check(!quantizeShootingAim(0, 256, cell, e), "vertical bounds");
	ShootingAimLayout layout = {{32, 112, 192}, {24, 56, 88}};
	uint16_t aimX, aimY;
	const unsigned expectedCell[] = {4, 1, 7, 4, 3, 0, 6, 3, 5, 2, 8, 5, 4, 1, 7, 4};
	for (unsigned held = 0; held < 256; ++held) {
		check(digitalShootingAim(uint8_t(held), layout, aimX, aimY, cell, e) && cell == expectedCell[held & 15], "source digital aim opposing directions cancel, upper flags ignored");
		check(aimX == layout.x[cell % 3] && aimY == layout.y[cell / 3], "digital aim coordinates come from supplied source table");
	}
	std::vector<uint8_t> sourceAim(0x4bec, 0);
	const uint16_t aimWords[] = {17, 99, 200, 21, 77, 100};
	for (unsigned i = 0; i < 6; ++i) {
		sourceAim[0x4be0 + 2 * i] = uint8_t(aimWords[i] >> 8);
		sourceAim[0x4be1 + 2 * i] = uint8_t(aimWords[i]);
	}
	check(readShootingAimLayout(sourceAim.data(), sourceAim.size(), layout, e) && layout.x[0] == 17 && layout.x[2] == 200 && layout.y[0] == 21 && layout.y[2] == 100, "aim source table loaded without distributed asset constants");
	check(!readShootingAimLayout(nullptr, sourceAim.size(), layout, e) && !readShootingAimLayout(sourceAim.data(), sourceAim.size() - 1, layout, e), "aim source extent validation");
	uint8_t table[32];
	for (unsigned i = 0; i < 32; ++i)
		table[i] = uint8_t(i % 9);
	check(targetCellFromDraw(0xffff, table, 32, cell, e) && cell == 4, "low5 distribution lookup");
	check(!targetCellFromDraw(0, table, 31, cell, e), "distribution exact extent");
	table[31] = 9;
	check(!targetCellFromDraw(0, table, 32, cell, e), "reject any invalid distribution cell");
	for (unsigned value = 0; value < 256; ++value) {
		uint8_t target = uint8_t(value);
		TargetHitClass result = markTargetHit(target);
		unsigned phase = value & 15;
		if (phase >= 2 && phase < 5)
			check(target == uint8_t((value & 0xf0) | 6) && result == (value & 0x10 ? kTargetTypeBitSet : kTargetTypeBitClear), "eligible phases preserve type and classify");
		else
			check(target == value && result == kTargetPhaseIneligible, "ineligible target preserved");
	}
	check(decreaseTimingAdjustment(0) == 0 && decreaseTimingAdjustment(1) == 1 && decreaseTimingAdjustment(2) == 0 && decreaseTimingAdjustment(0xffff) == 0xfffd, "subtract2 only at or above2");
	check(increaseTimingAdjustment(31, 0, true) == 32 && increaseTimingAdjustment(32, 0, true) == 32 && increaseTimingAdjustment(31, 11, true) == 32, "special modes cap32");
	check(increaseTimingAdjustment(47, 1, true) == 48 && increaseTimingAdjustment(48, 1, true) == 48 && increaseTimingAdjustment(32, 1, false) == 32, "input context cap48 or32");
	check(increaseTimingAdjustment(65535, 1, true) == 65535, "existing above-cap value is not invented clamp");
	check(advanceMissCounter(0) == 1 && advanceMissCounter(0xfffe) == 0xffff && advanceMissCounter(0xffff) == 0xff, "miss counter specified overflow substitute");

	for (unsigned mode = 0; mode < 15; ++mode)
		for (unsigned gates = 0; gates < 64; ++gates)
			for (unsigned alternate = 0; alternate < 2; ++alternate) {
				ShootingFireContext c;
				c.actorActive = (gates & 1) != 0;
				c.actorTarget = (gates & 2) ? 0 : 0xff;
				c.encounterPhase = (gates & 4) ? 4 : 3;
				c.aimPulse = (gates & 8) ? 0 : 1;
				c.alternateInput = alternate != 0;
				c.primaryEdges = alternate ? 0 : 0x20;
				c.alternateEdges = alternate ? 0x20 : 0;
				if (gates & 16) {
					c.primaryEdges |= 0x40;
					c.alternateEdges |= 0x40;
				}
				if (gates & 32) {
					c.primaryEdges &= ~0x20;
					c.alternateEdges &= ~0x20;
				}
				ShootingFireState f;
				f.shots = 0xffff;
				f.aimUpdateCounter = 7;
				f.modeFourteenLatch = 9;
				bool accepted = true;
				check(acceptShootingFire(mode, c, f, accepted, e) && accepted == (gates == 0), "complete accepted-fire gate combinations");
				if (!gates)
					check(f.shots == 0 && f.phase == 4 && f.aimUpdateCounter == (alternate ? 1 : 7) && f.modeFourteenLatch == (mode == 14 ? 1 : 9), "accepted fire ordered native effects and counter wrap");
				else
					check(f.shots == 0xffff && f.phase == 0 && f.aimUpdateCounter == 7 && f.modeFourteenLatch == 9, "rejected fire preserves all state");
			}
	for (unsigned mode = 0; mode < 15; ++mode)
		for (unsigned frame = 0; frame < 6; ++frame) {
			ShootingFireState f;
			f.phase = 2;
			ShootingFireCompletion result;
			check(completeShootingFire(mode, uint16_t(frame), f, result, e) && result.completed == (frame >= 4), "fire animation completion threshold");
			check(f.phase == (frame >= 4 && mode != 14 ? 3 : 2), "fire completion phase ownership");
			if (frame >= 4 && mode == 14)
				check(result.soundRequested && result.sound == 0x47 && result.nextEncounterPhase == 3 && result.typeClearHits == 1, "mode14 completion retains original encounter effects");
		}
	ShootingFireState rejected;
	rejected.phase = 1;
	ShootingFireContext context;
	bool accepted = true;
	check(!acceptShootingFire(0, context, rejected, accepted, e) && !accepted && rejected.phase == 1, "wrong fire-gate context rejects transactionally");
	std::vector<uint8_t> sub(0x4bdf, 0);
	std::vector<ShootingModeProfile> profiles;
	check(readShootingModeProfiles(&sub[0], sub.size(), profiles, e) && profiles.size() == 15, "load all mode tables from supplied source");
	check(!readShootingModeProfiles(&sub[0], sub.size() - 1, profiles, e) && profiles.empty(), "truncated tables clear output");
	sub[0x4b50] = 6;
	check(!readShootingModeProfiles(&sub[0], sub.size(), profiles, e) && profiles.empty(), "reject invalid mode phase transactionally");
	sub[0x4b50] = 1;
	readShootingModeProfiles(&sub[0], sub.size(), profiles, e);
	for (unsigned mode = 0; mode < 15; ++mode)
		for (unsigned phase = 0; phase < 256; ++phase)
			for (unsigned alternate = 0; alternate < 2; ++alternate) {
				profiles[mode].policy = uint8_t(mode & 1);
				profiles[mode].hitTypeSetSound = uint8_t(60 + mode);
				ShootingShotState shot;
				shot.targetPhaseAndType = uint8_t(phase);
				shot.timingAdjustment = 17;
				shot.typeClearHits = 0xffff;
				shot.typeSetHits = 7;
				shot.misses = 0xffff;
				ShootingShotEffects effects;
				bool ok = resolveShootingShot(mode, profiles, alternate != 0, shot, effects, e);
				if (mode == 10) {
					check(!ok && !e.empty() && shot.targetPhaseAndType == phase && shot.timingAdjustment == 17 && shot.typeClearHits == 0xffff && shot.typeSetHits == 7 && shot.misses == 0xffff && !effects.releaseFireActor, "unresolved grid mode preserves state/effects");
					continue;
				}
				unsigned nibble = phase & 15;
				bool hit = nibble >= 2 && nibble < 5;
				bool set = (phase & 16) != 0;
				unsigned timing = hit ? 15 : ((alternate || !(mode & 1)) ? 18 : 17);
				check(ok && shot.targetPhaseAndType == (hit ? ((phase & 240) | 6) : phase) && shot.timingAdjustment == timing && shot.typeClearHits == (hit && !set ? 0 : 0xffff) && shot.typeSetHits == (hit && set ? 8 : 7) && shot.misses == (hit ? 0xffff : 0xff) && effects.hitClass == (hit ? (set ? kTargetTypeBitSet : kTargetTypeBitClear) : kTargetPhaseIneligible) && effects.releaseFireActor && effects.requestModeNineRefresh == (hit && mode == 9) && effects.reactTypeSetActor == (hit && set && (mode == 0 || mode == 11)) && effects.soundRequested == (hit && (set || !(mode & 1))) && (!effects.soundRequested || effects.sound == (set ? 60 + mode : 14)), "all modes, byte phases and input contexts match shot contract");
			}
	ShootingShotState shot;
	ShootingShotEffects effects;
	check(!resolveShootingShot(15, profiles, false, shot, effects, e), "reject mode beyond catalog");
	ShootingShotState series;
	series.timingAdjustment = 32;
	for (unsigned i = 0; i < 16; ++i) {
		series.targetPhaseAndType = 0x12;
		check(resolveShootingShot(0, profiles, false, series, effects, e) && series.typeSetHits == i + 1 && series.timingAdjustment == 32 - 2 * ((i + 1) / 8), "only every eighth type-set hit decreases timing");
	}
	series.targetPhaseAndType = 0x12;
	series.typeSetHits = 0xffff;
	check(resolveShootingShot(11, profiles, false, series, effects, e) && series.typeSetHits == 0 && series.timingAdjustment == 26, "type-set count wraps with qualifying timing change");
	series.targetPhaseAndType = 0;
	series.timingAdjustment = 0xffff;
	check(resolveShootingShot(0, profiles, false, series, effects, e) && series.timingAdjustment == 0xffff, "miss preserves above-cap timing");

	ShootingFireLayout launchLayout;
	for (unsigned i = 0; i < 9; ++i) {
		launchLayout.x[i] = uint16_t(20 + i * 30);
		launchLayout.y[i] = uint16_t(40 + i * 15);
	}
	for (unsigned mode = 0; mode < 15; ++mode)
		for (unsigned phase = 0; phase < 3; ++phase)
			for (unsigned timing = 0; timing < 50; ++timing) {
				ShootingFireState f;
				f.phase = phase == 0 ? 1 : phase == 1 ? 4
													  : 5;
				ShootingFireLaunch launch;
				unsigned expectedPhase = f.phase == 1 ? 2 : f.phase == 4 && timing >= 16 ? 5
														: timing >= 4                    ? 1
																						 : 2;
				check(advanceShootingFire(mode, uint16_t(timing), 8, launchLayout, profiles, f, launch, e) && f.phase == expectedPhase && launch.launched == (expectedPhase == 2), "shared source fire launch phase and timing boundaries");
				if (launch.launched)
					check(launch.cell == (mode == 14 ? 4 : 8) && launch.x == launchLayout.x[launch.cell] && launch.y == launchLayout.y[launch.cell] && launch.soundRequested && launch.sound == profiles[mode].fireSound, "source launch owns chosen cell coordinates and mode sound");
			}
	ShootingSnapshot saved;
	saved.profileIdentity = shootingProfileIdentity(profiles);
	saved.mode = 3;
	saved.aimCell = 8;
	saved.aimX = 255;
	saved.aimY = 127;
	saved.alternateInput = true;
	saved.randomState = RandomWords(0x1234, 0xabcd);
	saved.shot.timingAdjustment = 3;
	ShootingFireContext acceptedContext;
	acceptedContext.actorTarget = 255;
	acceptedContext.aimPulse = 1;
	acceptedContext.encounterPhase = 3;
	acceptedContext.primaryEdges = 0x20;
	bool wasAccepted = false;
	check(acceptShootingFire(saved.mode, acceptedContext, saved.fire, wasAccepted, e) && wasAccepted && saved.fire.phase == 4, "continuation starts with actual accepted fire");
	NativeSaveSection shootingSection;
	check(encodeShootingState(saved, shootingSection, e) && shootingSection.id == kSaveShooting && shootingSection.bytes.size() == 35, "versioned semantic shooting section");
	ShootingSnapshot restored;
	check(decodeShootingState(shootingSection, saved.profileIdentity, restored, e), "accepted fire restore");
	ShootingFireLaunch beforeLaunch, afterLaunch;
	check(advanceShootingFire(saved.mode, saved.shot.timingAdjustment, saved.aimCell, launchLayout, profiles, saved.fire, beforeLaunch, e) && advanceShootingFire(restored.mode, restored.shot.timingAdjustment, restored.aimCell, launchLayout, profiles, restored.fire, afterLaunch, e) && beforeLaunch.launched && afterLaunch.launched && beforeLaunch.cell == afterLaunch.cell && beforeLaunch.sound == afterLaunch.sound && beforeLaunch.x == afterLaunch.x && saved.fire.phase == restored.fire.phase, "accepted snapshot resumes same source launch without replaying acceptance");
	ShootingFireCompletion beforeComplete, afterComplete;
	check(completeShootingFire(saved.mode, 4, saved.fire, beforeComplete, e) && completeShootingFire(restored.mode, 4, restored.fire, afterComplete, e) && beforeComplete.completed && afterComplete.completed && saved.fire.phase == restored.fire.phase, "restored launched actor reaches same actual frame completion");
	check(drawRandom(saved.randomState) == drawRandom(restored.randomState) && saved.randomState.second == restored.randomState.second, "restored shared RNG next draw matches");
	NativeSaveSection resumed;
	check(encodeShootingState(restored, resumed, e), "completed fragment encodes");
	ShootingSnapshot unchanged = restored;
	check(!decodeShootingState(shootingSection, saved.profileIdentity ^ 1, restored, e) && restored.fire.phase == unchanged.fire.phase && restored.randomState.first == unchanged.randomState.first, "stale profile identity rejected transactionally");
	for (unsigned at = 0; at < shootingSection.bytes.size(); ++at) {
		NativeSaveSection shortSection = shootingSection;
		shortSection.bytes.resize(at);
		check(!decodeShootingState(shortSection, saved.profileIdentity, restored, e) && restored.fire.phase == unchanged.fire.phase, "every truncated shooting fragment preserves live state");
	}
	NativeSaveSection corrupt = shootingSection;
	corrupt.bytes[6] = 9;
	check(!decodeShootingState(corrupt, saved.profileIdentity, restored, e) && restored.fire.phase == unchanged.fire.phase, "corrupt shooting aim rejected transactionally");
	corrupt = shootingSection;
	corrupt.bytes[19] = 6;
	check(!decodeShootingState(corrupt, saved.profileIdentity, restored, e) && restored.fire.phase == unchanged.fire.phase, "corrupt shooting phase rejected transactionally");
	encounterTests();
	coordinatorTests();
	clearedTargetTests();
	absoluteAimTests();
	std::printf("shooting contracts: %d checks, %d failures\n", checks, failures);
	return failures;
}

int runCoordinatorCorpus(const char *path) {
	using namespace Snatcher;
	checks = failures = 0;
	std::ifstream file(path, std::ios::binary);
	std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	ShootingEncounterData data;
	std::string error;
	if (!file || !readShootingEncounterData(bytes.data(), bytes.size(), data, error))
		return 2;
	ShootingAimLayout aim;
	ShootingFireLayout layout;
	if (!readShootingAimLayout(bytes.data(), bytes.size(), aim, error) || !readShootingFireLayout(bytes.data(), bytes.size(), layout, error))
		return 2;
	unsigned contexts = 0;
	for (unsigned mode = 0; mode < 15; ++mode)
		for (unsigned alternate = 0; alternate < 2; ++alternate) {
			ShootingCoordinatorState state;
			ShootingCoordinatorEffects out;
			auto input = coordinatorInput();
			EncounterRandom randomSource;
			auto tick = [&]() {bool ok=tickShootingCoordinator(data,aim,layout,input,randomSource,state,out,error);if(ok)applyCoordinatorEffects(out,input);return ok; };
			check(startShootingCoordinator(data, mode, alternate != 0, 0, state, error), "all original profiles initialize native coordinator");
			unsigned entry = 0;
			while (state.encounter.phase == 0 && entry < 8) {
				check(tick(), "all original profiles complete explicit synthetic input/actor-owner prelude");
				++entry;
			}
			check(state.encounter.initialized && state.encounter.phase == data.profiles[mode].initialPhase, "actual original initial-phase selector preserved");
			unsigned countdown = 0;
			while (state.encounter.phase == 1 && countdown < 200) {
				check(tick(), "actual original countdown family updates");
				++countdown;
			}
			check(state.encounter.phase == 2 && countdown == ((mode == 0 || mode == 11) ? 131u : 0u), "only original countdown families own131 source updates");
			// Synthetic terminal preconditions isolate the source outcome/cleanup contract.
			// They are never used as normal gameplay or a rendered encounter acceptance.
			state.encounter.typeSetHits = alternate ? data.rules[mode].alternateHitGoal : data.rules[mode].hitGoal;
			state.encounter.spawned = data.rules[mode].spawnLimit;
			state.encounter.spawnDelay = 0x7fff;
			state.encounter.spawnPhase = 0;
			for (auto &t : state.encounter.targets)
				t.phaseAndType = 0;
			unsigned active = 0;
			while (state.encounter.phase == 2 && active < 260) {
				check(tick(), "all profiles consume original source outcome or timed owner");
				++active;
			}
			check(state.encounter.phase == 3 && active == (mode == 14 ? 256u : 1u), "original timed branch isolated from ordinary goal readiness");
			check(tick() && state.encounter.phase == 4 && !out.completed, "all families stage original cleanup before completion");
			input.effectBusy = true;
			for (unsigned i = 0; i < 70; ++i)
				check(tick() && state.encounter.phase == 4 && !state.subphase && !out.completed, "every family waits for actual effect activity not elapsed timeout");
			input.effectBusy = false;
			unsigned cleanup = 0;
			while (state.active && cleanup < 90) {
				check(tick(), "all profiles complete source cleanup owner phases");
				++cleanup;
			}
			check(state.completed && out.completed && !out.failed && !state.encounter.timing, "all mode/input contexts deliver success once after actual cleanup");
			check(!tick() && !out.completed, "all profiles reject duplicate completion");
			std::printf("mode\t%u\t%u\t%u\t%u\t%u\t%u\n", mode, alternate, entry, countdown, active, cleanup);
			++contexts;
		}
	// Training damage counts expired targets for grading, not the policy-health fail.
	ShootingCoordinatorState grade;
	grade.active = true;
	grade.encounter = encounterState(0);
	grade.encounter.phase = 5;
	grade.encounter.damage = 7;
	grade.timer = 1;
	ShootingCoordinatorEffects out;
	auto input = coordinatorInput();
	EncounterRandom randomSource;
	check(tickShootingCoordinator(data, aim, layout, input, randomSource, grade, out, error) && out.completed && !out.failed, "training grade counter is not an invented six-health failure");
	std::printf("shooting coordinator corpus: %u contexts, %d checks, %d failures\n", contexts, checks, failures);
	return failures ? 1 : 0;
}
int runEncounterData(const char *path) {
	using namespace Snatcher;
	std::ifstream input(path, std::ios::binary);
	std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
	ShootingEncounterData data;
	std::string error;
	if (!input || !readShootingEncounterData(bytes.data(), bytes.size(), data, error)) {
		std::fprintf(stderr, "%s\n", error.c_str());
		return 2;
	}
	for (unsigned i = 0; i < 15; ++i) {
		const ShootingEncounterRule &r = data.rules[i];
		std::printf("rule\t%u\t%u\t%u\t%u\t%u\t%u\t%u\n", i, r.attackSound, r.hitGoal, r.alternateHitGoal, r.spawnLimit, r.simultaneous, r.alternateSimultaneous);
	}
	for (unsigned i = 0; i < 32; ++i)
		std::printf("distribution\t%u\t%u\n", i, data.cellDistribution[i]);
	for (unsigned i = 0; i < 9; ++i)
		std::printf("type\t%u\t%u\t%u\n", i, data.typeDistribution[i], data.gridTypes[i]);
	return 0;
}
#ifdef SNATCHER_SHOOTING_TEST_MAIN
int main(int argc, char **argv) {
	if (argc == 3 && std::string(argv[1]) == "--coordinator-corpus")
		return runCoordinatorCorpus(argv[2]);
	if (argc == 3 && std::string(argv[1]) == "--coordinator-data") {
		std::ifstream input(argv[2], std::ios::binary);
		std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
		Snatcher::ShootingEncounterData data;
		std::string error;
		if (!input || !Snatcher::readShootingEncounterData(bytes.data(), bytes.size(), data, error))
			return 2;
		for (unsigned i = 0; i < 15; ++i)
			std::printf("aim-sound\t%u\t%u\n", i, data.rules[i].aimSound);
		for (unsigned i = 0; i < 6; ++i)
			std::printf("health-destination\t%u\t%u\n", i, unsigned(uint16_t(data.healthDestinations[i])));
		return 0;
	}
	if (argc == 3 && std::string(argv[1]) == "--encounter-data")
		return runEncounterData(argv[2]);
	if (argc == 3 && std::string(argv[1]) == "--aim") {
		std::ifstream input(argv[2], std::ios::binary);
		std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
		Snatcher::ShootingAimLayout layout;
		std::string error;
		if (!input || !Snatcher::readShootingAimLayout(bytes.data(), bytes.size(), layout, error)) {
			std::fprintf(stderr, "%s\n", error.c_str());
			return 2;
		}
		for (unsigned held = 0; held < 16; ++held) {
			uint16_t x, y;
			unsigned cell;
			Snatcher::digitalShootingAim(uint8_t(held), layout, x, y, cell, error);
			std::printf("%u\t%u\t%u\t%u\n", held, x, y, cell);
		}
		return 0;
	}
	if (argc == 3 && std::string(argv[1]) == "--profiles") {
		std::ifstream input(argv[2], std::ios::binary);
		std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
		std::vector<Snatcher::ShootingModeProfile> profiles;
		std::string error;
		if (!input || !Snatcher::readShootingModeProfiles(bytes.empty() ? nullptr : &bytes[0], bytes.size(), profiles, error)) {
			std::fprintf(stderr, "%s\n", error.c_str());
			return 2;
		}
		for (size_t i = 0; i < profiles.size(); ++i) {
			const Snatcher::ShootingModeProfile &p = profiles[i];
			std::printf("%u\t%u\t%u\t%u\t%u\t%u\t%u\n", unsigned(i), p.hitTypeSetSound, p.fireSound, p.initialPhase, p.initialSpawnDelay, p.initialTiming, p.policy);
		}
		return 0;
	}
	return runShootingTests() ? 1 : 0;
}
#endif
