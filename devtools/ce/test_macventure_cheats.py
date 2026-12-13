# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile production MacVenture cheat hooks and check platform and option boundaries."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

from test_macventure_amiga_contracts import extract_function


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    source = repo / 'engines/macventure/macventure.cpp'
    signatures = [
        'uint16 MacVentureEngine::clampGlobalValue(',
        'int16 MacVentureEngine::adjustGlobalValue(',
        'bool MacVentureEngine::shouldPreserveAmigaInitialTorch(',
        'int16 MacVentureEngine::adjustRandomValue(',
        'int16 MacVentureEngine::adjustQueuedScript(',
        'int16 MacVentureEngine::adjustScriptResult(',
        'uint MacVentureEngine::skipScriptCallStackPopCount(',
        'int MacVentureEngine::adjustWeekday(',
        'bool MacVentureEngine::shouldShowDejaVuTurnCounter(',
        'int MacVentureEngine::getDejaVuTurnCount(',
        'bool MacVentureEngine::shouldShowAmigaTurnCounter(',
        'int MacVentureEngine::getAmigaTurnCount(',
    ]
    functions = [extract_function(source, signature) for signature in signatures]
    text = source.read_text()
    start = text.index('enum {\n\tkDejaVuPoliceTimerGlobal')
    constants = text[start:text.index('\n};', start) + 3]
    harness = r'''
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <string>
using uint = unsigned; using uint16 = uint16_t; using uint32 = uint32_t;
using int16 = int16_t; using ObjID = uint32; using ControlAction = uint16;
struct Cheats {
    bool enabled = false;
    std::string key;
    bool shouldApplyCECheat(const char *name) const { return enabled && key == name; }
} AchMan;
namespace MacVenture {
CONSTANTS
static const uint32 kDejaVuTurnCounterGlobal = 4;
constexpr ControlAction kHit = 1, kMoveObject = 2;
struct World { int getGlobal(uint32 index) { assert(index == 4); return 123; } };
struct Description { const char *gameId = "deja_vu"; };
struct MacVentureEngine {
    bool amiga = false;
    Description description;
    Description *_gameDescription = &description;
    World world;
    World *_world = &world;
    bool isAmiga() const { return amiga; }
    bool isDejaVu() const { return !strcmp(description.gameId, "deja_vu"); }
    uint16 clampGlobalValue(uint32, uint16) const;
    int16 adjustGlobalValue(uint32, ControlAction, uint32, int16, int16) const;
    bool shouldPreserveAmigaInitialTorch(uint32, int16, int16, int16) const;
    int16 adjustRandomValue(uint32, int16, int16) const;
    int16 adjustQueuedScript(uint32) const;
    int16 adjustScriptResult(uint32, ControlAction, ObjID, ObjID, int16) const;
    uint skipScriptCallStackPopCount(uint32, int16) const;
    int adjustWeekday(int) const;
    bool shouldShowDejaVuTurnCounter() const;
    int getDejaVuTurnCount();
    bool shouldShowAmigaTurnCounter() const;
    int getAmigaTurnCount();
};
FUNCTIONS
}
int main() {
    using namespace MacVenture;
    for (bool amiga : {false, true}) {
        for (bool enabled : {false, true}) {
            MacVentureEngine engine; engine.amiga = amiga;
            engine.description.gameId = "shadowgate";
            AchMan.enabled = enabled;
            AchMan.key = "shadowgate_eternal_initial_torch";
            assert(engine.shouldPreserveAmigaInitialTorch(847, 846, 483, 64) == (amiga && enabled));
            assert(!engine.shouldPreserveAmigaInitialTorch(848, 846, 483, 64));
            assert(!engine.shouldPreserveAmigaInitialTorch(847, 845, 483, 64));
            assert(!engine.shouldPreserveAmigaInitialTorch(847, 846, 485, 65));
            assert(!engine.shouldPreserveAmigaInitialTorch(847, 846, 483, 65));
            AchMan.key = "shadowgate_turn_counter";
            assert(engine.shouldShowAmigaTurnCounter() == (amiga && enabled));
            assert(engine.getAmigaTurnCount() == (amiga ? 123 : 0));
            engine.description.gameId = "unknown";
            assert(!engine.shouldPreserveAmigaInitialTorch(847, 846, 483, 64));
            assert(!engine.shouldShowAmigaTurnCounter());
            assert(engine.getAmigaTurnCount() == 0);
            for (const char *game : {"uninvited", "deja_vu2"}) {
                engine.description.gameId = game;
                AchMan.key = std::string(game) + "_turn_counter";
                assert(engine.shouldShowAmigaTurnCounter() == (amiga && enabled));
                assert(engine.getAmigaTurnCount() == (amiga ? 123 : 0));
                AchMan.key = "shadowgate_turn_counter";
                assert(!engine.shouldShowAmigaTurnCounter());
            }
            engine.description.gameId = "uninvited";
            AchMan.key = "uninvited_disable_possession";
            assert(engine.skipScriptCallStackPopCount(1078, 1071) == (amiga && enabled ? 1u : 0u));
            assert(engine.skipScriptCallStackPopCount(1078, 1070) == 0);
            assert(engine.skipScriptCallStackPopCount(1077, 1071) == 0);
            engine.description.gameId = "shadowgate";
            assert(engine.skipScriptCallStackPopCount(1078, 1071) == 0);
        }
    }
    for (bool amiga : {false, true}) {
        MacVentureEngine engine; engine.amiga = amiga;
        const int slot = amiga ? 914 : 915, loss = amiga ? 913 : 914;
        const int alligator = amiga ? 956 : 970, gun = amiga ? 869 : 870;
        const int consume = amiga ? 662 : 663, move = amiga ? 769 : 771;
        const int mugger = amiga ? 883 : 884;
        for (bool enabled : {false, true}) {
            AchMan.enabled = enabled;
            AchMan.key = "deja_vu_freeze_police_timer";
            assert(engine.clampGlobalValue(6, 6) == (enabled ? 5 : 6));
            assert(engine.clampGlobalValue(6, 5) == 5);
            assert(engine.clampGlobalValue(7, 9) == 9);
            AchMan.key = "deja_vu_rig_slot_machine";
            assert(engine.adjustRandomValue(slot, 3, 2) == (enabled ? 1 : 2));
            assert(engine.adjustRandomValue(slot, 4, 2) == 2);
            assert(engine.adjustRandomValue(slot + 1, 3, 2) == 2);
            assert(engine.adjustQueuedScript(loss) == (enabled ? slot : loss));
            assert(engine.adjustQueuedScript(slot) == slot);
            AchMan.key = "deja_vu_no_alligators";
            assert(engine.adjustRandomValue(alligator, 2, 1) == (enabled ? 0 : 1));
            assert(engine.adjustRandomValue(alligator, 2, 0) == 0);
            assert(engine.adjustRandomValue(alligator, 3, 1) == 1);
            assert(engine.adjustRandomValue(alligator + 1, 2, 1) == 1);
            AchMan.key = "deja_vu_unlimited_ammo";
            assert(engine.skipScriptCallStackPopCount(gun, consume) == (enabled ? 4U : 0U));
            assert(engine.skipScriptCallStackPopCount(gun + 1, consume) == 0);
            assert(engine.skipScriptCallStackPopCount(gun, consume + 1) == 0);
            AchMan.key = "deja_vu_unlimited_inventory";
            assert(engine.adjustScriptResult(move, kMoveObject, 418, 389, 15) == (enabled ? 0 : 15));
            assert(engine.adjustScriptResult(move, kHit, 418, 389, 15) == 15);
            assert(engine.adjustScriptResult(move, kMoveObject, 418, 388, 15) == 15);
            assert(engine.adjustScriptResult(move, kMoveObject, 418, 389, 14) == 14);
            assert(engine.adjustScriptResult(move + 1, kMoveObject, 418, 389, 15) == 15);
            AchMan.key = "deja_vu_mugger_wont_kill";
            assert(engine.adjustGlobalValue(mugger, kHit, 24, 4, 5) == (enabled ? 4 : 5));
            assert(engine.adjustGlobalValue(mugger, kMoveObject, 24, 4, 5) == 5);
            assert(engine.adjustGlobalValue(mugger, kHit, 24, 3, 4) == 4);
            assert(engine.adjustGlobalValue(mugger + 1, kHit, 24, 4, 5) == 5);
            AchMan.key = "deja_vu_non_sunday";
            assert(engine.adjustWeekday(1) == (enabled ? 2 : 1));
            assert(engine.adjustWeekday(2) == 2);
            AchMan.key = "deja_vu_turn_counter";
            assert(engine.shouldShowDejaVuTurnCounter() == enabled);
            assert(engine.getDejaVuTurnCount() == 123);
        }
        AchMan.enabled = true;
        engine.description.gameId = "shadowgate";
        AchMan.key = "deja_vu_rig_slot_machine";
        assert(engine.adjustRandomValue(slot, 3, 2) == 2);
        assert(engine.adjustQueuedScript(loss) == loss);
        AchMan.key = "deja_vu_freeze_police_timer";
        assert(engine.clampGlobalValue(6, 6) == 6);
        AchMan.key = "deja_vu_no_alligators";
        assert(engine.adjustRandomValue(alligator, 2, 1) == 1);
        AchMan.key = "deja_vu_unlimited_ammo";
        assert(engine.skipScriptCallStackPopCount(gun, consume) == 0);
        AchMan.key = "deja_vu_unlimited_inventory";
        assert(engine.adjustScriptResult(move, kMoveObject, 418, 389, 15) == 15);
        AchMan.key = "deja_vu_mugger_wont_kill";
        assert(engine.adjustGlobalValue(mugger, kHit, 24, 4, 5) == 5);
        AchMan.key = "deja_vu_non_sunday";
        assert(engine.adjustWeekday(1) == 1);
        AchMan.key = "deja_vu_turn_counter";
        assert(!engine.shouldShowDejaVuTurnCounter());
        assert(engine.getDejaVuTurnCount() == 0);
    }
    puts("PASS: Macintosh and Amiga cheat hooks, disabled options and unrelated script/game guards");
}
'''.replace('CONSTANTS', constants).replace('FUNCTIONS', '\n'.join(functions))
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    (out / 'probe.cpp').write_text(harness)
    (out / 'CMakeLists.txt').write_text(
        'cmake_minimum_required(VERSION 3.16)\nproject(macventure_cheats LANGUAGES CXX)\n'
        'add_executable(probe probe.cpp)\ntarget_compile_features(probe PRIVATE cxx_std_11)\n')
    cmake = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe')
    subprocess.run([str(cmake), '-S', str(out), '-B', str(out / 'build'), '-G', 'Visual Studio 17 2022', '-A', 'x64'], check=True)
    subprocess.run([str(cmake), '--build', str(out / 'build'), '--config', 'Release'], check=True)
    result = subprocess.run([str(out / 'build/Release/probe.exe')], capture_output=True, text=True, check=True)
    (out / 'receipt.json').write_text(json.dumps({
        'result': 'PASS', 'stdout': result.stdout,
        'functions': {signature: hashlib.sha256(body.encode()).hexdigest() for signature, body in zip(signatures, functions)},
        'limits': 'Compiled production hooks with option/world boundaries; native gameplay and display require separate integration checks.'
    }, indent=2) + '\n')
    print(result.stdout)


if __name__ == '__main__':
    main()
