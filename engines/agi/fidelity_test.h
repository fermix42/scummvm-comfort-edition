/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Opt-in, bounded original-versus-compiled-CE fixture execution.
 */
#ifndef AGI_FIDELITY_TEST_H
#define AGI_FIDELITY_TEST_H

#include "agi/opcodes.h"
#include "agi/st10_movement.h"
#include "agi/sound.h"
#include "agi/sound_atari_driver.h"
#include "agi/picture.h"
#include "agi/sprite.h"
#include "agi/font.h"
#include "graphics/paletteman.h"
#include "common/random.h"
#include "common/memstream.h"

namespace Agi {

namespace {
#include "agi/fidelity_movement_programs.h"
#include "agi/fidelity_vm_programs.h"
#include "agi/fidelity_reentry_programs.h"
#include "agi/fidelity_logic_load_programs.h"

struct FixtureViewStorage {
	AgiView view;
	~FixtureViewStorage() {
		if (view.loop) {
			for (int l = 0; l < view.loopCount; ++l) {
				if (view.loop[l].cel)
					for (int c = 0; c < view.loop[l].celCount; ++c)
						delete[] view.loop[l].cel[c].rawBitmap;
				delete[] view.loop[l].cel;
			}
		}
		delete[] view.loop;
		delete[] view.description;
	}
};

// Same driver used by SoundGenAtariST; record its hardware writes locally.
struct FixtureSoundDriver : AtariSTSoundDriver {
	Common::String trace;
	void writeRegister(byte reg, byte value) override {
		const char *hex = "0123456789abcdef";
		const byte record[] = {byte(_ticks >> 24), byte(_ticks >> 16), byte(_ticks >> 8), byte(_ticks), reg, value};
		for (byte b : record) {
			trace += hex[b >> 4];
			trace += hex[b & 15];
		}
	}
};

Common::String fixturePlaneRLE(const GfxMgr &gfx, bool priority) {
	Common::String encoded;
	const char *hex = "0123456789abcdef";
	int last = -1, count = 0;
	auto append = [&]() {
		if (!count)
			return;
		for (int shift = 12; shift >= 0; shift -= 4)
			encoded += hex[(count >> shift) & 15];
		encoded += hex[(last >> 4) & 15];
		encoded += hex[last & 15];
	};
	for (int y = 0; y < SCRIPT_HEIGHT; ++y)
		for (int x = 0; x < SCRIPT_WIDTH; ++x) {
			const int value = priority ? gfx.getPriority(x, y) : gfx.getColor(x, y);
			if (value != last) {
				append();
				last = value;
				count = 0;
			}
			++count;
		}
	append();
	return encoded;
}
} // namespace

Common::JSONValue *AgiEngine::testCLIFixtures(Common::JSONValue &request) {
	using namespace Common;
	// No script evaluator, opcode selector, resource writes or live-state setter.
	// Fixed suites use local objects and temporarily backed engine state. Every
	// affected backing array, RNG, object and logical plane is restored before
	// audio resumes or a result reaches the caller. The fixed sound_alias
	// integration scenario retains stopped-driver diagnostic counters; its
	// harness uses a fresh disposable process for each case.
	if (!CETestCLI::active() || getGameType() != GType_V1 || getVersion() >= 0x2000)
		return CETestCLI::unsupported();
	if (!_words || !_sound || _sound->isPlaying())
		return CETestCLI::error("fixture_requires_silent_initialized_engine");
	JSONValue *cases = request.child("cases");
	if (!cases || !cases->isArray() || cases->countChildren() > 128)
		return CETestCLI::error("invalid_fixture_cases");
	PauseToken pause = pauseEngine();
	struct RestoreRandom {
		Common::RandomSource &source;
		AtariST10Random &stSource;
		AtariST10Random savedST;
		uint32 seed;
		RestoreRandom(Common::RandomSource &r, AtariST10Random &s) : source(r), stSource(s), savedST(s), seed(r.getSeed()) {}
		~RestoreRandom() {
			source.setSeed(seed);
			stSource = savedST;
		}
	} restoreRandom(*_rnd, _stRandom);
	struct RestoreRegistry {
		ST10ObjectRegistry &registry;
		ST10ObjectRegistry saved;
		RestoreRegistry(ST10ObjectRegistry &r) : registry(r), saved(r) {}
		~RestoreRegistry() { registry = saved; }
	} restoreRegistry(_st10Objects);
	struct RestoreBuiltinLatch {
		bool &latch;
		bool saved;
		RestoreBuiltinLatch(bool &value) : latch(value), saved(value) {}
		~RestoreBuiltinLatch() { latch = saved; }
	} restoreBuiltinLatch(_st10SoundToggleReady), restoreCancelLatch(_st10PromptCancelReady), restoreRecallLatch(_st10PromptRecallReady), restorePauseLatch(_st10PauseReady), restorePromptChangeLatch(_st10PromptChangeReady), restoreKeyboardToggleLatch(_st10KeyboardToggleReady);
	struct RestoreVariables {
		AgiGame &game;
		byte vars[MAX_VARS], flags[MAX_FLAGS];
		byte speed;
		byte &direction;
		byte savedDirection;
		byte &keyDirection;
		byte savedKeyDirection;
		int16 horizon;
		byte control;
		AgiBlock block;
		ScreenObjEntry ego;
		RestoreVariables(AgiGame &g, byte &inputDirection, byte &key) : game(g), speed(g.speedLevel), direction(inputDirection), savedDirection(inputDirection), keyDirection(key), savedKeyDirection(key), horizon(g.horizon), control(g.playerControl), block(g.block), ego(g.screenObjTable[0]) {
			memcpy(vars, game.vars, sizeof(vars));
			memcpy(flags, game.flags, sizeof(flags));
		}
		~RestoreVariables() {
			memcpy(game.vars, vars, sizeof(vars));
			memcpy(game.flags, flags, sizeof(flags));
			game.speedLevel = speed;
			direction = savedDirection;
			keyDirection = savedKeyDirection;
			game.horizon = horizon;
			game.playerControl = control;
			game.block = block;
			game.screenObjTable[0] = ego;
		}
	} restore(_game, _st10Direction, _st10KeyDirection);
	JSONArray results;
	auto fail = [&results](const char *message) -> JSONValue * {
		for (auto *value : results)
			delete value;
		return CETestCLI::error(message);
	};
	for (uint i = 0; i < cases->countChildren(); ++i) {
		JSONValue &entry = *cases->child(i);
		if (!entry.isObject())
			return fail("invalid_fixture_case");
		const String kind = CETestCLI::stringField(entry, "kind");
		const char *const kinds[] = {"move_step", "distance", "speed", "parser", "room_entry", "palette", "picture",
									 "rng_script", "rng_raw", "rng_direction", "rng_startup", "rng_wander", "rng_follow", "scalar_vm", "vm_program", "sound_alias", "sound_sequence", "resource_body", "input_drain", "logic_decode", "logic_load_program", "inventory_data", "add_to_pic", "object_preview",
									 "dormant_cycle", "object_flags", "object_readback", "resource_lifecycle", "modal_direction", "positioned_display", "text_mode", "view_clip", "cels", "motion_bounds", "said_vm", "font", "sprite_priority", "view_flags", "rng_all_states", "condition_flow", "condition_markers", "sound_driver", "sound_warm", "sprite_overlap", "sprite_sort", "text_substitution", "logic_text",
									 "inventory_conditions", "inventory_commands", "controller_condition", "position_condition", "key_system_slots", "have_key", "position_valid", "fix_position", "collision", "priority_check", "rng_motion_phase", "registry_lifecycle", "movement_frames", "movement_scheduler", "movement_persistence", "movement_reject_load", "direction_input", "relocation_search", "geometry_safety", "sprite_geometry"};
		bool known = false;
		for (const char *name : kinds)
			known = known || kind == name;
		if (!known)
			return fail("unsupported_fixture");
		if (kind == "sprite_priority") {
			if (!isKQ2AtariST10())
				return fail("fixture_requires_exact_st_edition");
			for (const char *field : {"priority", "background_priority", "solid_below"})
				if (entry.hasChild(field) && (!entry.child(field)->isIntegerNumber() ||
											  entry.child(field)->asIntegerNumber() < (String(field) == "solid_below" ? -1 : 0) ||
											  entry.child(field)->asIntegerNumber() > 15))
					return fail("invalid_sprite_priority");
			for (const char *field : {"bottom", "transparent", "ego"})
				if (entry.hasChild(field) && (!entry.child(field)->isIntegerNumber() ||
											  entry.child(field)->asIntegerNumber() < 0 || entry.child(field)->asIntegerNumber() > 1))
					return fail("invalid_sprite_switch");
		}
		for (const char *field : {"candidate_x", "candidate_y"})
			if (entry.hasChild(field) && (!entry.child(field)->isIntegerNumber() ||
										  entry.child(field)->asIntegerNumber() < -256 || entry.child(field)->asIntegerNumber() > 511))
				return fail("invalid_motion_candidate");
		if (kind.hasPrefix("rng_") && !isKQ2AtariST10())
			return fail("fixture_requires_exact_st_edition");
		if (kind.hasPrefix("rng_") && kind != "rng_all_states" && (!entry.hasChild("seed") || !entry.child("seed")->isIntegerNumber() || entry.child("seed")->asIntegerNumber() < 0 || entry.child("seed")->asIntegerNumber() > 65535))
			return fail("invalid_rng_seed");
		if ((kind == "parser" || kind == "said_vm") && CETestCLI::stringField(entry, "input").size() > (isKQ2AtariST10() ? 79U : 38U))
			return fail("fixture_input_too_long");
		// Byte fields below; seeds/candidates/priorities checked separately.
		// No arbitrary object/variable indices.
		for (const char *field : {"step", "value", "value2", "word_count", "flags", "old_step", "x", "y", "x2", "y2", "width", "width2", "height", "horizon", "ignore_horizon", "drawn", "border", "resource", "old_count", "stationary", "ego", "step_count"}) {
			if (entry.hasChild(field)) {
				JSONValue *v = entry.child(field);
				if (!v->isIntegerNumber() || v->asIntegerNumber() < 0 || v->asIntegerNumber() > 255)
					return fail("invalid_fixture_byte");
			}
		}
		if (kind == "sprite_geometry") {
			const int index = CETestCLI::intField(entry, "resource", 0);
			if (!isKQ2AtariST10() || index > 9)
				return fail("invalid_sprite_geometry");
			const int positions[][2] = {{0, 1}, {158, 167}, {159, 100}, {160, 100}, {-1, 100}, {80, 0}, {80, -1}, {80, 168}, {32767, 100}, {-32768, 100}};
			const int x = positions[index][0], y = positions[index][1];
			const int padding = 65536, planeSize = SCRIPT_WIDTH * SCRIPT_HEIGHT;
			Array<byte> visual, priority;
			visual.resize(padding * 2);
			priority.resize(padding * 2);
			memset(visual.data(), 1, visual.size());
			memset(priority.data(), 4, priority.size());
			struct RestorePlanes {
				GfxMgr &gfx;
				byte *visual, *priority;
				RestorePlanes(GfxMgr &g, byte *v, byte *p) : gfx(g),
															 visual(g.testCLISwapVisualScreen(v)), priority(g.testCLISwapPriorityScreen(p)) {}
				~RestorePlanes() {
					gfx.testCLISwapVisualScreen(visual);
					gfx.testCLISwapPriorityScreen(priority);
				}
			} planes(*_gfx, visual.data() + padding, priority.data() + padding);
			byte pixels[] = {12, 12, 12, 12};
			AgiViewCel cel = {};
			cel.width = 2;
			cel.height = 2;
			cel.clearKey = 15;
			cel.rawBitmap = pixels;
			ScreenObjEntry obj = _game.screenObjTable[0];
			obj.objectNr = 1;
			obj.xPos = x;
			obj.yPos = y;
			obj.xSize = 2;
			obj.ySize = 2;
			obj.priority = 6;
			obj.flags = fFixedPriority;
			obj.celData = &cel;
			_sprites->drawCel(&obj);
			int outside = 0, mismatches = 0, painted = 0;
			for (int n = 0; n < padding * 2; ++n) {
				const int offset = n - padding;
				const bool logical = offset >= 0 && offset < planeSize;
				const int px = logical ? offset % SCRIPT_WIDTH : -1;
				const int py = logical ? offset / SCRIPT_WIDTH : -1;
				const bool ink = logical && px >= x && px < x + 2 && py >= y - 1 && py <= y;
				if (!logical && (visual[n] != 1 || priority[n] != 4))
					++outside;
				if (logical && (visual[n] != (ink ? 12 : 1) || priority[n] != (ink ? 6 : 4)))
					++mismatches;
				if (logical && visual[n] == 12)
					++painted;
			}
			SpriteList list;
			_sprites->buildSpriteListAdd(0, &obj, list);
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["registered"] = new JSONValue(!list.empty());
			result["outside_writes"] = new JSONValue((long long)outside);
			result["pixel_mismatches"] = new JSONValue((long long)mismatches);
			result["painted"] = new JSONValue((long long)painted);
			_sprites->freeList(list);
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "geometry_safety") {
			const int index = CETestCLI::intField(entry, "resource", 0);
			const int automatic = CETestCLI::intField(entry, "value", 0);
			if (!isKQ2AtariST10() || index > 9 || automatic > 1)
				return fail("invalid_geometry_fixture");
			const int geometry[][4] = {{0, 0, 1, 1}, {80, -1, 6, 32}, {80, -31, 6, 32}, {80, -32, 6, 32}, {32767, 100, 2, 32}, {32767, 100, 49, 32}, {160, 100, 1, 32}, {158, 167, 1, 32}, {159, 167, 1, 32}, {0, 168, 1, 32}};
			const int *g = geometry[index];
			// Canary-backed allocation makes the old fixed-priority out-of-plane
			// reads deterministic and safe to observe. Logical plane is still
			// exactly160x168; padding is not valid scene data. No renderer runs.
			Array<byte> guarded;
			guarded.resize(65536 + 65536);
			memset(guarded.data(), 4, guarded.size());
			struct RestorePlane {
				GfxMgr &gfx;
				byte *previous;
				RestorePlane(GfxMgr &g, byte *plane) : gfx(g), previous(g.testCLISwapPriorityScreen(plane)) {}
				~RestorePlane() { gfx.testCLISwapPriorityScreen(previous); }
			} plane(*_gfx, guarded.data() + 65536);
			ScreenObjEntry obj;
			obj.objectNr = 1;
			obj.xPos = g[0];
			obj.yPos = g[1];
			obj.xSize = g[2];
			obj.ySize = g[3];
			obj.flags = fIgnoreHorizon | (automatic ? 0 : fFixedPriority);
			obj.priority = 4;
			_game.horizon = 36;
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["position_valid"] = new JSONValue(checkPosition(&obj));
			result["priority_valid"] = new JSONValue(checkPriority(&obj));
			result["priority"] = new JSONValue((long long)obj.priority);
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "dormant_cycle") {
			const int reverse = CETestCLI::intField(entry, "resource", -1);
			const int cel = CETestCLI::intField(entry, "value", -1);
			const int mask = CETestCLI::intField(entry, "flags", -1);
			if (!isKQ2AtariST10() || reverse < 0 || reverse > 1 || cel < 0 || cel > 2 || mask < 0 || mask > 3)
				return fail("invalid_dormant_cycle");
			struct RestoreDormant {
				AgiGame &game;
				ScreenObjEntry saved;
				byte flags;
				RestoreDormant(AgiGame &g) : game(g), saved(g.screenObjTable[28]), flags(g.dirView[62].flags) {}
				~RestoreDormant() {
					game.screenObjTable[28] = saved;
					game.dirView[62].flags = flags;
				}
			} owner(_game);
			ScreenObjEntry &object = _game.screenObjTable[28];
			const uint16 masks[] = {0, 0x50, 0x1052, 0x8000};
			object.objectNr = 28;
			object.currentViewNr = 62;
			object.viewResource = nullptr;
			object.loopData = nullptr;
			object.celData = nullptr;
			object.loopCount = 1;
			object.currentLoopNr = 0;
			object.celCount = 3;
			object.currentCelNr = cel;
			object.xPos = 40;
			object.yPos = 100;
			object.xSize = 6;
			object.ySize = 8;
			object.flags = masks[mask];
			_game.horizon = 36;
			_game.dirView[62].flags &= ~RES_LOADED;
			_game.vars[96] = 1;
			byte operands[] = {28, 96};
			_opCodes[reverse ? 0x1e : 0x1d].functionPtr(&_game, this, operands);
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["cel"] = new JSONValue((long long)object.currentCelNr);
			result["cycle"] = new JSONValue((long long)object.cycle);
			result["flags"] = new JSONValue((long long)object.flags);
			result["notification"] = new JSONValue((long long)_game.vars[96]);
			result["parameter"] = new JSONValue((long long)object.loop_flag);
			result["x"] = new JSONValue((long long)object.xPos);
			result["y"] = new JSONValue((long long)object.yPos);
			result["width"] = new JSONValue((long long)object.xSize);
			result["height"] = new JSONValue((long long)object.ySize);
			result["view_loaded"] = new JSONValue(bool(_game.dirView[62].flags & RES_LOADED));
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "object_flags") {
			const int nr = CETestCLI::intField(entry, "object", -1);
			const int value = CETestCLI::intField(entry, "value", -1);
			const int flags = CETestCLI::intField(entry, "flags", -1);
			if (!isKQ2AtariST10() || nr < 0 || nr > 127 || value < 0 || value > 255 || flags < 0 || flags > 65535)
				return fail("invalid_object_flags");
			struct RestoreFlagObject {
				ScreenObjEntry &object;
				ScreenObjEntry saved;
				RestoreFlagObject(ScreenObjEntry &o) : object(o), saved(o) {}
				~RestoreFlagObject() { object = saved; }
			} owner(_game.screenObjTable[nr]);
			JSONArray phases;
			// Fixed suite only; caller cannot select commands or upload bytecode.
			for (byte op : {0x18, 0x19, 0x24, 0x25, 0x2a, 0x2b, 0x30, 0x31, 0x33, 0x34, 0x35, 0x37, 0x49, 0x4a, 0x4c}) {
				ScreenObjEntry &object = _game.screenObjTable[nr];
				object.xPos = 42;
				object.yPos = 100;
				object.priority = 4;
				object.flags = flags;
				_game.horizon = 36;
				_game.vars[20] = value;
				_game.vars[21] = 255 - value;
				byte operands[] = {byte(nr), byte(value), byte(255 - value)};
				if (op == 0x19) {
					operands[1] = 20;
					operands[2] = 21;
				}
				if (op == 0x33)
					operands[0] = value;
				_opCodes[op].functionPtr(&_game, this, operands);
				JSONObject phase;
				phase["opcode"] = new JSONValue((long long)op);
				phase["flags"] = new JSONValue((long long)object.flags);
				phase["x"] = new JSONValue((long long)object.xPos);
				phase["y"] = new JSONValue((long long)object.yPos);
				phase["priority"] = new JSONValue((long long)object.priority);
				phase["horizon"] = new JSONValue((long long)_game.horizon);
				phases.push_back(new JSONValue(phase));
			}
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["phases"] = new JSONValue(phases);
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "object_readback") {
			const int nr = CETestCLI::intField(entry, "object", -1);
			const int value = CETestCLI::intField(entry, "value", -1);
			const int value2 = CETestCLI::intField(entry, "value2", -1);
			if (!isKQ2AtariST10() || nr < 0 || nr > 255 || value < 0 || value > 255 || value2 < 0 || value2 > 255)
				return fail("invalid_object_readback");
			struct RestoreReadback {
				ScreenObjEntry &object;
				ScreenObjEntry saved;
				RestoreReadback(ScreenObjEntry &o) : object(o), saved(o) {}
				~RestoreReadback() { object = saved; }
			} owner(_game.screenObjTable[nr]);
			ScreenObjEntry &object = _game.screenObjTable[nr];
			object.xPos = value;
			object.yPos = value2;
			object.priority = 4;
			object.flags = 0;
			_game.vars[20] = value;
			byte pos[] = {byte(nr), 30, 31}, priority[] = {byte(nr), 32}, set[] = {byte(nr), 20};
			_opCodes[0x1a].functionPtr(&_game, this, pos);
			_opCodes[0x4d].functionPtr(&_game, this, set);
			_opCodes[0x48].functionPtr(&_game, this, priority);
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			for (int n = 0; n < 3; ++n)
				result[n == 0 ? "x" : n == 1 ? "y"
											 : "priority"] = new JSONValue((long long)getVar(30 + n));
			result["fixed"] = new JSONValue(bool(object.flags & fFixedPriority));
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "resource_lifecycle") {
			const int type = CETestCLI::intField(entry, "value", -1);
			const int nr = CETestCLI::intField(entry, "resource", -1);
			if (!isKQ2AtariST10() || type < 0 || type > 1 || nr < 0 || nr > 2)
				return fail("invalid_resource_lifecycle");
			AgiDir &dir = type ? _game.dirPic[nr] : _game.dirView[nr];
			if (dir.offset == _EMPTY)
				return fail("resource_lifecycle_missing_resource");
			struct RestoreResourceLifecycle {
				AgiEngine &vm;
				int nr, type;
				AgiDir directory;
				AgiView view;
				AgiPicture picture;
				RestoreResourceLifecycle(AgiEngine &v, int n, int t) : vm(v), nr(n), type(t), directory(t ? v._game.dirPic[n] : v._game.dirView[n]), view(v._game.views[n]), picture(v._game.pictures[n]) {
					if (type) {
						v._game.pictures[n].reset();
						v._game.dirPic[n].flags &= ~RES_LOADED;
					} else {
						v._game.views[n].reset();
						v._game.dirView[n].flags &= ~RES_LOADED;
					}
				}
				~RestoreResourceLifecycle() {
					vm.unloadResource(type ? RESOURCETYPE_PICTURE : RESOURCETYPE_VIEW, nr);
					if (type) {
						vm._game.pictures[nr] = picture;
						vm._game.dirPic[nr] = directory;
					} else {
						vm._game.views[nr] = view;
						vm._game.dirView[nr] = directory;
					}
				}
			} owner(*this, nr, type);
			_game.vars[20] = nr;
			byte operand[] = {byte(type ? 20 : nr)};
			JSONArray phases;
			for (int phase = 0; phase < 4; ++phase) {
				_opCodes[phase == 2 ? (type ? 0x57 : 0x56) : (type ? 0x38 : 0x09)].functionPtr(&_game, this, operand);
				JSONObject state;
				state["loaded"] = new JSONValue(bool(dir.flags & RES_LOADED));
				state["length"] = new JSONValue((long long)dir.len);
				state["usable"] = new JSONValue(type ? _game.pictures[nr].rdata != nullptr : _game.views[nr].loop != nullptr);
				phases.push_back(new JSONValue(state));
			}
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["phases"] = new JSONValue(phases);
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "modal_direction") {
			const int index = CETestCLI::intField(entry, "resource", -1);
			const int previous = CETestCLI::intField(entry, "value", 0);
			const int input = CETestCLI::intField(entry, "value2", 7);
			if (!isKQ2AtariST10() || index < 0 || index > 7 || previous > 8 || input > 8)
				return fail("invalid_modal_direction_fixture");
			const uint16 keys[] = {AGI_KEY_UP, AGI_KEY_UP_RIGHT, AGI_KEY_RIGHT, AGI_KEY_DOWN_RIGHT,
								   AGI_KEY_DOWN, AGI_KEY_DOWN_LEFT, AGI_KEY_LEFT, AGI_KEY_UP_LEFT};
			setVar(int16(252), byte(input));
			_st10KeyDirection = previous;
			byte before[MAX_VARS];
			memcpy(before, _game.vars, sizeof(before));
			const ScreenObjEntry object = _game.screenObjTable[0];
			updateST10ModalDirection(keys[index]);
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["keyboard_history"] = new JSONValue((long long)_st10KeyDirection);
			result["input_direction"] = new JSONValue((long long)_st10Direction);
			result["variables_unchanged"] = new JSONValue(memcmp(before, _game.vars, sizeof(before)) == 0);
			const ScreenObjEntry &after = _game.screenObjTable[0];
			result["object_unchanged"] = new JSONValue(object.flags == after.flags && object.direction == after.direction &&
													   object.motionType == after.motionType && object.xPos == after.xPos && object.yPos == after.yPos);
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "direction_input") {
			const int keyIndex = CETestCLI::intField(entry, "resource", 0);
			const int latch = CETestCLI::intField(entry, "value", 0);
			const int previous = CETestCLI::intField(entry, "value2", 0);
			const int direction = CETestCLI::intField(entry, "old_count", 0);
			const int motion = CETestCLI::intField(entry, "flags", 0);
			const int control = CETestCLI::intField(entry, "ego", 0);
			if (!isKQ2AtariST10() || keyIndex > 7 || latch > 8 || previous > 8 || direction > 8 || motion > 3 || control > 1)
				return fail("invalid_direction_input_fixture");
			struct RestoreControl {
				AgiGame &game;
				byte control;
				RestoreControl(AgiGame &g) : game(g), control(g.playerControl) {}
				~RestoreControl() { game.playerControl = control; }
			} restoreControl(_game);
			_game.playerControl = control;
			_game.screenObjTable[0].direction = direction;
			_game.screenObjTable[0].motionType = static_cast<MotionType>(motion);
			_st10Direction = latch;
			_st10KeyDirection = previous;
			const uint16 keys[] = {AGI_KEY_UP, AGI_KEY_UP_RIGHT, AGI_KEY_RIGHT, AGI_KEY_DOWN_RIGHT,
								   AGI_KEY_DOWN, AGI_KEY_DOWN_LEFT, AGI_KEY_LEFT, AGI_KEY_UP_LEFT};
			handleController(keys[keyIndex]);
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["input_direction"] = new JSONValue((long long)_st10Direction);
			result["key_direction"] = new JSONValue((long long)_st10KeyDirection);
			result["ego_direction"] = new JSONValue((long long)_game.screenObjTable[0].direction);
			result["motion"] = new JSONValue((long long)_game.screenObjTable[0].motionType);
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "movement_reject_load") {
			if (!isKQ2AtariST10() || cases->countChildren() != 1 || !canLoadGameStateCurrently())
				return fail("invalid_reject_load_fixture");
			Array<byte> objects;
			objects.resize(sizeof(_game.screenObjTable));
			memcpy(objects.data(), _game.screenObjTable, objects.size());
			byte vars[MAX_VARS], flags[MAX_FLAGS];
			memcpy(vars, _game.vars, sizeof(vars));
			memcpy(flags, _game.flags, sizeof(flags));
			const AgiBlock block = _game.block;
			const byte direction = _st10Direction, keyDirection = _st10KeyDirection;
			MemoryWriteStreamDynamic before(DisposeAfterUse::YES), after(DisposeAfterUse::YES);
			_st10Objects.write(before);
			const Common::Error loaded = loadGameState(4);
			_st10Objects.write(after);
			const bool unchanged = memcmp(objects.data(), _game.screenObjTable, objects.size()) == 0 &&
								   memcmp(vars, _game.vars, sizeof(vars)) == 0 && memcmp(flags, _game.flags, sizeof(flags)) == 0 &&
								   direction == _st10Direction && keyDirection == _st10KeyDirection && block.active == _game.block.active &&
								   block.x1 == _game.block.x1 && block.y1 == _game.block.y1 && block.x2 == _game.block.x2 && block.y2 == _game.block.y2 &&
								   before.size() == after.size() && memcmp(before.getData(), after.getData(), before.size()) == 0;
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["rejected"] = new JSONValue(loaded.getCode() != Common::kNoError);
			result["unchanged"] = new JSONValue(unchanged);
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "input_drain") {
			const int sequence = CETestCLI::intField(entry, "resource", 0);
			const int enabled = CETestCLI::intField(entry, "flags", 0);
			if (!isKQ2AtariST10() || sequence < 0 || sequence > 7 || enabled > 1 ||
				cycleInnerLoopIsActive() || _keyQueueStart != _keyQueueEnd || ConfMan.getBool("tts_enabled"))
				return fail("input_drain_requires_idle_input");
			struct RestoreDrain {
				AgiEngine &vm;
				int queue[KEY_QUEUE_SIZE], start, end;
				byte key;
				bool controllers[MAX_CONTROLLERS], prompt;
				Mouse mouse;
				RestoreDrain(AgiEngine &v) : vm(v), start(v._keyQueueStart), end(v._keyQueueEnd), key(v._st10Key), prompt(v._text->promptIsEnabled()), mouse(v._mouse) {
					memcpy(queue, v._keyQueue, sizeof(queue));
					memcpy(controllers, v._game.controllerOccurred, sizeof(controllers));
				}
				~RestoreDrain() {
					memcpy(vm._keyQueue, queue, sizeof(queue));
					vm._keyQueueStart = start;
					vm._keyQueueEnd = end;
					vm._st10Key = key;
					memcpy(vm._game.controllerOccurred, controllers, sizeof(controllers));
					vm._mouse = mouse;
					if (prompt)
						vm._text->promptEnable();
					else
						vm._text->promptDisable();
				}
			} restoreDrain(*this);
			const int queues[][5] = {{0}, {AGI_KEY_UP, 0}, {AGI_KEY_UP, AGI_KEY_RIGHT, 0}, {AGI_KEY_F4, AGI_KEY_F6, 0}, {AGI_KEY_UP, AGI_KEY_F8, AGI_KEY_DOWN, 0}, {AGI_KEY_UP, AGI_KEY_UP, 0}, {AGI_KEY_F8, AGI_KEY_F8, 0}, {AGI_KEY_F4, AGI_KEY_RIGHT, AGI_KEY_F6, AGI_KEY_DOWN, 0}};
			_keyQueueStart = _keyQueueEnd = 0;
			_st10Key = 0;
			resetControllers();
			_st10Direction = CETestCLI::intField(entry, "value", 0);
			_st10KeyDirection = CETestCLI::intField(entry, "value2", 0);
			_game.playerControl = CETestCLI::intField(entry, "ego", 0);
			_game.screenObjTable[0].direction = 3;
			_game.screenObjTable[0].motionType = kMotionNormal;
			for (int key : queues[sequence])
				if (key)
					keyEnqueue(key);
			if (enabled)
				_text->promptEnable();
			else
				_text->promptDisable();
			processAGIEvents();
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["input_direction"] = new JSONValue((long long)_st10Direction);
			result["key_direction"] = new JSONValue((long long)_st10KeyDirection);
			JSONArray controllers;
			for (int slot = 0; slot < 20; ++slot)
				controllers.push_back(new JSONValue((long long)_game.controllerOccurred[slot]));
			result["controllers"] = new JSONValue(controllers);
			result["remaining"] = new JSONValue((long long)((_keyQueueEnd - _keyQueueStart + KEY_QUEUE_SIZE) % KEY_QUEUE_SIZE));
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "positioned_display") {
			const int index = CETestCLI::intField(entry, "resource", -1);
			const byte parameters[][4] = {{2, 1, 15, 2}, {20, 5, 15, 1}, {22, 14, 15, 3}, {1, 11, 15, 4}, {3, 8, 15, 17}, {5, 3, 15, 5}, {8, 3, 15, 6}, {12, 3, 15, 7}, {15, 3, 15, 8}, {17, 3, 15, 9}, {19, 3, 15, 18}, {6, 17, 15, 10}, {8, 17, 15, 11}, {9, 17, 15, 12}, {10, 17, 15, 14}, {12, 17, 15, 13}, {13, 17, 15, 14}, {15, 17, 15, 15}, {17, 17, 15, 16}, {19, 17, 15, 19}};
			if (!isKQ2AtariST10() || cases->countChildren() != 1 || index < 0 || index >= int(ARRAYSIZE(parameters)))
				return fail("invalid_positioned_display_fixture");
			TextMgr localText(this, _words, _gfx);
			struct RestoreDisplayOwner {
				AgiEngine &vm;
				TextMgr *text;
				AgiLogic *logic;
				int nr;
				bool loaded;
				bool nonBlocking;
				int16 nonBlockingCycles;
#ifdef USE_TTS
				int16 previousRow;
				String combined;
				bool voiceClock, replaceNewlines;
#endif
				AgiDir directory;
				AgiLogic title;
				Array<byte> display;
				RestoreDisplayOwner(AgiEngine &v, TextMgr &local) : vm(v), text(v._text), logic(v._game._curLogic),
																	nr(v._game.curLogicNr), loaded((v._game.dirLogic[97].flags & RES_LOADED) != 0),
																	nonBlocking(v._game.nonBlockingTextShown), nonBlockingCycles(v._game.nonBlockingTextCyclesLeft),
#ifdef USE_TTS
																	previousRow(v._previousDisplayRow), combined(v._combinedText), voiceClock(v._voiceClock), replaceNewlines(v._replaceDisplayNewlines),
#endif
																	directory(v._game.dirLogic[97]), title(v._game.logics[97]) {
					v._gfx->saveDisplay(display);
					v._text = &local;
				}
				~RestoreDisplayOwner() {
					vm._text = text;
					vm._game._curLogic = logic;
					vm._game.curLogicNr = nr;
					vm._game.nonBlockingTextShown = nonBlocking;
					vm._game.nonBlockingTextCyclesLeft = nonBlockingCycles;
#ifdef USE_TTS
					vm._previousDisplayRow = previousRow;
					vm._combinedText = combined;
					vm._voiceClock = voiceClock;
					vm._replaceDisplayNewlines = replaceNewlines;
#endif
					if (!loaded)
						vm.unloadLogic(97);
					vm._game.logics[97] = title;
					vm._game.dirLogic[97] = directory;
					text->configureScreen(text->getWindowRowMin());
					vm._gfx->restoreDisplay(display);
				}
			} owner(*this, localText);
			if (loadResource(RESOURCETYPE_LOGIC, 97) != errOK)
				return fail("positioned_display_load_failed");
			_game._curLogic = &_game.logics[97];
			_game.curLogicNr = 97;
			localText.configureScreen(0);
			localText.charPos_Set(6, 7);
			localText.charAttrib_Set(3, 0);
			_gfx->clearDisplay(0);
			byte args[4];
			memcpy(args, parameters[index], sizeof(args));
			_opCodes[0x50].functionPtr(&_game, this, args);
			Array<byte> pixels;
			_gfx->saveDisplay(pixels);
			String encoded;
			const char *hex = "0123456789abcdef";
			for (uint n = 0; n < pixels.size();) {
				const byte value = pixels[n];
				uint count = 1;
				while (n + count < pixels.size() && pixels[n + count] == value && count < 65535)
					++count;
				for (int shift = 12; shift >= 0; shift -= 4)
					encoded += hex[(count >> shift) & 15];
				encoded += hex[value >> 4];
				encoded += hex[value & 15];
				n += count;
			}
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["pixels"] = new JSONValue(encoded);
			result["width"] = new JSONValue((long long)_gfx->getDisplayScreenWidth());
			result["height"] = new JSONValue((long long)(pixels.size() / _gfx->getDisplayScreenWidth()));
			result["cursor_row"] = new JSONValue((long long)localText._textPos.row);
			result["cursor_column"] = new JSONValue((long long)localText._textPos.column);
			result["color"] = new JSONValue((long long)localText.charAttrib_GetForeground());
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "text_mode") {
			const int mode = CETestCLI::intField(entry, "resource", -1);
			if (!isKQ2AtariST10() || cases->countChildren() != 1 || mode < 0 || mode > 2)
				return fail("invalid_text_mode_fixture");
			TextMgr localText(this, _words, _gfx);
			struct RestoreTextOwner {
				AgiEngine &vm;
				TextMgr *text;
				bool graphics;
				Array<byte> planes, display;
				RestoreTextOwner(AgiEngine &v, TextMgr &local) : vm(v), text(v._text), graphics(v._game.gfxMode) {
					planes.resize(SCRIPT_WIDTH * SCRIPT_HEIGHT * 2);
					v._gfx->block_save(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT, planes.data());
					v._gfx->saveDisplay(display);
					v._text = &local;
				}
				~RestoreTextOwner() {
					vm._text = text;
					vm._game.gfxMode = graphics;
					vm._gfx->setPalette(graphics);
					text->configureScreen(text->getWindowRowMin());
					vm._gfx->block_restore(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT, planes.data());
					vm._gfx->restoreDisplay(display);
				}
			} owner(*this, localText);
			localText.configureScreen(0);
			localText.promptDisable();
			localText.charPos_Set(6, 7);
			_gfx->clear(3, 4);
			_gfx->clearDisplay(5);
			byte color[] = {byte(CETestCLI::intField(entry, "value", 14))};
			_opCodes[mode == 0 ? 0x53 : mode == 1 ? 0x54
												  : 0x55]
				.functionPtr(&_game, this, color);
			Array<byte> pixels;
			_gfx->saveDisplay(pixels);
			JSONArray rows;
			const int width = _gfx->getDisplayScreenWidth(), lineHeight = _gfx->getDisplayFontHeight();
			for (int row = 0; row < 25; ++row) {
				int counts[16] = {};
				const int start = row * lineHeight * width;
				for (int n = start; n < start + lineHeight * width; ++n)
					++counts[pixels[n] & 15];
				JSONArray histogram;
				for (int n : counts)
					histogram.push_back(new JSONValue((long long)n));
				rows.push_back(new JSONValue(histogram));
			}
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["rows"] = new JSONValue(rows);
			result["row_pixels"] = new JSONValue((long long)(lineHeight * width));
			result["cursor_row"] = new JSONValue((long long)localText._textPos.row);
			result["cursor_column"] = new JSONValue((long long)localText._textPos.column);
			result["color"] = new JSONValue((long long)localText.charAttrib_GetForeground());
			result["visual"] = new JSONValue(fixturePlaneRLE(*_gfx, false));
			result["priority"] = new JSONValue(fixturePlaneRLE(*_gfx, true));
			if (mode == 0) {
				localText.displayText("A");
				_gfx->saveDisplay(pixels);
				byte ink = 0;
				for (byte pixel : pixels)
					ink = MAX<byte>(ink, pixel);
				result["glyph_ink_color"] = new JSONValue((long long)ink);
			}
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "object_preview") {
			const int nr = CETestCLI::intField(entry, "resource", -1);
			const int preload = CETestCLI::intField(entry, "flags", 0);
			const byte allowed[] = {50, 113, 120, 121, 123, 125, 126, 128, 129, 130, 131, 132, 133, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149, 150, 152, 153, 154, 155, 157, 158, 165};
			bool found = false;
			for (byte candidate : allowed)
				found = found || nr == candidate;
			if (!isKQ2AtariST10() || cases->countChildren() != 1 || !found || preload < 0 || preload > 1)
				return fail("invalid_object_preview_fixture");
			if (_game.dirView[nr].flags & RES_LOADED)
				return fail("object_preview_requires_uncached_owner_resource");
			struct RestorePreviewOwner {
				AgiEngine &vm;
				int nr;
				AgiDir directory;
				AgiView view;
				Array<byte> planes, display;
				RestorePreviewOwner(AgiEngine &v, int resource) : vm(v), nr(resource), directory(v._game.dirView[resource]), view(v._game.views[resource]) {
					planes.resize(SCRIPT_WIDTH * SCRIPT_HEIGHT * 2);
					v._gfx->block_save(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT, planes.data());
					v._gfx->saveDisplay(display);
				}
				~RestorePreviewOwner() {
					if (vm._game.dirView[nr].flags & RES_LOADED)
						vm.unloadResource(RESOURCETYPE_VIEW, nr);
					vm._game.views[nr] = view;
					vm._game.dirView[nr] = directory;
					vm._gfx->block_restore(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT, planes.data());
					vm._gfx->restoreDisplay(display);
				}
			} owner(*this, nr);
			if (preload && loadResource(RESOURCETYPE_VIEW, nr) != errOK)
				return fail("object_preview_preload_failed");
			_gfx->clear(3, 4);
			ST10ObjectPreview preview;
			if (!_sprites->beginST10ObjectPreview(nr, preview))
				return fail("object_preview_load_failed");
			JSONObject result, object;
			result["kind"] = new JSONValue(kind);
			result["visual"] = new JSONValue(fixturePlaneRLE(*_gfx, false));
			result["priority"] = new JSONValue(fixturePlaneRLE(*_gfx, true));
			object["x"] = new JSONValue((long long)preview.x);
			object["y"] = new JSONValue((long long)preview.y);
			object["width"] = new JSONValue((long long)preview.width);
			object["height"] = new JSONValue((long long)preview.height);
			result["object"] = new JSONValue(object);
			const char *description = (const char *)_game.views[nr].description;
			const String wrapped(_text->formatST10Text(description ? description : ""));
			String textHex;
			const char *hex = "0123456789abcdef";
			for (uint at = 0; at < wrapped.size(); ++at) {
				byte ch = wrapped[at];
				textHex += hex[ch >> 4];
				textHex += hex[ch & 15];
			}
			result["text_hex"] = new JSONValue(textHex);
			_sprites->endST10ObjectPreview(preview);
			JSONObject final;
			final["visual"] = new JSONValue(fixturePlaneRLE(*_gfx, false));
			final["priority"] = new JSONValue(fixturePlaneRLE(*_gfx, true));
			result["final"] = new JSONValue(final);
			result["cache_after"] = new JSONValue((_game.dirView[nr].flags & RES_LOADED) != 0);
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "add_to_pic") {
			const int index = CETestCLI::intField(entry, "resource", -1);
			const int priority = CETestCLI::intField(entry, "value", 0);
			const int background = CETestCLI::intField(entry, "value2", 4);
			if (!isKQ2AtariST10() || cases->countChildren() != 1 || index < 0 || index > 3 ||
				(priority != 0 && priority != 14) || (background != 4 && background != 10) || CETestCLI::intField(entry, "flags", 0) > 1 || CETestCLI::intField(entry, "drawn", 0) > 1)
				return fail("invalid_add_to_pic_fixture");
			const byte views[] = {21, 0, 124, 55};
			const byte nr = views[index];
			struct RestoreStaticPicture {
				AgiEngine &vm;
				SpritesMgr *savedManager;
				SpritesMgr manager;
				ScreenObjEntry add;
				Common::Stack<ImageStackElement> stack;
				AgiDir directory;
				Array<byte> planes;
				bool loaded;
				RestoreStaticPicture(AgiEngine &v, byte resource) : vm(v), savedManager(v._sprites), manager(&v, v._gfx),
																	add(v._game.addToPicView), stack(v._imageStack), directory(v._game.dirView[resource]), loaded((directory.flags & RES_LOADED) != 0), nr(resource) {
					planes.resize(SCRIPT_WIDTH * SCRIPT_HEIGHT * 2);
					v._gfx->block_save(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT, planes.data());
					v._sprites = &manager;
					v._imageStack.clear();
				}
				byte nr;
				~RestoreStaticPicture() {
					manager.freeAllSprites();
					vm._sprites = savedManager;
					vm._game.addToPicView = add;
					vm._imageStack = stack;
					if (!loaded)
						vm.unloadResource(RESOURCETYPE_VIEW, nr);
					vm._game.dirView[nr] = directory;
					vm._gfx->block_restore(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT, planes.data());
				}
			} restoreStatic(*this, nr);
			_st10Objects.clear(); // Truly empty isolated actor prefix; outer guard restores owner.
			_gfx->clear(3, background);
			const byte right[] = {155, 153, 110, 139};
			byte parameters[] = {nr, 0, 0, byte(CETestCLI::intField(entry, "flags", 0) ? right[index] : 8), 100, byte(priority)};
			for (int call = 0; call <= CETestCLI::intField(entry, "drawn", 0); ++call)
				_opCodes[0x32].functionPtr(&_game, this, parameters);
			if (CETestCLI::intField(entry, "replay", 0)) {
				// Exercise the same reconstruction dispatcher used by native restore,
				// from recorded calls, after discarding the rendered background.
				const Common::Stack<ImageStackElement> recorded = _imageStack;
				_imageStack.clear();
				_gfx->clear(3, background);
				for (uint j = 0; j < recorded.size(); ++j) {
					const ImageStackElement &call = recorded[j];
					replayImageStackCall(call.type, call.parm1, call.parm2, call.parm3,
										 call.parm4, call.parm5, call.parm6, call.parm7);
				}
			}
			auto plane = [&](bool priorityPlane) {
				String encoded;
				const char *hex = "0123456789abcdef";
				int last = -1, count = 0;
				auto append = [&]() {
					if (!count)
						return;
					for (int shift = 12; shift >= 0; shift -= 4)
						encoded += hex[(count >> shift) & 15];
					encoded += hex[(last >> 4) & 15];
					encoded += hex[last & 15];
				};
				for (int y = 0; y < SCRIPT_HEIGHT; ++y)
					for (int x = 0; x < SCRIPT_WIDTH; ++x) {
						int value = priorityPlane ? _gfx->getPriority(x, y) : _gfx->getColor(x, y);
						if (value != last) {
							append();
							last = value;
							count = 0;
						}
						++count;
					}
				append();
				return new JSONValue(encoded);
			};
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["visual"] = plane(false);
			result["priority"] = plane(true);
			JSONObject object;
			object["x"] = new JSONValue((long long)_game.addToPicView.xPos);
			object["y"] = new JSONValue((long long)_game.addToPicView.yPos);
			object["priority"] = new JSONValue((long long)_game.addToPicView.priority);
			result["object"] = new JSONValue(object);
			result["stack_added"] = new JSONValue((long long)_imageStack.size());
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "inventory_data") {
			if (!isKQ2AtariST10())
				return fail("inventory_data_requires_exact_st");
			JSONArray objects;
			const char *hex = "0123456789abcdef";
			for (uint nr = 0; nr < _objects.size(); ++nr) {
				String name;
				for (uint at = 0; at < _objects[nr].name.size(); ++at) {
					const byte character = _objects[nr].name[at];
					name += hex[character >> 4];
					name += hex[character & 15];
				}
				JSONObject object;
				object["name"] = new JSONValue(name);
				object["location"] = new JSONValue((long long)objectGetLocation(nr));
				objects.push_back(new JSONValue(object));
			}
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["objects"] = new JSONValue(objects);
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "logic_load_program") {
			const int program = CETestCLI::intField(entry, "resource", -1);
			if (!isKQ2AtariST10() || program < 0 || program >= int(ARRAYSIZE(logicLoadPrograms)))
				return fail("invalid_logic_load_program");
			struct RestoreLoadProgram {
				AgiEngine &vm;
				AgiLogic logics[5], *current;
				AgiDir dirs[5];
				int list[256], count, global, exclusive, currentNr;
				bool savedExit;
				uint32 instructions;
				RestoreLoadProgram(AgiEngine &v) : vm(v), current(v._game._curLogic), count(v._game.max_logics),
												   global(v._game.v1GlobalLogic), exclusive(v._game.v1ExclusiveLogic), currentNr(v._game.curLogicNr),
												   savedExit(v._game.exitAllLogics), instructions(v._instructionCounter) {
					const int ids[] = {0, 1, 2, 99, 255};
					for (int n = 0; n < 5; ++n) {
						logics[n] = v._game.logics[ids[n]];
						dirs[n] = v._game.dirLogic[ids[n]];
						v._game.logics[ids[n]].reset();
						v._game.dirLogic[ids[n]].flags &= ~RES_LOADED;
					}
					for (int n = 0; n < 256; ++n)
						list[n] = v._game.logic_list[n];
				}
				~RestoreLoadProgram() {
					const int ids[] = {0, 1, 2, 99, 255};
					for (int n = 0; n < 5; ++n) {
						if (n < 4) {
							free(vm._game.logics[ids[n]].data);
							free(vm._game.logics[ids[n]].texts);
						}
						vm._game.logics[ids[n]] = logics[n];
						vm._game.dirLogic[ids[n]] = dirs[n];
					}
					for (int n = 0; n < 256; ++n)
						vm._game.logic_list[n] = list[n];
					vm._game._curLogic = current;
					vm._game.curLogicNr = currentNr;
					vm._game.max_logics = count;
					vm._game.v1GlobalLogic = global;
					vm._game.v1ExclusiveLogic = exclusive;
					vm._game.exitAllLogics = savedExit;
					vm._instructionCounter = instructions;
				}
			} restoreLoad(*this);
			Array<byte> code;
			code.resize(logicLoadPrograms[program].size);
			memcpy(code.data(), logicLoadPrograms[program].data, code.size());
			_game.max_logics = 0;
			_game.v1GlobalLogic = _game.v1ExclusiveLogic = -1;
			_game.exitAllLogics = false;
			_game.vars[13] = _game.vars[30] = 0;
			_instructionCounter = 0;
			_game.logics[255].data = code.data();
			_game.logics[255].size = code.size();
			_game.dirLogic[255].flags |= RES_LOADED;
			runLogic(255);
			auto loaded = [&](int nr) {
				String bytes;
				const char *hex = "0123456789abcdef";
				for (uint byteIndex = 0; byteIndex < _game.dirLogic[nr].len; ++byteIndex) {
					const byte value = _game.logics[nr].data[byteIndex];
					bytes += hex[value >> 4];
					bytes += hex[value & 15];
				}
				JSONObject resource;
				resource["resource"] = new JSONValue((long long)nr);
				resource["length"] = new JSONValue((long long)_game.dirLogic[nr].len);
				resource["bytes"] = new JSONValue(bytes);
				return new JSONValue(resource);
			};
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			JSONArray entries;
			for (int n = 0; n < _game.max_logics; ++n)
				entries.push_back(loaded(_game.logic_list[n]));
			result["entries"] = new JSONValue(entries);
			result["global_entry"] = _game.v1GlobalLogic < 0 ? new JSONValue() : loaded(_game.v1GlobalLogic);
			result["exclusive"] = new JSONValue((long long)_game.v1ExclusiveLogic);
			result["new_room"] = new JSONValue((long long)_game.vars[13]);
			result["sentinel"] = new JSONValue((long long)_game.vars[30]);
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "logic_decode") {
			const int nr = CETestCLI::intField(entry, "resource", -1);
			if (!isKQ2AtariST10() || nr < 0 || nr > 255 || _game.dirLogic[nr].offset == _EMPTY)
				return fail("invalid_logic_decode_fixture");
			struct RestoreDecodedLogic {
				AgiEngine &vm;
				int nr;
				AgiLogic logic;
				AgiDir directory;
				RestoreDecodedLogic(AgiEngine &v, int resource) : vm(v), nr(resource), logic(v._game.logics[resource]), directory(v._game.dirLogic[resource]) {
					v._game.logics[nr].reset();
					v._game.dirLogic[nr].flags &= ~RES_LOADED;
				}
				~RestoreDecodedLogic() {
					free(vm._game.logics[nr].data);
					free(vm._game.logics[nr].texts);
					vm._game.logics[nr] = logic;
					vm._game.dirLogic[nr] = directory;
				}
			} restoreDecoded(*this, nr);
			JSONArray phases;
			bool unloadCleared = false;
			for (int phase = 0; phase < 3; ++phase) {
				if (phase == 1)
					_game.logics[nr].cIP = _game.logics[nr].size;
				if (phase == 2) {
					unloadResource(RESOURCETYPE_LOGIC, nr);
					unloadCleared = !(_game.dirLogic[nr].flags & RES_LOADED) && !_game.logics[nr].data &&
									!_game.logics[nr].texts && !_game.logics[nr].numTexts;
				}
				if (loadResource(RESOURCETYPE_LOGIC, nr) != errOK)
					return fail("logic_decode_load_failed");
				const AgiLogic &logic = _game.logics[nr];
				String bytes;
				const char *hex = "0123456789abcdef";
				for (uint byteIndex = 0; byteIndex < _game.dirLogic[nr].len; ++byteIndex) {
					bytes += hex[logic.data[byteIndex] >> 4];
					bytes += hex[logic.data[byteIndex] & 15];
				}
				JSONObject decoded;
				decoded["bytes"] = new JSONValue(bytes);
				decoded["length"] = new JSONValue((long long)_game.dirLogic[nr].len);
				decoded["bytecode_length"] = new JSONValue((long long)(logic.size - 2));
				decoded["message_count"] = new JSONValue((long long)logic.numTexts);
				decoded["ip"] = new JSONValue((long long)logic.cIP);
				phases.push_back(new JSONValue(decoded));
			}
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["phases"] = new JSONValue(phases);
			result["unload_cleared"] = new JSONValue(unloadCleared);
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "resource_body") {
			const int type = CETestCLI::intField(entry, "value", -1);
			const int nr = CETestCLI::intField(entry, "resource", -1);
			if (!isKQ2AtariST10() || type < 0 || type > 3 || nr < 0 || nr > 255)
				return fail("invalid_resource_body_fixture");
			AgiDir *tables[] = {_game.dirLogic, _game.dirPic, _game.dirView, _game.dirSound};
			AgiDir directory = tables[type][nr];
			if (directory.offset == _EMPTY)
				return fail("missing_resource_body");
			// Local directory copy: production image loader without changing cache
			// ownership, decoded resources or live directory length/flags.
			byte *data = _loader->loadVolumeResource(&directory);
			if (!data)
				return fail("resource_body_load_failed");
			String bytes;
			const char *hex = "0123456789abcdef";
			for (uint byteIndex = 0; byteIndex < directory.len; ++byteIndex) {
				bytes += hex[data[byteIndex] >> 4];
				bytes += hex[data[byteIndex] & 15];
			}
			free(data);
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["length"] = new JSONValue((long long)directory.len);
			result["bytes"] = new JSONValue(bytes);
			result["volume"] = new JSONValue((long long)directory.volume);
			result["offset"] = new JSONValue((long long)directory.offset);
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "sound_sequence") {
			const int index = CETestCLI::intField(entry, "resource", 0);
			if (!isKQ2AtariST10() || index < 0 || index > 2 || cases->countChildren() != 1 || !canSaveGameStateCurrently())
				return fail("invalid_sound_sequence_fixture");
			struct RestoreSequence {
				AgiEngine *vm;
				bool loaded[2];
				RestoreSequence(AgiEngine *v) : vm(v) {
					for (int i = 0; i < 2; ++i) {
						loaded[i] = (v->_game.dirSound[i].flags & RES_LOADED) != 0;
						v->loadResource(RESOURCETYPE_SOUND, i);
					}
				}
				~RestoreSequence() {
					vm->_sound->stopSound();
					for (int i = 0; i < 2; ++i)
						if (!loaded[i])
							vm->unloadResource(RESOURCETYPE_SOUND, i);
				}
			} resources(this);
			setVar(20, 7);
			setVar(21, 9);
			auto flags = [&]() {
				JSONArray values;
				for (int variable : {20, 21})
					values.push_back(new JSONValue((long long)getVar(variable)));
				return new JSONValue(values);
			};
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			_sound->startSound(0, 20);
			result["started"] = flags();
			if (index == 0)
				_sound->stopSound();
			else
				_sound->startSound(1, index == 1 ? 21 : 20);
			result["changed"] = flags();
			if (index != 0)
				_sound->soundIsFinished();
			result["finished"] = flags();
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "sound_alias") {
			const int index = CETestCLI::intField(entry, "resource", 0);
			if (!isKQ2AtariST10() || index < 0 || index > 2 || cases->countChildren() != 1 || !canSaveGameStateCurrently())
				return fail("invalid_sound_alias_fixture");
			// YM2149 permits one output instance. Exercise the current silent
			// manager and finish it before returning; gameplay globals/resources
			// are restored, audio diagnostic history is intentionally retained.
			struct FinishSound {
				SoundMgr *sound;
				FinishSound(SoundMgr *s) : sound(s) {}
				~FinishSound() { sound->stopSound(); }
			} finish(_sound);
			struct RestoreSoundResource {
				AgiEngine *vm;
				bool loaded;
				RestoreSoundResource(AgiEngine *v) : vm(v), loaded((v->_game.dirSound[0].flags & RES_LOADED) != 0) { v->loadResource(RESOURCETYPE_SOUND, 0); }
				~RestoreSoundResource() {
					if (!loaded)
						vm->unloadResource(RESOURCETYPE_SOUND, 0);
				}
			} resource(this);
			setVar(250, 2);
			setVar(252, 7);
			setVar(254, 2);
			auto aliases = [&]() {
				JSONArray values;
				for (int variable : {250, 252, 254})
					values.push_back(new JSONValue((long long)getVar(variable)));
				return new JSONValue(values);
			};
			_sound->startSound(0, 250 + index * 2);
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["started"] = aliases();
			if (saveGameState(3, "Pending sound alias snapshot", false).getCode() != Common::kNoError)
				return fail("sound_alias_save_failed");
			result["pending_after_save"] = aliases();
			_sound->soundIsFinished(); // Explicit driver-completion boundary.
			result["finished"] = aliases();
			results.push_back(new JSONValue(result));
			continue;
		}
		if (kind == "movement_persistence") {
			if (!isKQ2AtariST10() || cases->countChildren() != 1 || !canSaveGameStateCurrently())
				return fail("persistence_fixture_requires_saveable_exact_st");
			struct RestoreBlock {
				AgiGame &game;
				AgiBlock saved;
				RestoreBlock(AgiGame &g) : game(g), saved(g.block) {}
				~RestoreBlock() { game.block = saved; }
			} restoreBlock(_game);
			// Fixed values independently restored by original54dc/4fb4. This
			// writes only normal manual slot3 through the production guard.
			_st10Direction = 7;
			_st10KeyDirection = 3;
			_game.block.active = true;
			_game.block.x1 = 31;
			_game.block.y1 = 99;
			_game.block.x2 = 103;
			_game.block.y2 = 110;
			ST10MovementState source;
			source.direction = 7;
			source.keyDirection = 3;
			source.active = true;
			source.x1 = 31;
			source.y1 = 99;
			source.x2 = 103;
			source.y2 = 110;
			MemoryWriteStreamDynamic bytes(DisposeAfterUse::YES);
			if (!source.write(bytes))
				return fail("movement_write_failed");
			uint rejected = 0;
			for (uint offset = 0; offset < ST10MovementState::kSerializedSize; ++offset) {
				Array<byte> damaged;
				damaged.resize(bytes.size());
				memcpy(damaged.data(), bytes.getData(), bytes.size());
				if (offset >= 6 && offset != 14)
					continue; // Every signed coordinate is valid.
				damaged[offset] = offset < 4 ? 0 : 255;
				MemoryReadStream input(damaged.data(), damaged.size());
				ST10MovementState pending = source;
				if (pending.read(input) || pending.direction != 7 || pending.keyDirection != 3 || pending.x1 != 31)
					return fail("movement_corruption_accepted");
				++rejected;
			}
			for (uint length = 0; length < bytes.size(); ++length) {
				MemoryReadStream input(bytes.getData(), length);
				ST10MovementState pending = source;
				if (pending.read(input) || pending.direction != 7 || pending.keyDirection != 3 || pending.x1 != 31)
					return fail("movement_truncation_accepted");
				++rejected;
			}
			MemoryReadStream input(bytes.getData(), bytes.size());
			ST10MovementState pending;
			if (!pending.read(input) || pending.direction != 7 || pending.keyDirection != 3 || !pending.active || pending.x1 != 31 || pending.y1 != 99 || pending.x2 != 103 || pending.y2 != 110)
				return fail("movement_roundtrip_failed");
			const Common::Error saved = saveGameState(3, "Original-derived movement persistence", false);
			if (saved.getCode() != Common::kNoError)
				return fail("movement_save_failed");
			JSONObject result;
			result["kind"] = new JSONValue(kind);
			result["corruptions_rejected"] = new JSONValue((long long)rejected);
			result["slot"] = new JSONValue(3LL);
			results.push_back(new JSONValue(result));
			continue;
		}
		AgiGame fixture;
		fixture._vm = this;
		fixture.playerControl = true;
		memset(_game.vars, 0, sizeof(_game.vars));
		memset(_game.flags, 0, sizeof(_game.flags));
		JSONObject result;
		result["kind"] = new JSONValue(kind);
		if (kind == "movement_frames" || kind == "movement_scheduler") {
			const int sequence = CETestCLI::intField(entry, "resource", 0);
			const int motion = CETestCLI::intField(entry, "value", 0);
			const int cycling = CETestCLI::intField(entry, "value2", 0);
			const int count = CETestCLI::intField(entry, "old_count", 1);
			const int close = CETestCLI::intField(entry, "flags", 0);
			const int frameCount = CETestCLI::intField(entry, "step_count", 8);
			const int step = CETestCLI::intField(entry, "step", 1);
			const int program = kind == "movement_scheduler" ? CETestCLI::intField(entry, "word_count", 0) : -1;
			const int retainedBlockY2 = CETestCLI::intField(entry, "stationary", 0);
			const int activeEgo = CETestCLI::intField(entry, "ego", 0);
			const int scene = CETestCLI::intField(entry, "scene", 0);
			const int dispatch = CETestCLI::intField(entry, "dispatch", 0);
			const int shape = CETestCLI::intField(entry, "shape", 0);
			const int notification = CETestCLI::intField(entry, "notification", 0);
			const int reentry = CETestCLI::intField(entry, "reentry", 0);
			if (reentry < 0 || reentry > 3 || (entry.hasChild("reentry") && !entry.child("reentry")->isIntegerNumber()) ||
				(reentry && (program < 0 || scene || dispatch || shape || notification ||
							 (CETestCLI::intField(entry, "old_step", 0) != 0 && CETestCLI::intField(entry, "old_step", 0) != 2 && CETestCLI::intField(entry, "old_step", 0) != 5) || CETestCLI::intField(entry, "border", 0) > 1)))
				return fail("invalid_reentry_context");
			if (notification < 0 || notification > 3 || (entry.hasChild("notification") && !entry.child("notification")->isIntegerNumber()))
				return fail("invalid_notification_alias");
			if (shape < 0 || shape > 1 || (entry.hasChild("shape") && !entry.child("shape")->isIntegerNumber()))
				return fail("invalid_movement_shape");
			if (dispatch < 0 || dispatch > 5 || (entry.hasChild("dispatch") && !entry.child("dispatch")->isIntegerNumber()))
				return fail("invalid_movement_dispatch");
			if (scene < 0 || scene > 8 || (entry.hasChild("scene") && !entry.child("scene")->isIntegerNumber()))
				return fail("invalid_movement_scene");
			if (!isKQ2AtariST10() || cases->countChildren() > 8 || sequence > 3 || motion > 3 || cycling > 3 ||
				(count != 1 && count != 2) || close > 1 || (frameCount != 8 && frameCount != 64 && !(reentry && frameCount == 1)) ||
				(step != 0 && step != 1 && step != 4 && step != 255) || (retainedBlockY2 != 0 && retainedBlockY2 != 110) || activeEgo > 1 || program >= int(ARRAYSIZE(movementPrograms)) || !entry.hasChild("seed") ||
				!entry.child("seed")->isIntegerNumber() || entry.child("seed")->asIntegerNumber() < 0 ||
				entry.child("seed")->asIntegerNumber() > 65535) {
				delete result["kind"];
				return fail("invalid_fixed_movement_frames");
			}
			FixtureViewStorage viewStorage;
			struct RestoreFrames {
				AgiGame &game;
				GfxMgr &gfx;
				SpritesMgr *&manager;
				SpritesMgr *savedManager;
				SpritesMgr fixtureManager;
				AgiView savedView;
				AgiDir savedDir;
				AgiBlock block;
				byte control;
				bool graphics, savedExit, savedTest;
				int maxLogics, globalLogic, exclusiveLogic, logicNr;
				AgiLogic savedLogic, savedLogic2, savedLogic3, *curLogic;
				AgiDir savedLogicDir, savedLogicDir2, savedLogicDir3;
				Array<byte> objects, planes, logicList, controllers;
				ScreenObjEntry savedAdd;
				Common::Stack<ImageStackElement> &imageStack;
				Common::Stack<ImageStackElement> savedImageStack;
				RestoreFrames(AgiEngine *vm, AgiGame &g, GfxMgr &graphics, SpritesMgr *&sprites) : game(g), gfx(graphics), manager(sprites), savedManager(sprites), fixtureManager(vm, &graphics),
																								   savedView(g.views[254]), savedDir(g.dirView[254]), block(g.block), control(g.playerControl), graphics(g.gfxMode), savedExit(g.exitAllLogics), savedTest(g.testResult),
																								   maxLogics(g.max_logics), globalLogic(g.v1GlobalLogic), exclusiveLogic(g.v1ExclusiveLogic), logicNr(g.curLogicNr),
																								   savedLogic(g.logics[255]), savedLogic2(g.logics[254]), savedLogic3(g.logics[253]), curLogic(g._curLogic),
																								   savedLogicDir(g.dirLogic[255]), savedLogicDir2(g.dirLogic[254]), savedLogicDir3(g.dirLogic[253]), savedAdd(g.addToPicView), imageStack(vm->_imageStack), savedImageStack(vm->_imageStack) {
					objects.resize(sizeof(g.screenObjTable));
					memcpy(objects.data(), g.screenObjTable, objects.size());
					planes.resize(SCRIPT_WIDTH * SCRIPT_HEIGHT * 2);
					gfx.block_save(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT, planes.data());
					logicList.resize(sizeof(g.logic_list));
					memcpy(logicList.data(), g.logic_list, logicList.size());
					controllers.resize(sizeof(g.controllerOccurred));
					memcpy(controllers.data(), g.controllerOccurred, controllers.size());
					manager = &fixtureManager;
				}
				~RestoreFrames() {
					fixtureManager.freeAllSprites();
					manager = savedManager;
					game.addToPicView = savedAdd;
					imageStack = savedImageStack;
					game.views[254] = savedView;
					game.dirView[254] = savedDir;
					game.block = block;
					game.playerControl = control;
					game.gfxMode = graphics;
					game.exitAllLogics = savedExit;
					game.testResult = savedTest;
					game.max_logics = maxLogics;
					game.v1GlobalLogic = globalLogic;
					game.v1ExclusiveLogic = exclusiveLogic;
					game.curLogicNr = logicNr;
					game._curLogic = curLogic;
					game.logics[255] = savedLogic;
					game.dirLogic[255] = savedLogicDir;
					game.logics[254] = savedLogic2;
					game.dirLogic[254] = savedLogicDir2;
					game.logics[253] = savedLogic3;
					game.dirLogic[253] = savedLogicDir3;
					memcpy(game.logic_list, logicList.data(), logicList.size());
					memcpy(game.controllerOccurred, controllers.data(), controllers.size());
					memcpy(game.screenObjTable, objects.data(), objects.size());
					gfx.block_restore(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT, planes.data());
				}
			} frameOwner(this, _game, *_gfx, _sprites);
			Array<byte> data;
			data.resize(13);
			memset(data.data(), 0, 13);
			data[0] = data[1] = 1;
			data[2] = 4;
			for (int loop = 0; loop < 4; ++loop) {
				const uint at = data.size();
				data[5 + loop * 2] = at & 255;
				data[6 + loop * 2] = at >> 8;
				data.resize(at + 7);
				memset(data.data() + at, 0, 7);
				data[at] = 3;
				for (int cel = 0; cel < 3; ++cel) {
					const uint start = data.size();
					const uint offset = start - at;
					data[at + 1 + cel * 2] = offset & 255;
					data[at + 2 + cel * 2] = offset >> 8;
					const byte widths[] = {1, 6, 49}, heights[] = {1, 32, 75};
					const byte width = shape ? widths[cel] : 2, height = shape ? heights[cel] : 2;
					data.push_back(width);
					data.push_back(height);
					data.push_back(0);
					for (int row = 0; row < height; ++row) {
						int remaining = width;
						while (remaining) {
							const int chunk = MIN(15, remaining);
							data.push_back(byte(((5 + loop + cel) << 4) | chunk));
							remaining -= chunk;
						}
						data.push_back(0);
					}
				}
			}
			decodeViewInto(data.data(), data.size(), 254, viewStorage.view);
			_game.views[254] = viewStorage.view;
			_game.dirView[254].flags |= RES_LOADED;
			memset(_game.screenObjTable, 0, sizeof(_game.screenObjTable));
			for (int n = 0; n < SCREENOBJECTS_MAX; ++n)
				_game.screenObjTable[n].objectNr = n;
			_st10Objects.clear();
			const int sequences[][5] = {{0, 1, 2, -1, -1}, {0, 2, 1, -1, -1}, {0, 1, 2, 1, -1}, {0, 2, 1, 2, -1}};
			for (int n : sequences[sequence]) {
				if (n < 0)
					break;
				_st10Objects.append(n);
			}
			for (int n = 0; n < 3; ++n) {
				ScreenObjEntry &obj = _game.screenObjTable[n];
				const int completion = notification ? 248 + notification * 2 : 40 + n;
				obj.xPos = n == 0 ? 80 : n == 1 ? 30
									 : close    ? 34
												: 100;
				obj.yPos = 100;
				setView(&obj, 254);
				obj.xPos_prev = obj.xPos;
				obj.yPos_prev = 100;
				obj.xSize_prev = obj.xSize;
				obj.ySize_prev = obj.ySize;
				obj.stepSize = step;
				obj.stepTime = obj.stepTimeCount = obj.cycleTime = 1;
				obj.cycleTimeCount = count;
				obj.direction = n == 1 ? 3 : 7;
				obj.motionType = n ? static_cast<MotionType>(motion) : kMotionNormal;
				obj.cycle = cycling < 2 ? kCycleNormal : CycleType(cycling - 1);
				obj.priority = 4;
				obj.flags = n || activeEgo ? fDrawn | fUpdate | fAnimated | fFixedPriority | (cycling ? fCycling : 0) : 0;
				obj.wander_count = obj.loop_flag = notification ? completion : 3;
				obj.follow_stepSize = 2;
				obj.follow_flag = completion;
				obj.follow_count = 255;
				obj.move_x = obj.xPos + 4;
				obj.move_y = 100;
				obj.move_stepSize = 1;
				obj.move_flag = completion;
				if (motion == 2)
					obj.loop_flag = 2;
				if (motion == 3)
					obj.loop_flag = obj.move_x;
				if (scene == 1)
					obj.flags |= fOnLand;
				if (scene == 2)
					obj.flags |= fOnWater;
				if (scene == 5 || scene == 6)
					obj.flags |= fIgnoreBlocks;
				if (scene == 7)
					obj.flags &= ~fFixedPriority;
				if (scene == 8)
					obj.priority = 15;
			}
			_game.block = AgiBlock();
			_game.block.y2 = retainedBlockY2;
			_gfx->clear(0, scene == 2 ? 3 : 4);
			if (scene) {
				const byte controls[] = {4, 3, 4, 2, 1, 1, 0, 2, 0};
				for (int y = 98; y <= 102; ++y)
					for (int x : {32, 33, 78, 79})
						_gfx->putPixel(x, y, GFX_SCREEN_MASK_PRIORITY, 0, controls[scene]);
			}
			_sprites->buildRegularSpriteList();
			_sprites->drawRegularSpriteList();
			_stRandom.setState(CETestCLI::intField(entry, "seed", 0));
			if (program >= 0) {
				_game.logics[255].reset();
				_game.logics[255].data = const_cast<byte *>(movementPrograms[program].data);
				_game.logics[255].size = movementPrograms[program].size;
				_game.logics[255].sIP = 0;
				_game.dirLogic[255].flags |= RES_LOADED;
				_game.max_logics = 1;
				_game.logic_list[0] = 255;
				_game.v1GlobalLogic = _game.v1ExclusiveLogic = -1;
				if (dispatch) {
					auto setupLogic = [&](int resource, int inputProgram, bool skipCounter) {
						const int skip = skipCounter ? 2 : 0;
						_game.logics[resource].reset();
						_game.logics[resource].data = const_cast<byte *>(movementPrograms[inputProgram].data) + skip;
						_game.logics[resource].size = movementPrograms[inputProgram].size - skip;
						_game.dirLogic[resource].flags |= RES_LOADED;
					};
					if (dispatch != 5) {
						setupLogic(254, dispatch == 1 ? 1 : 5, dispatch != 3);
						_game.max_logics = 2;
						_game.logic_list[1] = 254;
					}
					if (dispatch != 1) {
						setupLogic(253, dispatch == 5 ? 5 : 2, true);
						_game.v1GlobalLogic = 253;
					}
					if (dispatch == 3 || dispatch == 4)
						_game.v1ExclusiveLogic = dispatch == 3 ? 1 : 0;
				}
				_game.playerControl = true;
				_st10Direction = 7;
				_game.vars[12] = 7;
				_game.gfxMode = true;
				if (reentry) {
					_game.logics[255].data = const_cast<byte *>(reentryPrograms[reentry - 1].data);
					_game.logics[255].size = reentryPrograms[reentry - 1].size;
					for (int resource : {253, 254}) {
						_game.logics[resource].reset();
						_game.logics[resource].data = const_cast<byte *>(reentryCallee);
						_game.logics[resource].size = sizeof(reentryCallee);
						_game.dirLogic[resource].flags |= RES_LOADED;
					}
					_game.vars[9] = CETestCLI::intField(entry, "old_step", 0);
					_game.vars[7] = 2;
					_game.vars[8] = 4;
					memset(_game.controllerOccurred, 0, sizeof(_game.controllerOccurred));
					_game.controllerOccurred[0] = CETestCLI::intField(entry, "border", 0) != 0;
				}
			}
			JSONArray frames;
			const char *hex = "0123456789abcdef";
			for (int frame = 0; frame < frameCount; ++frame) {
				if (program >= 0)
					interpretCycle(true); // Actual production VM schedule and complete movement phase.
				else
					updateScreenObjTable();
				JSONObject record;
				JSONArray objects;
				for (int n = 0; n < 3; ++n) {
					ScreenObjEntry &obj = _game.screenObjTable[n];
					JSONObject state;
					state["id"] = new JSONValue((long long)n);
					state["x"] = new JSONValue((long long)obj.xPos);
					state["y"] = new JSONValue((long long)obj.yPos);
					state["previous_x"] = new JSONValue((long long)obj.xPos_prev);
					state["previous_y"] = new JSONValue((long long)obj.yPos_prev);
					state["direction"] = new JSONValue((long long)obj.direction);
					state["motion"] = new JSONValue((long long)obj.motionType);
					state["cycle"] = new JSONValue((long long)obj.cycle);
					state["cel"] = new JSONValue((long long)obj.currentCelNr);
					state["loop"] = new JSONValue((long long)obj.currentLoopNr);
					state["cycle_count"] = new JSONValue((long long)obj.cycleTimeCount);
					state["flags"] = new JSONValue((long long)(obj.flags & 0x3fff));
					state["priority"] = new JSONValue((long long)obj.priority);
					const int activeMotion = program >= 0 ? int(obj.motionType) : motion;
					state["count"] = new JSONValue((long long)(activeMotion == 1 ? obj.wander_count : activeMotion == 2 ? obj.follow_count
																														: 0));
					if (program >= 0) {
						state["shared_first"] = new JSONValue((long long)obj.loop_flag);
						state["step_size"] = new JSONValue((long long)obj.stepSize);
						state["cycle_time"] = new JSONValue((long long)obj.cycleTime);
					}
					objects.push_back(new JSONValue(state));
				}
				record["objects"] = new JSONValue(objects);
				if (program >= 0) {
					record["player_control"] = new JSONValue(_game.playerControl != 0);
					record["input_direction"] = new JSONValue((long long)_st10Direction);
					if (notification) {
						JSONArray aliases;
						for (int index : {250, 252, 254})
							aliases.push_back(new JSONValue((long long)getVar(index)));
						record["aliases"] = new JSONValue(aliases);
					}
				}
				record["seed"] = new JSONValue((long long)_stRandom.state());
				record["draws"] = new JSONValue((long long)_stRandom.draws());
				String variables;
				for (int n = 0; n < 64; ++n) {
					variables += hex[_game.vars[n] >> 4];
					variables += hex[_game.vars[n] & 15];
				}
				record["variables"] = new JSONValue(variables);
				uint32 visual = 2166136261U, priority = 2166136261U;
				String visualRLE, priorityRLE;
				int lastV = -1, lastP = -1, countV = 0, countP = 0;
				auto appendRun = [&hex](String &out, int count, int value) {
					if (!count)
						return;
					for (int shift = 12; shift >= 0; shift -= 4)
						out += hex[(count >> shift) & 15];
					out += hex[(value >> 4) & 15];
					out += hex[value & 15];
				};
				for (int y = 0; y < SCRIPT_HEIGHT; ++y)
					for (int x = 0; x < SCRIPT_WIDTH; ++x) {
						const byte v = _gfx->getColor(x, y), p = _gfx->getPriority(x, y);
						visual = (visual ^ v) * 16777619U;
						priority = (priority ^ p) * 16777619U;
						if (v != lastV) {
							appendRun(visualRLE, countV, lastV);
							lastV = v;
							countV = 0;
						}
						if (p != lastP) {
							appendRun(priorityRLE, countP, lastP);
							lastP = p;
							countP = 0;
						}
						++countV;
						++countP;
					}
				appendRun(visualRLE, countV, lastV);
				appendRun(priorityRLE, countP, lastP);
				record["visual_rle"] = new JSONValue(visualRLE);
				record["priority_rle"] = new JSONValue(priorityRLE);
				record["visual"] = new JSONValue((long long)visual);
				record["priority"] = new JSONValue((long long)priority);
				frames.push_back(new JSONValue(record));
			}
			result["trace"] = new JSONValue(frames);
			if (program >= 0) {
				String bytes;
				const byte *code = reentry ? reentryPrograms[reentry - 1].data : movementPrograms[program].data;
				const uint size = reentry ? reentryPrograms[reentry - 1].size : movementPrograms[program].size;
				for (uint n = 0; n < size; ++n) {
					const byte value = code[n];
					bytes += hex[value >> 4];
					bytes += hex[value & 15];
				}
				result["program"] = new JSONValue(bytes);
				if (reentry) {
					JSONArray logics;
					for (int n = 0; n < _game.max_logics; ++n)
						logics.push_back(new JSONValue((long long)_game.logic_list[n]));
					result["logics"] = new JSONValue(logics);
					result["exclusive"] = new JSONValue((long long)_game.v1ExclusiveLogic);
					result["global"] = new JSONValue((long long)_game.v1GlobalLogic);
				}
			}
		} else if (kind == "have_key") {
			const int sequence = CETestCLI::intField(entry, "resource", 0);
			const int service = CETestCLI::intField(entry, "value2", 0);
			if (!isKQ2AtariST10() || sequence > 7 || service > 1 || _debug.enabled || _restartGame || shouldQuit() ||
				cycleInnerLoopIsActive() || _keyQueueStart != _keyQueueEnd || ConfMan.getBool("tts_enabled")) {
				delete result["kind"];
				return fail("have_key_requires_stable_idle_input");
			}
			// Fixed translated queues and IF programs; never caller-supplied keys/code.
			struct RestoreInputContext {
				AgiEngine &vm;
				int queue[KEY_QUEUE_SIZE], start, end;
				byte key;
				Mouse mouse;
				AgiLogic *logic;
				int nr;
				bool savedExit, savedTest, inner, prompt;
				bool controllers[MAX_CONTROLLERS];
				int16 innerType;
				RestoreInputContext(AgiEngine &v) : vm(v), start(v._keyQueueStart), end(v._keyQueueEnd),
													key(v._st10Key), mouse(v._mouse), logic(v._game._curLogic), nr(v._game.curLogicNr),
													savedExit(v._game.exitAllLogics), savedTest(v._game.testResult),
													inner(v._game.cycleInnerLoopActive), prompt(v._text->promptIsEnabled()), innerType(v._game.cycleInnerLoopType) {
					memcpy(queue, v._keyQueue, sizeof(queue));
					memcpy(controllers, v._game.controllerOccurred, sizeof(controllers));
				}
				~RestoreInputContext() {
					memcpy(vm._keyQueue, queue, sizeof(queue));
					vm._keyQueueStart = start;
					vm._keyQueueEnd = end;
					vm._st10Key = key;
					vm._mouse = mouse;
					vm._game._curLogic = logic;
					vm._game.curLogicNr = nr;
					vm._game.exitAllLogics = savedExit;
					vm._game.testResult = savedTest;
					vm._game.cycleInnerLoopActive = inner;
					vm._game.cycleInnerLoopType = innerType;
					memcpy(vm._game.controllerOccurred, controllers, sizeof(controllers));
					if (prompt)
						vm._text->promptEnable();
					else
						vm._text->promptDisable();
				}
			} restoreInput(*this);
			const int queues[][4] = {{0}, {97, 0}, {13, 0}, {AGI_KEY_UP, 0}, {AGI_KEY_F5, 0}, {97, 98, 0}, {AGI_KEY_UP, 97, 0}, {97, AGI_KEY_F5, 98, 0}};
			byte program[32] = {};
			AgiLogic logic;
			logic.data = program;
			logic.size = sizeof(program);
			_game._curLogic = &logic;
			_game.curLogicNr = 255;
			_game.exitAllLogics = false;
			JSONArray flows;
			for (int negations = 0; negations < 3; ++negations) {
				_keyQueueStart = _keyQueueEnd = 0;
				_st10Key = 0;
				for (int key : queues[sequence]) {
					if (key) {
						keyEnqueue(key);
					}
				}
				memset(program, 0, sizeof(program));
				program[0] = 0xff;
				for (int n = 0; n < negations; ++n)
					program[n + 1] = 0xfd;
				program[negations + 1] = 14;
				program[negations + 2] = 0xff;
				program[negations + 3] = 1;
				_game.vars[15] = CETestCLI::intField(entry, "value", 0);
				if (service) {
					_text->promptDisable();
					processAGIEvents();
				}
				for (int call = 0; call < 4; ++call) {
					logic.cIP = 1;
					const bool taken = testIfCode(255);
					JSONObject flow;
					flow["negations"] = new JSONValue((long long)negations);
					flow["call"] = new JSONValue((long long)call);
					flow["result"] = new JSONValue(taken);
					flow["ip"] = new JSONValue((long long)logic.cIP);
					flow["remaining"] = new JSONValue((long long)((_keyQueueEnd - _keyQueueStart + KEY_QUEUE_SIZE) % KEY_QUEUE_SIZE));
					flow["restart_byte"] = new JSONValue((long long)_game.vars[15]);
					flows.push_back(new JSONValue(flow));
				}
			}
			result["flows"] = new JSONValue(flows);
		} else if (kind == "key_system_slots") {
			const int confirm = CETestCLI::intField(entry, "value2", 0);
			if (!isKQ2AtariST10() || confirm > 1) {
				delete result["kind"];
				return fail("invalid_key_slot_fixture");
			}
			const byte savedKey = _st10Key;
			_st10Key = 0;
			_game.vars[15] = CETestCLI::intField(entry, "value", 0);
			setVar(VM_VAR_KEY, 97);
			result["after_key"] = new JSONValue((long long)_game.vars[15]);
			if (confirm)
				setFlag(VM_FLAG_RESTART_GAME, true);
			result["after_restart"] = new JSONValue((long long)_game.vars[15]);
			setFlag(VM_FLAG_RESTART_GAME, false);
			result["after_cycle"] = new JSONValue((long long)_game.vars[15]);
			_st10Key = savedKey;
		} else if (kind == "inventory_conditions" || kind == "inventory_commands") {
			if (!isKQ2AtariST10() || _objects.empty() || !_game.numObjects) {
				delete result["kind"];
				return fail("fixture_requires_st_inventory");
			}
			struct RestoreInventory {
				Array<AgiObject> &objects;
				Array<AgiObject> saved;
				unsigned int &count;
				unsigned int savedCount;
				RestoreInventory(Array<AgiObject> &o, unsigned int &c) : objects(o), saved(o), count(c), savedCount(c) {}
				~RestoreInventory() {
					objects = saved;
					count = savedCount;
				}
			} restoreInventory(_objects, _game.numObjects);
			const int location = CETestCLI::intField(entry, "value", 0);
			_objects[0].location = location;
			_game.vars[20] = CETestCLI::intField(entry, "value2", 0);
			auto unchanged = [&](bool includeLocation) {
				if (_objects.size() != restoreInventory.saved.size() || _game.numObjects != restoreInventory.savedCount)
					return false;
				for (uint n = 0; n < _objects.size(); ++n)
					if (_objects[n].name != restoreInventory.saved[n].name ||
						(n ? _objects[n].location != restoreInventory.saved[n].location : includeLocation && _objects[n].location != location))
						return false;
				return true;
			};
			byte operands[] = {0, 20};
			if (kind == "inventory_conditions") {
				_opCodesCond[8].functionPtr(&fixture, this, operands);
				result["has"] = new JSONValue(fixture.testResult);
				_opCodesCond[12].functionPtr(&fixture, this, operands);
				result["in_room"] = new JSONValue(fixture.testResult);
				result["inventory_unchanged"] = new JSONValue(unchanged(true));
			} else {
				_opCodes[0x14].functionPtr(&fixture, this, operands);
				result["get_location"] = new JSONValue((long long)_objects[0].location);
				const bool afterGet = unchanged(false);
				_opCodes[0x15].functionPtr(&fixture, this, operands);
				result["drop_location"] = new JSONValue((long long)_objects[0].location);
				result["others_unchanged"] = new JSONValue(afterGet && unchanged(false));
			}
		} else if (kind == "controller_condition") {
			const int nr = CETestCLI::intField(entry, "resource", 0);
			const int value = CETestCLI::intField(entry, "value", 0);
			if (!isKQ2AtariST10() || nr > 19 || value > 1 || ConfMan.getBool("tts_enabled")) {
				delete result["kind"];
				return fail("controller_fixture_requires_boolean_slot_and_disabled_tts");
			}
			const bool saved = _game.controllerOccurred[nr];
			_game.controllerOccurred[nr] = value != 0;
			byte operands[] = {byte(nr)};
			_opCodesCond[11].functionPtr(&fixture, this, operands);
			_game.controllerOccurred[nr] = saved;
			result["result"] = new JSONValue(fixture.testResult);
		} else if (kind == "registry_lifecycle") {
			if (!isKQ2AtariST10() || cases->countChildren() != 1) {
				delete result["kind"];
				return fail("invalid_registry_lifecycle_fixture");
			}
			struct RestoreObjects {
				AgiGame &game;
				Array<byte> objects;
				byte block;
				RestoreObjects(AgiGame &g) : game(g), block(g.block.active) {
					objects.resize(sizeof(g.screenObjTable));
					memcpy(objects.data(), g.screenObjTable, objects.size());
				}
				~RestoreObjects() {
					memcpy(game.screenObjTable, objects.data(), objects.size());
					game.block.active = block;
				}
			} restoreObjects(_game);
			memset(_game.screenObjTable, 0, sizeof(_game.screenObjTable));
			for (int n = 0; n < SCREENOBJECTS_MAX; ++n)
				_game.screenObjTable[n].objectNr = n;
			auto registry = [&]() -> JSONValue * {
				JSONObject r;
				JSONArray slots;
				r["active_count"] = new JSONValue((long long)_st10Objects.count());
				for (uint n = 0; n < 8; ++n)
					slots.push_back(n < _st10Objects.count(true) ? new JSONValue((long long)_st10Objects.at(n)) : new JSONValue());
				r["slots"] = new JSONValue(slots);
				return new JSONValue(r);
			};
			auto animate = [&](byte id) { byte p[] = {id}; _opCodes[0x0a].functionPtr(&_game, this, p); };
			_st10Objects.reset();
			result["initialization"] = registry();
			for (byte id : {2, 1, 2, 3})
				animate(id);
			_st10Objects.newRoom();
			for (byte id : {2, 1, 2})
				animate(id);
			AgiView view;
			AgiViewLoop loop;
			AgiViewCel cel;
			for (int n = 0; n < 4; ++n) {
				ScreenObjEntry &o = _game.screenObjTable[n];
				o.flags = 0x71;
				o.direction = 3;
				o.motionType = kMotionWander;
				o.cycle = kCycleRevLoop;
				o.viewResource = &view;
				o.loopData = &loop;
				o.celData = &cel;
				o.xPos = 30 + n * 20;
				o.yPos = 100;
				o.xSize = 6;
				o.ySize = 32;
				o.stepSize = 1;
			}
			prepareST10NewRoom();
			result["room_prefix"] = registry();
			JSONArray objects;
			for (int n = 0; n < 4; ++n) {
				const ScreenObjEntry &o = _game.screenObjTable[n];
				JSONObject v;
				v["id"] = new JSONValue((long long)n);
				v["flags"] = new JSONValue((long long)o.flags);
				v["direction"] = new JSONValue((long long)o.direction);
				v["motion"] = new JSONValue((long long)o.motionType);
				v["cycle"] = new JSONValue((long long)o.cycle);
				v["view_present"] = new JSONValue(o.viewResource != nullptr);
				v["cel_present"] = new JSONValue(o.celData != nullptr);
				objects.push_back(new JSONValue(v));
			}
			result["room_objects"] = new JSONValue(objects);
			animate(2);
			for (int n = 0; n < 4; ++n)
				_game.screenObjTable[n].flags = n == 2 ? 0x51 : 0;
			ScreenObjEntry &o = _game.screenObjTable[2];
			o.xPos_prev = o.xPos;
			o.yPos_prev = o.yPos;
			o.motionType = kMotionWander;
			o.stepTime = o.stepTimeCount = 1;
			_game.block.active = false;
			auto ai = [&]() -> JSONValue * {
				o.direction = 3;
				o.wander_count = 0;
				_stRandom.setState(0);
				checkAllMotions();
				JSONObject v;
				v["registration"] = registry();
				v["direction"] = new JSONValue((long long)o.direction);
				v["count"] = new JSONValue((long long)o.wander_count);
				v["seed"] = new JSONValue((long long)_stRandom.state());
				v["draws"] = new JSONValue((long long)_stRandom.draws());
				return new JSONValue(v);
			};
			result["retained_tail_ai"] = ai();
			MemoryWriteStreamDynamic out(DisposeAfterUse::YES);
			const bool written = _st10Objects.write(out);
			ST10ObjectRegistry restored;
			MemoryReadStream in(out.getData(), out.size());
			const bool read = restored.read(in);
			const ST10ObjectRegistry expected = _st10Objects;
			auto same = [&](const ST10ObjectRegistry &r) {
				if (r.isLegacy() != expected.isLegacy() || r.count() != expected.count() || r.count(true) != expected.count(true))
					return false;
				for (uint n = 0; n < r.count(true); ++n)
					if (r.at(n) != expected.at(n))
						return false;
				return true;
			};
			bool rejected = true, unchanged = true;
			int attempts = 0;
			for (uint cut = 0; cut < out.size(); ++cut) {
				ST10ObjectRegistry target = expected;
				MemoryReadStream shortInput(out.getData(), cut);
				rejected = !target.read(shortInput) && rejected;
				unchanged = same(target) && unchanged;
				++attempts;
			}
			for (uint offset : {0U, 4U, 5U, 7U, 9U, 264U}) {
				Array<byte> broken;
				broken.resize(out.size());
				memcpy(broken.data(), out.getData(), out.size());
				broken[offset] = offset == 4 ? 2 : offset == 5 || offset == 7 ? 255
																			  : 1;
				ST10ObjectRegistry target = expected;
				MemoryReadStream badInput(broken.data(), broken.size());
				rejected = !target.read(badInput) && rejected;
				unchanged = same(target) && unchanged;
				++attempts;
			}
			_st10Objects = restored;
			result["after_restore_ai"] = ai();
			result["roundtrip"] = new JSONValue(written && read && same(restored) && out.size() == ST10ObjectRegistry::kSerializedSize);
			result["corruptions_rejected"] = new JSONValue(rejected);
			result["failed_read_unchanged"] = new JSONValue(unchanged);
			result["corruption_cases"] = new JSONValue((long long)attempts);
			ST10ObjectRegistry legacy;
			legacy.legacy();
			MemoryWriteStreamDynamic legacyOut(DisposeAfterUse::YES);
			legacy.write(legacyOut);
			ST10ObjectRegistry legacyRestored;
			MemoryReadStream legacyIn(legacyOut.getData(), legacyOut.size());
			result["legacy_roundtrip"] = new JSONValue(legacyRestored.read(legacyIn) && legacyRestored.isLegacy());
			legacyRestored.reset();
			result["restart_clears_legacy"] = new JSONValue(!legacyRestored.isLegacy() && legacyRestored.count() == 1 && legacyRestored.at(0) == 0);
		} else if (kind == "rng_motion_phase") {
			const int sequence = CETestCLI::intField(entry, "resource", 0);
			const int animated = CETestCLI::intField(entry, "value", 0);
			const int stationary = CETestCLI::intField(entry, "stationary", 0);
			if (sequence > 3 || animated > 3 || stationary > 1) {
				delete result["kind"];
				return fail("invalid_fixed_motion_phase");
			}
			struct RestorePhase {
				AgiGame &game;
				Array<byte> objects;
				byte blockActive;
				RestorePhase(AgiGame &g) : game(g), blockActive(g.block.active) {
					objects.resize(sizeof(g.screenObjTable));
					memcpy(objects.data(), g.screenObjTable, objects.size());
				}
				~RestorePhase() {
					memcpy(game.screenObjTable, objects.data(), objects.size());
					game.block.active = blockActive;
				}
			} restorePhase(_game);
			_st10Objects.clear();
			memset(_game.screenObjTable, 0, sizeof(_game.screenObjTable));
			for (int n = 0; n < SCREENOBJECTS_MAX; ++n)
				_game.screenObjTable[n].objectNr = n;
			const int sequences[][5] = {{0, 1, 2, -1, -1}, {0, 2, 1, -1, -1}, {0, 1, 2, 1, -1}, {0, 2, 1, 2, -1}};
			for (int nr : sequences[sequence]) {
				if (nr < 0)
					break;
				byte operand[] = {byte(nr)};
				_opCodes[0x0a].functionPtr(&_game, this, operand);
			}
			_game.screenObjTable[0].flags = 0;
			for (int n = 1; n < 3; ++n) {
				ScreenObjEntry &obj = _game.screenObjTable[n];
				obj.xPos = n == 1 ? 30 : 100;
				obj.yPos = 100;
				obj.xPos_prev = stationary ? obj.xPos : obj.xPos - 1;
				obj.yPos_prev = 100;
				obj.xSize = 6;
				obj.ySize = 32;
				obj.stepSize = 1;
				obj.direction = 3;
				obj.motionType = kMotionWander;
				obj.stepTime = 1;
				obj.stepTimeCount = CETestCLI::intField(entry, "step_count", 1);
				obj.flags = fDrawn | fUpdate | (animated & (1 << (n - 1)) ? fAnimated : 0);
				obj.wander_count = CETestCLI::intField(entry, "old_count", 0);
			}
			_game.block.active = false;
			_stRandom.setState(CETestCLI::intField(entry, "seed", 0));
			checkAllMotions();
			JSONArray objects;
			for (int n = 1; n < 3; ++n) {
				ScreenObjEntry &obj = _game.screenObjTable[n];
				JSONObject record;
				record["id"] = new JSONValue((long long)n);
				record["direction"] = new JSONValue((long long)obj.direction);
				record["count"] = new JSONValue((long long)obj.wander_count);
				record["flags"] = new JSONValue((long long)obj.flags);
				objects.push_back(new JSONValue(record));
			}
			result["objects"] = new JSONValue(objects);
			result["seed"] = new JSONValue((long long)_stRandom.state());
			result["draws"] = new JSONValue((long long)_stRandom.draws());
		} else if (kind == "priority_check") {
			const int row = CETestCLI::intField(entry, "y", 100);
			const int width = CETestCLI::intField(entry, "width", 3);
			const int uniform = CETestCLI::intField(entry, "stationary", 0);
			const int mode = CETestCLI::intField(entry, "resource", 0);
			const int mask = CETestCLI::intField(entry, "flags", 0);
			const int ego = CETestCLI::intField(entry, "ego", 0);
			const byte pixels[] = {byte(CETestCLI::intField(entry, "value", 4)),
								   byte(CETestCLI::intField(entry, "value2", 4)), byte(CETestCLI::intField(entry, "old_count", 4))};
			if (!isKQ2AtariST10() || _debug.ignoretriggers || row > 167 || width < 1 || width > 49 ||
				uniform > 1 || (!uniform && width != 3) || mode > 2 || mask > 7 || ego > 1 ||
				pixels[0] > 15 || pixels[1] > 15 || pixels[2] > 15) {
				delete result["kind"];
				return fail("invalid_fixed_priority_fixture");
			}
			struct RestorePriority {
				GfxMgr &gfx;
				int row;
				Array<byte> pixels;
				RestorePriority(GfxMgr &g, int y, int width) : gfx(g), row(y) {
					pixels.resize(width);
					for (int x = 0; x < width; ++x)
						pixels[x] = gfx.getPriority(8 + x, row);
				}
				~RestorePriority() {
					for (uint x = 0; x < pixels.size(); ++x)
						gfx.putPixel(8 + x, row, GFX_SCREEN_MASK_PRIORITY, 0, pixels[x]);
				}
			} restorePriority(*_gfx, row, width);
			for (int x = 0; x < width; ++x)
				_gfx->putPixel(8 + x, row, GFX_SCREEN_MASK_PRIORITY, 0, uniform ? pixels[0] : pixels[x]);
			ScreenObjEntry obj;
			memset(&obj, 0, sizeof(obj));
			obj.objectNr = ego ? 0 : 1;
			obj.xPos = 8;
			obj.yPos = row;
			obj.xSize = width;
			obj.ySize = 1;
			obj.flags = (mask & 1 ? fIgnoreBlocks : 0) | (mask & 2 ? fOnWater : 0) |
						(mask & 4 ? fOnLand : 0) | (mode ? fFixedPriority : 0);
			obj.priority = mode == 0 ? 12 : mode == 1 ? 4
													  : 15;
			ScreenObjEntry before;
			memcpy(&before, &obj, sizeof(obj));
			_game.vars[4] = 17;
			_game.vars[10] = 23;
			result["valid"] = new JSONValue(checkPriority(&obj));
			result["priority"] = new JSONValue((long long)obj.priority);
			result["water"] = new JSONValue((long long)_game.vars[4]);
			result["trigger"] = new JSONValue((long long)_game.vars[10]);
			before.priority = obj.priority;
			result["object_unchanged_except_priority"] = new JSONValue(memcmp(&before, &obj, sizeof(obj)) == 0);
		} else if (kind == "collision") {
			const int geometry = CETestCLI::intField(entry, "value", 0);
			const int subject = CETestCLI::intField(entry, "flags", 0);
			const int other = CETestCLI::intField(entry, "drawn", 0);
			const int sameID = CETestCLI::intField(entry, "value2", 0);
			const int stop = CETestCLI::intField(entry, "old_count", 0);
			if (!isKQ2AtariST10() || geometry > 7 || subject > 7 || other > 7 || sameID > 1 || stop > 1) {
				delete result["kind"];
				return fail("invalid_fixed_collision_fixture");
			}
			struct RestoreObjects {
				ScreenObjEntry *objects;
				Array<byte> saved;
				RestoreObjects(AgiGame &game) : objects(game.screenObjTable) {
					saved.resize(sizeof(game.screenObjTable));
					memcpy(saved.data(), objects, saved.size());
				}
				~RestoreObjects() { memcpy(objects, saved.data(), saved.size()); }
			} restoreObjects(_game);
			const int geometries[][4] = {{100, 105, 100, 100}, {100, 111, 100, 100}, {100, 110, 100, 100}, {100, 90, 100, 100}, {98, 105, 99, 100}, {102, 105, 101, 100}, {100, 105, 99, 100}, {100, 105, 101, 100}};
			const int *g = geometries[geometry];
			_st10Objects.clear();
			_st10Objects.append(0);
			_st10Objects.append(1);
			memset(_game.screenObjTable, 0, sizeof(_game.screenObjTable));
			for (int n = 0; n < SCREENOBJECTS_MAX; ++n)
				_game.screenObjTable[n].objectNr = n;
			for (int n = 0; n < 2; ++n) {
				ScreenObjEntry &obj = _game.screenObjTable[n];
				obj.objectNr = !n || sameID ? 0 : 1;
				obj.xPos = n ? g[1] : 100;
				obj.yPos = n ? g[2] : 100;
				obj.yPos_prev = n ? g[3] : g[0];
				obj.xSize = 10;
				const int mask = n ? other : subject;
				obj.flags = (mask & 1 ? fDrawn : 0) | (mask & 2 ? fAnimated : 0) | (mask & 4 ? fIgnoreObjects : 0);
			}
			if (stop) {
				byte operand[] = {1};
				_opCodes[0x28].functionPtr(&_game, this, operand);
			}
			result["other_flags"] = new JSONValue((long long)_game.screenObjTable[1].flags);
			Array<byte> before;
			before.resize(sizeof(_game.screenObjTable));
			memcpy(before.data(), _game.screenObjTable, before.size());
			result["collision"] = new JSONValue(checkCollision(&_game.screenObjTable[0]));
			result["objects_unchanged"] = new JSONValue(memcmp(before.data(), _game.screenObjTable, before.size()) == 0);
		} else if (kind == "fix_position" || kind == "relocation_search") {
			const bool search = kind == "relocation_search";
			const int scenario = CETestCLI::intField(entry, "resource", 0);
			const int ego = CETestCLI::intField(entry, "ego", 0);
			const int width = search ? 1 : CETestCLI::intField(entry, "width", 1);
			const int x = search ? 0 : CETestCLI::intField(entry, "candidate_x", 80);
			const int y = search ? 37 : CETestCLI::intField(entry, "candidate_y", 100);
			if (!isKQ2AtariST10() || scenario > (search ? 6 : 3) || ego > (search ? 0 : 1) ||
				width < 1 || width > 49 || x < -1 || x > 160 || y < 0 || y > 168 ||
				CETestCLI::intField(entry, "height", 32) < 1 || CETestCLI::intField(entry, "height", 32) > 75 ||
				CETestCLI::intField(entry, "ignore_horizon", 0) > 1 || CETestCLI::intField(entry, "value", 0) > 1) {
				delete result["kind"];
				return fail("invalid_fixed_relocation_fixture");
			}
			struct RestoreScene {
				GfxMgr &gfx;
				AgiGame &game;
				Array<byte> pixels, objects;
				RestoreScene(GfxMgr &g, AgiGame &a) : gfx(g), game(a) {
					pixels.resize(SCRIPT_WIDTH * SCRIPT_HEIGHT * 2);
					gfx.block_save(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT, pixels.data());
					objects.resize(sizeof(game.screenObjTable));
					memcpy(objects.data(), game.screenObjTable, objects.size());
				}
				~RestoreScene() {
					gfx.block_restore(0, 0, SCRIPT_WIDTH, SCRIPT_HEIGHT, pixels.data());
					memcpy(game.screenObjTable, objects.data(), objects.size());
				}
			} scene(*_gfx, _game);
			memset(_game.screenObjTable, 0, sizeof(_game.screenObjTable));
			_st10Objects.clear();
			_st10Objects.append(0);
			_st10Objects.append(1);
			_st10Objects.append(2);
			for (int n = 0; n < SCREENOBJECTS_MAX; ++n)
				_game.screenObjTable[n].objectNr = n;
			ScreenObjEntry &obj = _game.screenObjTable[ego ? 0 : 1];
			obj.xPos = x;
			obj.yPos = y;
			obj.xSize = width;
			obj.ySize = search ? 1 : CETestCLI::intField(entry, "height", 32);
			obj.xPos_prev = x;
			obj.yPos_prev = y;
			obj.flags = fDrawn | (CETestCLI::intField(entry, "value", 0) ? 0 : fFixedPriority) |
						(CETestCLI::intField(entry, "ignore_horizon", 0) ? fIgnoreHorizon : 0);
			obj.priority = 4;
			ScreenObjEntry &other = _game.screenObjTable[2];
			other.xPos = 80;
			other.yPos = other.yPos_prev = 100;
			other.xSize = 10;
			other.flags = !search && scenario == 3 ? fDrawn : 0;
			_game.horizon = 36;
			_gfx->clear(0, 4);
			if (!search && (scenario == 1 || scenario == 2))
				for (int py = 98; py <= 102; ++py)
					for (int px = 75; px <= 90; ++px)
						_gfx->putPixel(px, py, GFX_SCREEN_MASK_PRIORITY, 0, scenario == 1 ? 0 : 2);
			if (search) {
				_gfx->clear(0, 0);
				const int targets[][2] = {{1, 38}, {100, 100}, {127, 165}, {128, 165}, {158, 167}};
				if (scenario < 5)
					_gfx->putPixel(targets[scenario][0], targets[scenario][1], GFX_SCREEN_MASK_PRIORITY, 0, 4);
				if (scenario == 6) {
					_gfx->putPixel(129, 37, GFX_SCREEN_MASK_PRIORITY, 0, 4);
					_gfx->putPixel(129, 166, GFX_SCREEN_MASK_PRIORITY, 0, 4);
				}
			}
			_game.vars[4] = 17;
			_game.vars[10] = 23;
			fixPosition(&obj);
			result["x"] = new JSONValue((long long)obj.xPos);
			result["y"] = new JSONValue((long long)obj.yPos);
			result["water"] = new JSONValue((long long)_game.vars[4]);
			result["trigger"] = new JSONValue((long long)_game.vars[10]);
			if (search) {
				result["direction"] = new JSONValue((long long)obj.direction);
				result["flags"] = new JSONValue((long long)obj.flags);
				result["previous_x"] = new JSONValue((long long)obj.xPos_prev);
				result["previous_y"] = new JSONValue((long long)obj.yPos_prev);
			}
		} else if (kind == "position_valid") {
			if (!isKQ2AtariST10()) {
				delete result["kind"];
				return fail("fixture_requires_exact_st_edition");
			}
			for (const char *field : {"x_word", "y_word"})
				if (!entry.hasChild(field) || !entry.child(field)->isIntegerNumber() ||
					entry.child(field)->asIntegerNumber() < -32768 || entry.child(field)->asIntegerNumber() > 32767) {
					delete result["kind"];
					return fail("invalid_fixture_coordinate_word");
				}
			const int ignore = CETestCLI::intField(entry, "ignore_horizon", 0);
			if (ignore > 1) {
				delete result["kind"];
				return fail("invalid_fixture_horizon_switch");
			}
			ScreenObjEntry obj;
			memset(&obj, 0, sizeof(obj));
			obj.xPos = CETestCLI::intField(entry, "x_word", 0);
			obj.yPos = CETestCLI::intField(entry, "y_word", 0);
			obj.xSize = CETestCLI::intField(entry, "width", 1);
			obj.ySize = CETestCLI::intField(entry, "height", 1);
			obj.flags = ignore ? fIgnoreHorizon : 0;
			_game.horizon = CETestCLI::intField(entry, "horizon", 36);
			const ScreenObjEntry before = obj;
			result["valid"] = new JSONValue(checkPosition(&obj));
			result["object_unchanged"] = new JSONValue(memcmp(&obj, &before, sizeof(obj)) == 0);
		} else if (kind == "position_condition") {
			if (!isKQ2AtariST10()) {
				delete result["kind"];
				return fail("fixture_requires_exact_st_edition");
			}
			for (const char *field : {"x_word", "y_word"})
				if (entry.hasChild(field) && (!entry.child(field)->isIntegerNumber() || entry.child(field)->asIntegerNumber() < -32768 || entry.child(field)->asIntegerNumber() > 32767)) {
					delete result["kind"];
					return fail("invalid_fixture_coordinate_word");
				}
			_game.screenObjTable[0].xPos = CETestCLI::intField(entry, "x_word", 0);
			_game.screenObjTable[0].yPos = CETestCLI::intField(entry, "y_word", 0);
			const byte rectangles[][4] = {{0, 0, 159, 167}, {0, 0, 255, 255}, {1, 1, 254, 254}, {0, 0, 0, 0}, {255, 255, 255, 255}, {10, 20, 10, 20}, {5, 7, 15, 17}, {10, 20, 9, 19}, {0, 100, 159, 167}, {150, 0, 159, 167}, {200, 200, 250, 250}, {0, 0, 0, 255}, {0, 0, 255, 0}, {128, 128, 255, 255}, {127, 127, 128, 128}};
			JSONArray matches;
			for (const auto &rectangle : rectangles) {
				byte operands[] = {0, rectangle[0], rectangle[1], rectangle[2], rectangle[3]};
				_opCodesCond[10].functionPtr(&fixture, this, operands);
				matches.push_back(new JSONValue(fixture.testResult));
			}
			result["matches"] = new JSONValue(matches);
		} else if (kind == "sound_warm") {
			const int pair = CETestCLI::intField(entry, "resource", -1);
			const int warm = CETestCLI::intField(entry, "value", 2);
			const int mode = CETestCLI::intField(entry, "value2", 0);
			if (!isKQ2AtariST10() || cases->countChildren() != 1 || pair < 0 || pair > 2 ||
				(warm != 2 && warm != 17) || mode < 0 || mode > 2) {
				delete result["kind"];
				return fail("invalid_warm_sound_fixture");
			}
			struct WarmDriver : AtariSTSoundDriver {
				uint32 absoluteTick = 0;
				String trace;
				void writeRegister(byte reg, byte value) override {
					const char *hex = "0123456789abcdef";
					const byte record[] = {byte(absoluteTick >> 24), byte(absoluteTick >> 16), byte(absoluteTick >> 8), byte(absoluteTick), reg, value};
					for (byte b : record) {
						trace += hex[b >> 4];
						trace += hex[b & 15];
					}
				}
			} driver;
			const byte pairs[][2] = {{0, 1}, {1, 0}, {30, 0}};
			for (uint phase = 0; phase < 2; ++phase) {
				AgiDir directory = _game.dirSound[pairs[pair][phase]];
				byte *data = _loader->loadVolumeResource(&directory);
				if (!data) {
					delete result["kind"];
					return fail("warm_sound_load_failed");
				}
				driver.start(data, directory.len);
				free(data);
				if (!phase) {
					for (int tick = 1; tick <= warm; ++tick) {
						driver.absoluteTick = tick;
						driver.tick(true);
					}
				} else {
					for (int tick = 1; tick < 30000 && driver._state; ++tick) {
						driver.absoluteTick = warm + tick;
						if (mode == 2 && tick == 17)
							driver.requestStop();
						driver.tick(!(mode == 1 && tick >= 4 && tick <= 8));
					}
				}
			}
			if (driver._state) {
				delete result["kind"];
				return fail("warm_sound_tick_limit");
			}
			String registers;
			const char *hex = "0123456789abcdef";
			for (byte reg : driver._regs) {
				registers += hex[reg >> 4];
				registers += hex[reg & 15];
			}
			result["trace"] = new JSONValue(driver.trace);
			result["registers"] = new JSONValue(registers);
			result["silence_tick"] = new JSONValue((long long)driver.absoluteTick);
		} else if (kind == "sound_driver") {
			const int nr = CETestCLI::intField(entry, "resource", -1);
			const int enabled = CETestCLI::intField(entry, "value", 1);
			const int stopTick = CETestCLI::intField(entry, "value2", 0);
			if (!isKQ2AtariST10() || cases->countChildren() != 1 || nr < 0 || nr > 255 ||
				_game.dirSound[nr].offset == _EMPTY || enabled > 1 || (stopTick != 0 && stopTick != 2 && stopTick != 17)) {
				delete result["kind"];
				return fail("invalid_sound_driver_fixture");
			}
			AgiDir directory = _game.dirSound[nr];
			byte *data = _loader->loadVolumeResource(&directory);
			if (!data) {
				delete result["kind"];
				return fail("sound_fixture_load_failed");
			}
			FixtureSoundDriver driver;
			driver.start(data, directory.len);
			free(data);
			int completion = 0;
			for (int tick = 1; tick < 30000 && driver._state; ++tick) {
				if (tick == stopTick)
					driver.requestStop();
				if (driver.tick(enabled != 0) && !completion)
					completion = tick;
			}
			if (driver._state) {
				delete result["kind"];
				return fail("sound_fixture_tick_limit");
			}
			String registers;
			const char *hex = "0123456789abcdef";
			for (byte reg : driver._regs) {
				registers += hex[reg >> 4];
				registers += hex[reg & 15];
			}
			result["completion_tick"] = new JSONValue((long long)completion);
			result["silence_tick"] = new JSONValue((long long)driver._ticks);
			result["trace"] = new JSONValue(driver.trace);
			result["registers"] = new JSONValue(registers);
		} else if (kind == "condition_flow" || kind == "condition_markers") {
			if (!isKQ2AtariST10() || _debug.enabled || _restartGame || shouldQuit()) {
				delete result["kind"];
				return fail("fixture_requires_stable_st_vm");
			}
			// Fixed IF programs only; caller supplies variable bytes, never code.
			const byte p0[] = {1, 20, 0};
			const byte p1[] = {0xfd, 1, 20, 0};
			const byte p2[] = {0xfd, 0xfd, 1, 20, 0};
			const byte p3[] = {0xfd, 0xfd, 0xfd, 1, 20, 0};
			const byte p4[] = {2, 20, 21, 3, 20, 250};
			const byte p5[] = {0xfc, 1, 20, 0, 2, 20, 21, 0xfc};
			const byte p6[] = {0xfc, 0xfd, 1, 20, 0, 3, 20, 250, 0xfc, 6, 20, 21};
			const byte p7[] = {0xfc, 0xfc};
			const byte p8[] = {0xfc, 1, 20, 0, 0xfc, 0xfc, 2, 20, 21, 0xfc};
			const byte p9[] = {0xfd, 0xfc, 1, 20, 0, 2, 20, 21, 0xfc};
			const byte p10[] = {7, 20};
			const byte p11[] = {1, 20, 0, 7, 21, 4, 20, 21};
			struct Pattern {
				const byte *data;
				uint size;
			};
			const Pattern ordinaryPatterns[] = {{p0, sizeof(p0)}, {p1, sizeof(p1)}, {p2, sizeof(p2)}, {p3, sizeof(p3)}, {p4, sizeof(p4)}, {p5, sizeof(p5)}, {p6, sizeof(p6)}, {p7, sizeof(p7)}, {p8, sizeof(p8)}, {p9, sizeof(p9)}, {p10, sizeof(p10)}, {p11, sizeof(p11)}};
			const byte m0[] = {1, 20, 0, 1, 21, 252};
			const byte m1[] = {1, 20, 0, 1, 21, 253};
			const byte m2[] = {1, 20, 0, 1, 21, 254};
			const byte m3[] = {1, 20, 0, 1, 21, 255};
			const byte m4[] = {252, 1, 20, 0, 1, 21, 252, 252};
			const byte m5[] = {252, 1, 20, 0, 1, 21, 253, 252};
			const byte m6[] = {252, 1, 20, 0, 1, 21, 254, 252};
			const byte m7[] = {252, 1, 20, 0, 1, 21, 255, 252};
			const Pattern markerPatterns[] = {{m0, sizeof(m0)}, {m1, sizeof(m1)}, {m2, sizeof(m2)}, {m3, sizeof(m3)}, {m4, sizeof(m4)}, {m5, sizeof(m5)}, {m6, sizeof(m6)}, {m7, sizeof(m7)}};
			const Pattern *patterns = kind == "condition_markers" ? markerPatterns : ordinaryPatterns;
			const uint patternCount = kind == "condition_markers" ? ARRAYSIZE(markerPatterns) : ARRAYSIZE(ordinaryPatterns);
			const int offsets[] = {-32768, -123, -20, -2, -1, 0, 1, 3, 250, 32767};
			Array<byte> program;
			program.resize(65536 + 16);
			memset(program.data(), 0, program.size());
			AgiLogic logic;
			logic.data = program.data();
			logic.size = 65536;
			struct RestoreContext {
				AgiGame &game;
				AgiLogic *logic;
				int nr;
				bool savedExit, savedTest;
				RestoreContext(AgiGame &g) : game(g), logic(g._curLogic), nr(g.curLogicNr), savedExit(g.exitAllLogics), savedTest(g.testResult) {}
				~RestoreContext() {
					game._curLogic = logic;
					game.curLogicNr = nr;
					game.exitAllLogics = savedExit;
					game.testResult = savedTest;
				}
			} restoreContext(_game);
			_game._curLogic = &logic;
			_game.curLogicNr = 255;
			_game.exitAllLogics = false;
			_game.vars[20] = CETestCLI::intField(entry, "value", 0);
			_game.vars[21] = CETestCLI::intField(entry, "value2", 0);
			JSONArray flows;
			for (uint n = 0; n < patternCount; ++n) {
				for (int offset : offsets) {
					const int base = offset < -64 ? 32768 : 64;
					program[base] = 0xff;
					memcpy(program.data() + base + 1, patterns[n].data, patterns[n].size);
					const int end = base + 1 + patterns[n].size;
					program[end] = 0xff;
					program[end + 1] = byte(offset);
					program[end + 2] = byte(uint16(offset) >> 8);
					memset(program.data() + end + 3, 0, 16);
					logic.cIP = base + 1;
					const bool taken = testIfCode(255);
					JSONObject flow;
					flow["pattern"] = new JSONValue((long long)n);
					flow["offset"] = new JSONValue((long long)offset);
					flow["ip"] = new JSONValue((long long)logic.cIP);
					flow["result"] = new JSONValue(taken);
					flows.push_back(new JSONValue(flow));
				}
			}
			result["flows"] = new JSONValue(flows);
		} else if (kind == "rng_all_states") {
			if (cases->countChildren() != 1) {
				delete result["kind"];
				return fail("exhaustive_rng_requires_single_fixture");
			}
			const char *hex = "0123456789abcdef";
			const char *names[] = {"raw", "script", "direction"};
			byte operands[] = {20};
			for (int mode = 0; mode < 3; ++mode) {
				String table;
				for (uint32 seed = 0; seed < 65536; ++seed) {
					_stRandom.setState(uint16(seed));
					byte value;
					if (mode == 1) {
						cmdRandomV1(&fixture, this, operands);
						value = _game.vars[20];
					} else
						value = mode == 0 ? _stRandom.next() : _stRandom.direction();
					assert(_stRandom.draws() <= 255);
					const byte bytes[] = {value, byte(_stRandom.state() >> 8), byte(_stRandom.state()), byte(_stRandom.draws())};
					for (byte b : bytes) {
						table += hex[b >> 4];
						table += hex[b & 15];
					}
				}
				result[names[mode]] = new JSONValue(table);
			}
		} else if (kind == "view_flags") {
			if (!isKQ2AtariST10()) {
				delete result["kind"];
				return fail("fixture_requires_exact_st_edition");
			}
			byte data[] = {1, 1, 2, 0, 0, 9, 0, 9, 0, 1, 3, 0, 2, 1, byte(CETestCLI::intField(entry, "flags", 0)), 0x51, 0x61, 0};
			FixtureViewStorage storage;
			decodeViewInto(data, sizeof(data), 0, storage.view);
			byte visual[2], priority[2];
			for (int n = 0; n < 2; ++n) {
				visual[n] = _gfx->getColor(8 + n, 100);
				priority[n] = _gfx->getPriority(8 + n, 100);
			}
			JSONArray samples;
			for (int l = 0; l < 2; ++l) {
				for (byte background : {0, 15}) {
					for (int n = 0; n < 2; ++n)
						_gfx->putPixel(8 + n, 100, GFX_SCREEN_MASK_ALL, background, 4);
					ScreenObjEntry obj;
					obj.objectNr = 1;
					obj.xPos = 8;
					obj.yPos = 100;
					obj.priority = 14;
					obj.celData = &storage.view.loop[l].cel[0];
					_sprites->drawCel(&obj);
					String v, p;
					const char *hex = "0123456789abcdef";
					for (int n = 0; n < 2; ++n) {
						const byte color = _gfx->getColor(8 + n, 100), pri = _gfx->getPriority(8 + n, 100);
						v += hex[color >> 4];
						v += hex[color & 15];
						p += hex[pri >> 4];
						p += hex[pri & 15];
					}
					JSONObject sample;
					sample["loop"] = new JSONValue((long long)l);
					sample["background"] = new JSONValue((long long)background);
					sample["visual"] = new JSONValue(v);
					sample["priority"] = new JSONValue(p);
					samples.push_back(new JSONValue(sample));
				}
			}
			for (int n = 0; n < 2; ++n)
				_gfx->putPixel(8 + n, 100, GFX_SCREEN_MASK_ALL, visual[n], priority[n]);
			result["samples"] = new JSONValue(samples);
		} else if (kind == "sprite_sort") {
			const int aPriority = CETestCLI::intField(entry, "value", 0);
			const int bPriority = CETestCLI::intField(entry, "value2", 0);
			const int fixed = CETestCLI::intField(entry, "flags", 0);
			const int aY = CETestCLI::intField(entry, "y", 100), bY = CETestCLI::intField(entry, "y2", 100);
			if (!isKQ2AtariST10() || aPriority > 15 || bPriority > 15 || fixed > 3 || aY > 167 || bY > 167) {
				delete result["kind"];
				return fail("invalid_sort_fixture");
			}
			int loaded = -1;
			for (int nr = 0; nr < 256 && loaded < 0; ++nr)
				if (_game.dirView[nr].flags & RES_LOADED)
					loaded = nr;
			if (loaded < 0) {
				delete result["kind"];
				return fail("sort_fixture_requires_loaded_view");
			}
			ScreenObjEntry objects[2];
			SpriteList list;
			for (int n = 0; n < 2; ++n) {
				objects[n].objectNr = n;
				objects[n].currentViewNr = loaded;
				objects[n].xPos = 8 + n;
				objects[n].yPos = n ? bY : aY;
				objects[n].xSize = objects[n].ySize = 1;
				objects[n].priority = n ? bPriority : aPriority;
				objects[n].flags = fAnimated | fDrawn | fUpdate;
				if (fixed & (1 << n))
					objects[n].flags |= fFixedPriority;
				_sprites->buildSpriteListAdd(n, &objects[n], list);
			}
			_sprites->sortSpriteList(list);
			JSONArray order;
			for (const Sprite &sprite : list)
				order.push_back(new JSONValue((long long)sprite.screenObjPtr->objectNr));
			_sprites->freeList(list);
			result["order"] = new JSONValue(order);
		} else if (kind == "sprite_overlap") {
			const int aPriority = CETestCLI::intField(entry, "value", 14);
			const int bPriority = CETestCLI::intField(entry, "value2", 14);
			const int background = CETestCLI::intField(entry, "flags", 4);
			const int reverse = CETestCLI::intField(entry, "border", 0);
			const int transparent = CETestCLI::intField(entry, "drawn", 0);
			const int solidBelow = CETestCLI::intField(entry, "stationary", 0);
			if (!isKQ2AtariST10() || aPriority > 15 || bPriority > 15 || background > 15 || reverse > 1 || transparent > 3 || solidBelow > 1) {
				delete result["kind"];
				return fail("invalid_overlap_fixture");
			}
			Array<byte> ownerVisual, ownerPriority, baselineVisual, baselinePriority;
			ownerVisual.resize(SCRIPT_WIDTH * SCRIPT_HEIGHT);
			ownerPriority.resize(SCRIPT_WIDTH * SCRIPT_HEIGHT);
			for (int y = 0; y < SCRIPT_HEIGHT; ++y)
				for (int x = 0; x < SCRIPT_WIDTH; ++x) {
					ownerVisual[y * SCRIPT_WIDTH + x] = _gfx->getColor(x, y);
					ownerPriority[y * SCRIPT_WIDTH + x] = _gfx->getPriority(x, y);
				}
			for (int x = 8; x <= 10; ++x) {
				for (int y = 0; y < SCRIPT_HEIGHT; ++y)
					_gfx->putPixel(x, y, GFX_SCREEN_MASK_PRIORITY, 0, background);
				if (solidBelow)
					_gfx->putPixel(x, 101, GFX_SCREEN_MASK_PRIORITY, 0, 4);
				_gfx->putPixel(x, 100, GFX_SCREEN_MASK_VISUAL, x - 7, 0);
			}
			baselineVisual = ownerVisual;
			baselinePriority = ownerPriority;
			for (int x = 8; x <= 10; ++x) {
				for (int y = 0; y < SCRIPT_HEIGHT; ++y)
					baselinePriority[y * SCRIPT_WIDTH + x] = solidBelow && y == 101 ? 4 : background;
				baselineVisual[100 * SCRIPT_WIDTH + x] = x - 7;
			}
			byte pixels[2][2] = {{5, 6}, {7, 8}};
			AgiViewCel cels[2];
			ScreenObjEntry objects[2];
			SpriteList list;
			for (int index = 0; index < 2; ++index) {
				const int n = reverse ? 1 - index : index;
				cels[n].width = 2;
				cels[n].height = 1;
				cels[n].clearKey = transparent & (1 << n) ? pixels[n][0] : 0;
				cels[n].mirrored = false;
				cels[n].rawBitmap = pixels[n];
				objects[n].objectNr = n + 1;
				objects[n].xPos = 8 + n;
				objects[n].yPos = 100;
				objects[n].priority = n ? bPriority : aPriority;
				objects[n].celData = &cels[n];
				Sprite sprite = {};
				sprite.screenObjPtr = &objects[n];
				sprite.xPos = 8 + n;
				sprite.yPos = 100;
				sprite.xSize = 2;
				sprite.ySize = 1;
				sprite.backgroundBuffer = (byte *)malloc(4);
				list.push_back(sprite);
			}
			_sprites->drawSprites(list);
			String visual, priority;
			const char *hex = "0123456789abcdef";
			for (int x = 8; x <= 10; ++x) {
				const byte v = _gfx->getColor(x, 100), p = _gfx->getPriority(x, 100);
				visual += hex[v >> 4];
				visual += hex[v & 15];
				priority += hex[p >> 4];
				priority += hex[p & 15];
			}
			_sprites->eraseSprites(list); // Production reverse restoration and free.
			bool restored = true;
			for (int y = 0; y < SCRIPT_HEIGHT; ++y)
				for (int x = 0; x < SCRIPT_WIDTH; ++x) {
					const int pos = y * SCRIPT_WIDTH + x;
					if (_gfx->getColor(x, y) != baselineVisual[pos] || _gfx->getPriority(x, y) != baselinePriority[pos])
						restored = false;
					_gfx->putPixel(x, y, GFX_SCREEN_MASK_ALL, ownerVisual[pos], ownerPriority[pos]);
				}
			result["visual"] = new JSONValue(visual);
			result["priority"] = new JSONValue(priority);
			result["restored"] = new JSONValue(restored);
		} else if (kind == "sprite_priority") {
			const int y = CETestCLI::intField(entry, "bottom", 0) ? 167 : 100;
			const byte savedVisual = _gfx->getColor(8, y);
			byte savedPriority[SCRIPT_HEIGHT];
			for (int row = 0; row < SCRIPT_HEIGHT; ++row) {
				savedPriority[row] = _gfx->getPriority(8, row);
				_gfx->putPixel(8, row, GFX_SCREEN_MASK_PRIORITY, 0, CETestCLI::intField(entry, "background_priority", 4));
			}
			const int below = CETestCLI::intField(entry, "solid_below", -1);
			if (y < 167 && below >= 0)
				_gfx->putPixel(8, y + 1, GFX_SCREEN_MASK_PRIORITY, 0, below);
			_gfx->putPixel(8, y, GFX_SCREEN_MASK_VISUAL, 0, 0);
			byte pixel = 5;
			AgiViewCel cel;
			cel.width = cel.height = 1;
			cel.clearKey = CETestCLI::intField(entry, "transparent", 0) ? 5 : 0;
			cel.mirrored = false;
			cel.rawBitmap = &pixel;
			ScreenObjEntry obj;
			obj.objectNr = CETestCLI::intField(entry, "ego", 0) ? 0 : 1;
			obj.xPos = 8;
			obj.yPos = y;
			obj.priority = CETestCLI::intField(entry, "priority", 14);
			obj.celData = &cel;
			_game.vars[5] = 128;
			_sprites->drawCel(&obj);
			result["visual"] = new JSONValue((long long)_gfx->getColor(8, y));
			result["priority"] = new JSONValue((long long)_gfx->getPriority(8, y));
			result["invisible"] = new JSONValue((long long)_game.vars[5]);
			_gfx->putPixel(8, y, GFX_SCREEN_MASK_VISUAL, savedVisual, 0);
			for (int row = 0; row < SCRIPT_HEIGHT; ++row)
				_gfx->putPixel(8, row, GFX_SCREEN_MASK_PRIORITY, 0, savedPriority[row]);
		} else if (kind == "font") {
			if (!isKQ2AtariST10() || _font->isFontHires()) {
				delete result["kind"];
				return fail("fixture_requires_st_8x8_font");
			}
			String bitmap;
			const byte *font = getFontData();
			const char *hex = "0123456789abcdef";
			for (int n = 0; n < 2048; ++n) {
				bitmap += hex[font[n] >> 4];
				bitmap += hex[font[n] & 15];
			}
			result["bitmap"] = new JSONValue(bitmap);
		} else if (kind == "logic_text") {
			const int nr = CETestCLI::intField(entry, "resource", -1);
			if (!isKQ2AtariST10() || cases->countChildren() != 1 || nr < 0 || nr > 255 || _game.dirLogic[nr].offset == _EMPTY) {
				delete result["kind"];
				return fail("invalid_logic_text_fixture");
			}
			// Detach the owner slot, decode a private copy through production
			// logic loading, then restore the exact original cache pointers.
			struct RestoreLogic {
				AgiLogic &slot;
				AgiDir &dir;
				AgiLogic saved;
				AgiDir savedDir;
				RestoreLogic(AgiLogic &l, AgiDir &d) : slot(l), dir(d), saved(l), savedDir(d) {
					slot.reset();
					dir.flags &= ~RES_LOADED;
				}
				~RestoreLogic() {
					free(slot.texts);
					free(slot.data);
					slot = saved;
					dir = savedDir;
				}
			} restoreLogic(_game.logics[nr], _game.dirLogic[nr]);
			_game.logics[nr].data = _loader->loadVolumeResource(&_game.dirLogic[nr]);
			if (!_game.logics[nr].data || decodeLogic(nr) != errOK) {
				delete result["kind"];
				return fail("logic_text_fixture_load_failed");
			}
			Words words(*_words);
			words.parseUsingDictionary(CETestCLI::stringField(entry, "input").c_str());
			struct RestoreWords {
				Words *&slot;
				Words *saved;
				RestoreWords(Words *&s, Words *local) : slot(s), saved(s) { slot = local; }
				~RestoreWords() { slot = saved; }
			} restoreWords(_words, &words);
			JSONArray strings;
			for (int index = 0; index < _game.logics[nr].numTexts; ++index) {
				const String wrapped(_text->formatST10Text(_game.logics[nr].texts[index]));
				String encoded;
				const char *hex = "0123456789abcdef";
				for (uint n = 0; n < wrapped.size(); ++n) {
					const byte value = wrapped[n];
					encoded += hex[value >> 4];
					encoded += hex[value & 15];
				}
				strings.push_back(new JSONValue(encoded));
			}
			result["strings_hex"] = new JSONValue(strings);
		} else if (kind == "text_substitution") {
			if (!isKQ2AtariST10()) {
				delete result["kind"];
				return fail("fixture_requires_exact_st_edition");
			}
			Words words(*_words);
			words.parseUsingDictionary(CETestCLI::stringField(entry, "input").c_str());
			struct RestoreWords {
				Words *&slot;
				Words *saved;
				RestoreWords(Words *&s, Words *local) : slot(s), saved(s) { slot = local; }
				~RestoreWords() { slot = saved; }
			} restoreWords(_words, &words);
			const char *templates[] = {"%1", "%2", "%3", "%4", "%5", "[%1:%2:%3:%4:%5]", "%v20", "%w1", "A%%B", "\\%1", "%6", "%x", "100% done", "literal"};
			JSONArray strings;
			for (const char *text : templates)
				strings.push_back(new JSONValue(String(_text->stringPrintf(text))));
			result["strings"] = new JSONValue(strings);
		} else if (kind == "said_vm") {
			if (!isKQ2AtariST10()) {
				delete result["kind"];
				return fail("fixture_requires_exact_st_edition");
			}
			Words words(*_words);
			words.parseUsingDictionary(CETestCLI::stringField(entry, "input").c_str());
			struct RestoreWords {
				Words *&slot;
				Words *saved;
				RestoreWords(Words *&s, Words *local) : slot(s), saved(s) { slot = local; }
				~RestoreWords() { slot = saved; }
			} restoreWords(_words, &words);
			if (entry.hasChild("word_count"))
				_game.vars[9] = CETestCLI::intField(entry, "word_count", 0);
			result["word_count"] = new JSONValue((long long)_game.vars[9]);
			JSONArray matches;
			for (int length = 1, total = 3; length <= 3; ++length, total *= 3) {
				for (int code = 0; code < total; ++code) {
					byte operands[6] = {};
					int choices = code;
					String pattern;
					const char *hex = "0123456789abcdef";
					for (int n = 0; n < length; ++n) {
						const int choice = choices % 3;
						choices /= 3;
						const uint16 id = choice == 0 ? words.getEgoWordId(n) : choice == 1 ? 1
																							: 0xffff;
						operands[n * 2] = id & 255;
						operands[n * 2 + 1] = id >> 8;
						for (int b = 0; b < 2; ++b) {
							const byte value = operands[n * 2 + b];
							pattern += hex[value >> 4];
							pattern += hex[value & 15];
						}
					}
					_game.vars[11] = CETestCLI::intField(entry, "value", 0);
					const byte op = length == 1 ? 0x0f : length == 2 ? 0x09
																	 : 0x0d;
					_opCodesCond[op].functionPtr(&fixture, this, operands);
					JSONObject match;
					match["length"] = new JSONValue((long long)length);
					match["pattern"] = new JSONValue(pattern);
					match["result"] = new JSONValue(fixture.testResult);
					match["accepted"] = new JSONValue((long long)_game.vars[11]);
					matches.push_back(new JSONValue(match));
				}
			}
			result["matches"] = new JSONValue(matches);
		} else if (kind == "cels") {
			const int nr = CETestCLI::intField(entry, "resource");
			if (!isKQ2AtariST10() || cases->countChildren() != 1 || nr < 0 || nr > 255 || _game.dirView[nr].offset == _EMPTY) {
				delete result["kind"];
				return fail("invalid_cel_fixture");
			}
			AgiDir directory = _game.dirView[nr];
			byte *data = _loader->loadVolumeResource(&directory);
			if (!data) {
				delete result["kind"];
				return fail("cel_fixture_load_failed");
			}
			FixtureViewStorage storage;
			AgiView &view = storage.view;
			decodeViewInto(data, directory.len, nr, view);
			free(data);
			struct RestorePlanes {
				GfxMgr *gfx;
				Array<byte> visual, priority;
				RestorePlanes(GfxMgr *g) : gfx(g) {
					visual.resize(SCRIPT_WIDTH * SCRIPT_HEIGHT);
					priority.resize(SCRIPT_WIDTH * SCRIPT_HEIGHT);
					for (int y = 0; y < SCRIPT_HEIGHT; ++y)
						for (int x = 0; x < SCRIPT_WIDTH; ++x) {
							visual[y * SCRIPT_WIDTH + x] = gfx->getColor(x, y);
							priority[y * SCRIPT_WIDTH + x] = gfx->getPriority(x, y);
						}
				}
				~RestorePlanes() {
					for (int y = 0; y < SCRIPT_HEIGHT; ++y)
						for (int x = 0; x < SCRIPT_WIDTH; ++x)
							gfx->putPixel(x, y, GFX_SCREEN_MASK_ALL, visual[y * SCRIPT_WIDTH + x], priority[y * SCRIPT_WIDTH + x]);
				}
			} restorePlanes(_gfx);
			result["step"] = new JSONValue((long long)view.headerStepSize);
			result["cycle"] = new JSONValue((long long)view.headerCycleTime);
			JSONArray loops;
			for (int l = 0; l < view.loopCount; ++l) {
				JSONObject loop;
				loop["loop"] = new JSONValue((long long)l);
				JSONArray cels;
				for (int c = 0; c < view.loop[l].celCount; ++c) {
					AgiViewCel &cel = view.loop[l].cel[c];
					JSONObject record;
					record["cel"] = new JSONValue((long long)c);
					record["width"] = new JSONValue((long long)cel.width);
					record["height"] = new JSONValue((long long)cel.height);
					JSONArray backgrounds;
					for (byte background : {0, 15}) {
						ScreenObjEntry obj;
						obj.objectNr = 1;
						obj.xPos = 8;
						obj.yPos = 100;
						obj.priority = 14;
						obj.celData = &cel;
						for (int y = 101 - cel.height; y <= 100; ++y)
							for (int x = 8; x < 8 + cel.width; ++x)
								_gfx->putPixel(x, y, GFX_SCREEN_MASK_ALL, background, 4);
						_sprites->drawCel(&obj);
						String visual, priority;
						const char *hex = "0123456789abcdef";
						for (int y = 101 - cel.height; y <= 100; ++y)
							for (int x = 8; x < 8 + cel.width; ++x) {
								const byte v = _gfx->getColor(x, y), p = _gfx->getPriority(x, y);
								visual += hex[v >> 4];
								visual += hex[v & 15];
								priority += hex[p >> 4];
								priority += hex[p & 15];
							}
						JSONObject pixels;
						pixels["background"] = new JSONValue((long long)background);
						pixels["visual"] = new JSONValue(visual);
						pixels["priority"] = new JSONValue(priority);
						backgrounds.push_back(new JSONValue(pixels));
					}
					record["backgrounds"] = new JSONValue(backgrounds);
					cels.push_back(new JSONValue(record));
				}
				loop["cels"] = new JSONValue(cels);
				loops.push_back(new JSONValue(loop));
			}
			result["loops"] = new JSONValue(loops);
		} else if (kind == "motion_bounds") {
			ScreenObjEntry &obj = fixture.screenObjTable[1];
			obj.xSize = CETestCLI::intField(entry, "width", 6);
			obj.ySize = CETestCLI::intField(entry, "height", 32);
			obj.flags = CETestCLI::intField(entry, "ignore_horizon", 0) ? fIgnoreHorizon : 0;
			_game.horizon = CETestCLI::intField(entry, "horizon", 36);
			int x = CETestCLI::intField(entry, "candidate_x", 0);
			int y = CETestCLI::intField(entry, "candidate_y", 100);
			const int border = clampMotionToRoom(&obj, x, y);
			result["x"] = new JSONValue((long long)x);
			result["y"] = new JSONValue((long long)y);
			result["border"] = new JSONValue((long long)border);
		} else if (kind == "view_clip") {
			ScreenObjEntry &obj = fixture.screenObjTable[1];
			obj.xPos = CETestCLI::intField(entry, "x", 0);
			obj.yPos = CETestCLI::intField(entry, "y", 0);
			obj.xSize = CETestCLI::intField(entry, "width", 1);
			obj.ySize = CETestCLI::intField(entry, "height", 1);
			obj.flags = CETestCLI::intField(entry, "ignore_horizon", 0) ? fIgnoreHorizon : 0;
			_game.horizon = CETestCLI::intField(entry, "horizon", 36);
			clipViewCoordinates(&obj);
			result["x"] = new JSONValue((long long)obj.xPos);
			result["y"] = new JSONValue((long long)obj.yPos);
			result["flags"] = new JSONValue((long long)obj.flags);
		} else if (kind == "vm_program") {
			const int program = CETestCLI::intField(entry, "resource", 0);
			if (!isKQ2AtariST10() || program < 0 || program >= int(ARRAYSIZE(vmPrograms)))
				return fail("invalid_vm_program");
			struct RestoreProgram {
				AgiGame &game;
				AgiLogic logic, *current;
				AgiDir dir;
				int logicNr;
				bool savedExit;
				byte control;
				AgiBlock block;
				RestoreProgram(AgiGame &g) : game(g), logic(g.logics[255]), current(g._curLogic), dir(g.dirLogic[255]),
											 logicNr(g.curLogicNr), savedExit(g.exitAllLogics), control(g.playerControl), block(g.block) {}
				~RestoreProgram() {
					game.logics[255] = logic;
					game._curLogic = current;
					game.dirLogic[255] = dir;
					game.curLogicNr = logicNr;
					game.exitAllLogics = savedExit;
					game.playerControl = control;
					game.block = block;
				}
			} saved(_game);
			struct RestoreInstructionCount {
				uint32 &counter, saved;
				RestoreInstructionCount(uint32 &value) : counter(value), saved(value) {}
				~RestoreInstructionCount() { counter = saved; }
			} savedCount(_instructionCounter);
			Array<byte> code;
			if (program == 7) {
				code.resize(32776);
				memset(code.data(), 0, code.size());
				code[0] = 254;
				code[1] = 255;
				code[2] = 127;
				const byte tail[] = {3, 30, 70, 254, 0, 128};
				memcpy(code.data() + 32770, tail, sizeof(tail));
			} else {
				code.resize(vmPrograms[program].size);
				memcpy(code.data(), vmPrograms[program].data, code.size());
			}
			memset(_game.vars, 0, sizeof(_game.vars));
			_game.vars[20] = CETestCLI::intField(entry, "value", 0);
			_game.vars[21] = CETestCLI::intField(entry, "value2", 0);
			_game.vars[250] = 1;
			_game.vars[252] = 7;
			_st10Direction = 7;
			_game.playerControl = true;
			_game.block.active = false;
			_game.exitAllLogics = false;
			_game.logics[255].reset();
			_game.logics[255].data = code.data();
			_game.logics[255].size = code.size();
			_game.logics[255].sIP = 0;
			_game.dirLogic[255].flags |= RES_LOADED;
			runLogic(255);
			String variables;
			const char *hex = "0123456789abcdef";
			for (int index = 0; index < MAX_VARS; ++index) {
				byte value = getVar(index);
				variables += hex[value >> 4];
				variables += hex[value & 15];
			}
			result["variables"] = new JSONValue(variables);
			result["ip"] = new JSONValue((long long)_game.logics[255].cIP);
			result["input_direction"] = new JSONValue((long long)_st10Direction);
			result["player_control"] = new JSONValue(_game.playerControl != 0);
			result["block_active"] = new JSONValue(_game.block.active != 0);
		} else if (kind == "scalar_vm") {
			if (!isKQ2AtariST10()) {
				delete result["kind"];
				return fail("fixture_requires_exact_st_edition");
			}
			const byte a = CETestCLI::intField(entry, "value", 0);
			const byte b = CETestCLI::intField(entry, "value2", 0);
			// Fixed contract suite, never a caller-selected opcode or program.
			for (byte op : {1, 2, 3, 4, 5, 6, 7, 8, 0x3c, 0x3d, 0x3e, 0x46}) {
				memset(_game.vars, 0, sizeof(_game.vars));
				_game.playerControl = _game.block.active = _st10Direction = 0;
				_game.vars[20] = a;
				_game.vars[21] = b;
				byte operands[] = {20, byte(op == 3 || op == 5 || op == 7 ? b : 21)};
				_opCodes[op].functionPtr(&fixture, this, operands);
				String variables;
				const char *hex = "0123456789abcdef";
				for (int index = 0; index < MAX_VARS; ++index) {
					byte value = getVar(index);
					variables += hex[value >> 4];
					variables += hex[value & 15];
				}
				result[String::format("command_%02x", op)] = new JSONValue(variables);
			}
			for (byte op = 1; op <= 7; ++op) {
				memset(_game.vars, 0, sizeof(_game.vars));
				_game.vars[20] = a;
				_game.vars[21] = b;
				byte operands[] = {20, byte(op == 1 || op == 3 || op == 5 ? b : 21)};
				_opCodesCond[op].functionPtr(&fixture, this, operands);
				result[String::format("condition_%02x", op)] = new JSONValue(fixture.testResult);
			}
		} else if (kind.hasPrefix("rng_")) {
			_stRandom.setState(CETestCLI::intField(entry, "seed", 0));
			JSONArray values, seeds, draws;
			byte operands[] = {20};
			if (kind == "rng_startup") {
				_stRandom.initialize(CETestCLI::intField(entry, "seed", 0));
			} else if (kind == "rng_wander" || kind == "rng_follow") {
				ScreenObjEntry &obj = fixture.screenObjTable[1];
				obj.objectNr = 1;
				obj.xPos = CETestCLI::intField(entry, "x", 100);
				obj.yPos = CETestCLI::intField(entry, "y", 100);
				obj.xPos_prev = obj.xPos - !CETestCLI::intField(entry, "stationary", 0);
				obj.yPos_prev = obj.yPos;
				obj.direction = 3;
				if (kind == "rng_wander") {
					obj.wander_count = CETestCLI::intField(entry, "old_count", 0);
					motionWander(&obj);
					result["count"] = new JSONValue((long long)obj.wander_count);
				} else {
					_game.screenObjTable[0].xPos = 100;
					_game.screenObjTable[0].yPos = 100;
					_game.screenObjTable[0].xSize = 6;
					obj.xSize = 10;
					obj.stepSize = CETestCLI::intField(entry, "step", 1);
					obj.follow_stepSize = 2;
					obj.follow_flag = 22;
					obj.follow_count = CETestCLI::intField(entry, "old_count", 0);
					obj.motionType = kMotionFollowEgo;
					motionFollowEgo(&obj);
					result["count"] = new JSONValue((long long)obj.follow_count);
					result["motion"] = new JSONValue((long long)obj.motionType);
					result["completion"] = new JSONValue((long long)_game.vars[22]);
				}
				result["direction"] = new JSONValue((long long)obj.direction);
			} else
				for (int draw = 0; draw < 512; ++draw) {
					const uint32 before = _stRandom.draws();
					byte value;
					if (kind == "rng_script") {
						cmdRandomV1(&fixture, this, operands);
						value = _game.vars[20];
					} else
						value = kind == "rng_direction" ? _stRandom.direction() : _stRandom.next();
					values.push_back(new JSONValue((long long)value));
					seeds.push_back(new JSONValue((long long)_stRandom.state()));
					draws.push_back(new JSONValue((long long)(_stRandom.draws() - before)));
				}
			result["values"] = new JSONValue(values);
			result["seeds"] = new JSONValue(seeds);
			result["draw_counts"] = new JSONValue(draws);
			result["seed"] = new JSONValue((long long)_stRandom.state());
			result["draws"] = new JSONValue((long long)_stRandom.draws());
		} else if (kind == "move_step") {
			const byte step = CETestCLI::intField(entry, "step", 0);
			_game.vars[20] = 100;
			_game.vars[21] = 80;
			_game.vars[step] = CETestCLI::intField(entry, "value", 7);
			ScreenObjEntry &obj = fixture.screenObjTable[1];
			obj.objectNr = 1;
			obj.stepSize = CETestCLI::intField(entry, "old_step", 3);
			byte operands[] = {1, 20, 21, step, 22};
			cmdMoveObjF(&fixture, this, operands);
			result["step"] = new JSONValue((long long)obj.stepSize);
			result["x"] = new JSONValue((long long)obj.move_x);
			result["y"] = new JSONValue((long long)obj.move_y);
			result["completion"] = new JSONValue((long long)_game.vars[22]);
		} else if (kind == "distance") {
			ScreenObjEntry &a = fixture.screenObjTable[0], &b = fixture.screenObjTable[1];
			a.xPos = CETestCLI::intField(entry, "x", 0);
			a.yPos = CETestCLI::intField(entry, "y", 0);
			a.xSize = CETestCLI::intField(entry, "width", 10);
			b.xPos = CETestCLI::intField(entry, "x2", 0);
			b.yPos = CETestCLI::intField(entry, "y2", 0);
			b.xSize = CETestCLI::intField(entry, "width2", 10);
			if (CETestCLI::intField(entry, "drawn", 0)) {
				a.flags |= fDrawn;
				b.flags |= fDrawn;
			}
			byte operands[] = {0, 1, 20};
			cmdDistance(&fixture, this, operands);
			result["value"] = new JSONValue((long long)_game.vars[20]);
		} else if (kind == "picture") {
			const int nr = CETestCLI::intField(entry, "resource");
			if (!isKQ2AtariST10() || cases->countChildren() != 1 || nr < 0 || nr > 255 || _game.dirPic[nr].offset == _EMPTY) {
				delete result["kind"];
				return fail("invalid_picture_fixture");
			}
			AgiDir directory = _game.dirPic[nr]; // Loader length updates stay local.
			byte *data = _loader->loadVolumeResource(&directory);
			if (!data) {
				delete result["kind"];
				return fail("picture_fixture_load_failed");
			}
			Array<byte> visual, priority;
			visual.resize(SCRIPT_WIDTH * SCRIPT_HEIGHT);
			priority.resize(SCRIPT_WIDTH * SCRIPT_HEIGHT);
			for (int y = 0; y < SCRIPT_HEIGHT; ++y)
				for (int x = 0; x < SCRIPT_WIDTH; ++x) {
					visual[y * SCRIPT_WIDTH + x] = _gfx->getColor(x, y);
					priority[y * SCRIPT_WIDTH + x] = _gfx->getPriority(x, y);
				}
			// This production buffer decoder does not touch the image stack,
			// current room's picture object or display framebuffer.
			PictureMgr picture(this, _gfx);
			picture.decodePictureFromBuffer(data, directory.len, true);
			free(data);
			String visualHex, priorityHex;
			const char *hex = "0123456789abcdef";
			for (int y = 0; y < SCRIPT_HEIGHT; ++y)
				for (int x = 0; x < SCRIPT_WIDTH; ++x) {
					const byte v = _gfx->getColor(x, y), p = _gfx->getPriority(x, y);
					visualHex += hex[v >> 4];
					visualHex += hex[v & 15];
					priorityHex += hex[p >> 4];
					priorityHex += hex[p & 15];
					_gfx->putPixel(x, y, GFX_SCREEN_MASK_VISUAL | GFX_SCREEN_MASK_PRIORITY,
								   visual[y * SCRIPT_WIDTH + x], priority[y * SCRIPT_WIDTH + x]);
				}
			result["visual"] = new JSONValue(visualHex);
			result["priority"] = new JSONValue(priorityHex);
		} else if (kind == "palette") {
			byte palette[16 * 3];
			_system->getPaletteManager()->grabPalette(palette, 0, 16);
			JSONArray rgb;
			for (byte color : palette)
				rgb.push_back(new JSONValue((long long)((color * 7 + 127) / 255)));
			result["rgb3"] = new JSONValue(rgb);
		} else if (kind == "room_entry") {
			ScreenObjEntry &obj = fixture.screenObjTable[0];
			obj.xPos = CETestCLI::intField(entry, "x", 100);
			obj.yPos = CETestCLI::intField(entry, "y", 100);
			obj.xSize = CETestCLI::intField(entry, "width", 6);
			positionForRoomEntry(&obj, CETestCLI::intField(entry, "border", 0), 36);
			result["x"] = new JSONValue((long long)obj.xPos);
			result["y"] = new JSONValue((long long)obj.yPos);
		} else if (kind == "speed") {
			_game.vars[20] = CETestCLI::intField(entry, "value", 0);
			byte operands[] = {20};
			cmdSetSpeed(&fixture, this, operands);
			result["value"] = new JSONValue((long long)_game.speedLevel);
		} else if (kind == "parser") {
			const String input = CETestCLI::stringField(entry, "input");
			Words words(*_words);
			words.parseUsingDictionary(input.c_str());
			JSONArray ids;
			JSONArray spellings;
			for (uint n = 0; n < words.getEgoWordCount(); ++n) {
				ids.push_back(new JSONValue((long long)words.getEgoWordId(n)));
				spellings.push_back(new JSONValue(String(words.getEgoWord(n))));
			}
			result["ids"] = new JSONValue(ids);
			result["words"] = new JSONValue(spellings);
			result["unknown"] = new JSONValue(words.getUnknownAtariWord());
			result["word_count"] = new JSONValue((long long)_game.vars[9]);
			result["accepted"] = new JSONValue(getFlag(VM_FLAG_ENTERED_CLI));
		}
		results.push_back(new JSONValue(result));
	}
	JSONObject response;
	response["ok"] = new JSONValue(true);
	response["results"] = new JSONValue(results);
	return new JSONValue(response);
}

} // namespace Agi
#endif
