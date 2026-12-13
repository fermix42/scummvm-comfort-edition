# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile actual VM/world dispatch functions with recording engine boundaries.

No proprietary resources or original execution; these checks isolate ownership,
ordering and stack contracts. Separate native CE checks cover host integration.
"""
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
    engine = repo / 'engines/macventure'
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    specs = [('script.cpp', 'bool ScriptEngine::execFrame('),
             ('script.cpp', 'bool ScriptEngine::resume('),
             ('script.cpp', 'void ScriptEngine::reset('),
             ('macventure.cpp', 'Common::String MacVentureEngine::getNoun('),
             ('script.cpp', 'void ScriptEngine::ope3UPOB('),
             ('script.cpp', 'void ScriptEngine::opccCHLD('),
             ('script.cpp', 'void ScriptEngine::opd5DLOG('),
             ('script.cpp', 'void ScriptEngine::opd6ACMD('),
             ('script.cpp', 'bool ScriptEngine::cancelPendingDialogResult('),
             ('world.cpp', 'Common::Array<ObjID> World::getChildren('),
             ('world.cpp', 'Common::Array<ObjID> World::getFamily('),
             ('world.cpp', 'void World::captureChildren('),
             ('world.cpp', 'void World::setParent('),
             ('macventure.cpp', 'void MacVentureEngine::activateScriptControl('),
             ('amiga_gui.cpp', 'void AmigaGui::setScriptControl('),
             ('amiga_gui.cpp', 'void AmigaGui::clearControls(')]
    functions = [extract_function(engine / name, signature) for name, signature in specs]
    ending_signature = 'bool isSessionEnding() const'
    ending_function = extract_function(engine / 'macventure.h', ending_signature)
    harness = r'''
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <list>
#include <vector>
#include <stdexcept>
#include <string>
#define ARRAYSIZE(a) (sizeof(a) / sizeof((a)[0]))
using uint = unsigned; using uint16 = uint16_t; using uint32 = uint32_t;
using int16 = int16_t; using ObjID = uint32; using ControlAction = uint16;
#define debugC(...) ((void)0)
template<class... T> void error(const char *, T...) { throw std::runtime_error("unexpected bounds"); }
namespace Common {
using String = std::string;
template<class T> struct Array : std::vector<T> {
    using std::vector<T>::vector; using std::vector<T>::push_back;
    void push_back(const Array &other) { this->insert(this->end(), other.begin(), other.end()); }
};
}
namespace MacVenture {
constexpr uint kAttrParentObject = 0;
enum GameState { kGameStatePlaying, kGameStateQuitting };
struct EngineState {
    std::vector<int16> words;
    void push(int16 value) { words.push_back(value); }
    int16 pop() { assert(!words.empty()); auto value = words.back(); words.pop_back(); return value; }
    uint size() const { return uint(words.size()); }
    void poke(uint offset, int16 value) { assert(offset < size()); words[size() - 1 - offset] = value; }
};
struct EngineFrame {
    ControlAction action = 0; ObjID src = 0, dest = 0;
    EngineState state; uint32 familyIdx = 0; Common::Array<ObjID> family;
    struct Saved { uint16 rank, func; }; std::vector<Saved> saves;
    bool haltedInFirst = false, haltedInFamily = false, haltedInSaves = false;
};
struct AmigaGui {
    uint16 _scriptControl = 0; bool _scriptControlSet = false; uint redraws = 0;
    void markRedraw() { ++redraws; }
    void setScriptControl(uint16); void clearControls();
};
struct StringTable { Common::String getString(ObjID id) { return "mac" + std::to_string(id); } };
struct World;
struct MacVentureEngine {
    bool amiga = true, uninvited = false, breadth = true;
    GameState _gameState = kGameStatePlaying;
    bool quitRequested = false;
    bool shouldQuit() const { return quitRequested; }
    SESSION_ENDING_FUNCTION
    uint prepared = 0, events = 0; ControlAction selected = 7;
    AmigaGui *_gui = nullptr; World *world = nullptr;
    StringTable *_decodingIndirectArticles = nullptr;
    Common::String getNoun(ObjID);
    bool isAmiga() const { return amiga; }
    bool isUninvited() const { return uninvited; }
    bool usesBreadthFirstChildren() const { return breadth; }
    void preparedToRun() { ++prepared; }
    void selectControl(ControlAction value) { selected = value; ++events; }
    void activateScriptControl(ControlAction);
    bool showTextEntry(int16, ObjID, ObjID) { return true; }
    int getOverlapPercent(ObjID, ObjID);
};
struct Save {
    std::vector<ObjID> parent;
    ObjID getAttr(ObjID obj, uint) const { return parent.at(obj); }
};
struct World {
    MacVentureEngine *_engine; Save *_saveGame;
    Common::Array<ObjID> _relations;
    std::vector<ObjID> writes; uint updates = 0, familyReads = 0;
    ObjID getObjAttr(ObjID obj, uint) { return _saveGame->parent.at(obj); }
    void updateObj(ObjID) { ++updates; }
    Common::Array<ObjID> getChildren(ObjID, bool);
    Common::Array<ObjID> getFamily(ObjID, bool);
    void captureChildren(ObjID); void setParent(ObjID, ObjID);
    void setObjAttr(ObjID child, uint, ObjID parent) {
        setParent(child, parent); _saveGame->parent[child] = parent; writes.push_back(child);
    }
};
int MacVentureEngine::getOverlapPercent(ObjID obj, ObjID) {
    return obj == 3 && world->writes.empty() ? 39 : 40;
}
struct ScriptEngine {
    MacVentureEngine *_engine; World *_world;
    std::list<EngineFrame> _frames;
    std::vector<ObjID> loaded; uint resumes = 0;
    ObjID pauseId = 999; bool pauseOnce = true, _scriptFailed = false;
    ObjID endOnLoad = 999;
    bool endOnResume = false, pauseOnResume = false, quitOnEnd = false;
    void endSession() {
        if (quitOnEnd) _engine->quitRequested = true;
        else _engine->_gameState = kGameStateQuitting;
    }
    bool loadScript(EngineFrame *, ObjID id) {
        loaded.push_back(id);
        if (id == endOnLoad) endSession();
        if (pauseOnce && id == pauseId) { pauseOnce = false; return true; }
        return false;
    }
    bool resumeFunc(EngineFrame *) {
        ++resumes;
        if (endOnResume) endSession();
        return pauseOnResume;
    }
    bool execFrame(bool); bool resume(bool); void reset(); bool cancelPendingDialogResult();
    std::vector<int> _diagnosticTexts, _diagnosticCalls;
    void ope3UPOB(EngineState *, EngineFrame *);
    void opccCHLD(EngineState *, EngineFrame *);
    void opd5DLOG(EngineState *, EngineFrame *);
    void opd6ACMD(EngineState *, EngineFrame *);
};
PRODUCTION_FUNCTIONS
}
int main() {
    using namespace MacVenture;
    for (bool amiga : {false, true}) {
        MacVentureEngine engine; engine.amiga = amiga;
        StringTable table; engine._decodingIndirectArticles = &table;
        assert(engine.getNoun(4) == (amiga ? "zipnick" : "mac4"));
        if (amiga) assert(engine.getNoun(5).empty());
        Save save; save.parent = {0, 5, 5, 5, 5, 0, 2, 3};
        World world{&engine, &save}; world._relations.resize(16); engine.world = &world;
        world._relations[0] = 5; world._relations[10] = 1;
        world._relations[3] = 2; world._relations[5] = 3; world._relations[7] = 4;
        world._relations[4] = 6; world._relations[6] = 7;
        engine.breadth = true;
        assert(world.getChildren(5, false) == Common::Array<ObjID>({1, 2, 3, 4, 6, 7}));
        assert(world.getChildren(5, true) == Common::Array<ObjID>({1, 2, 3, 4}));
        assert(world.getChildren(0, false) == Common::Array<ObjID>({5, 1, 2, 3, 4, 6, 7}));
        engine.breadth = false;
        assert(world.getChildren(5, false) == Common::Array<ObjID>({1, 2, 6, 3, 7, 4}));
        ScriptEngine script{&engine, &world}; EngineState stack; EngineFrame frame;
        stack.push(5); stack.push(1); script.opccCHLD(&stack, &frame);
        assert(stack.words == std::vector<int16>({1, 2, 3, 4, 4}));
        stack.words = {123, 7}; engine.uninvited = true;
        script.ope3UPOB(&stack, &frame);
        assert(stack.words == (amiga ? std::vector<int16>{123, 7} : std::vector<int16>{123}));
        assert(world.updates == (amiga ? 0U : 1U));
        stack.words = {55}; script.opd5DLOG(&stack, &frame);
        assert(stack.words == std::vector<int16>{amiga ? int16(1) : int16(255)});
        script._frames.emplace_back(); script._frames.front().state = stack;
        assert(script.cancelPendingDialogResult());
        assert(script._frames.front().state.words == std::vector<int16>{0});
        AmigaGui gui; engine._gui = &gui;
        for (uint16 id : {uint16(7), uint16(16), uint16(65535)}) {
            stack.words = {int16(id)}; script.opd6ACMD(&stack, &frame);
            assert(stack.words.empty());
            if (amiga) assert(gui._scriptControlSet && gui._scriptControl == id && engine.events == 0 && engine.selected == 7);
            else assert(engine.selected == id);
        }
        gui.clearControls(); assert(!gui._scriptControlSet);
        world.setParent(2, 5);
        assert(world.getChildren(5, true) == Common::Array<ObjID>({1, 2, 3, 4}));
        world.captureChildren(1);
        assert(world.writes == (amiga ? std::vector<ObjID>{2, 3, 4} : std::vector<ObjID>{4, 2}));
        assert(world.getChildren(1, true) == (amiga ? Common::Array<ObjID>{2, 3, 4} : Common::Array<ObjID>{2, 4}));
    }
    for (uint mutation = 0; mutation < 6; ++mutation) {
        const bool amiga = mutation != 0;
        MacVentureEngine engine; engine.amiga = amiga; engine.breadth = true;
        Save save; save.parent = {0, 5, 5, 5, 5, 0, 0};
        World world{&engine, &save}; engine.world = &world; world._relations.resize(14);
        world._relations[0] = 5; world._relations[10] = 1; world._relations[11] = 6;
        world._relations[3] = 2; world._relations[5] = 3; world._relations[7] = 4;
        ScriptEngine script{&engine, &world}; script.pauseId = 2; script._frames.emplace_back();
        assert(script.execFrame(true));
        assert(script.loaded == std::vector<ObjID>({0, 5, 1, 2}));
        // Shrink/relocate the live family while its currently running script waits.
        if (mutation < 2) { save.parent[1] = 6; world._relations[12] = 0; }
        else if (mutation == 2) { world.setObjAttr(2, 0, 6); }
        else if (mutation == 3) { world.setObjAttr(3, 0, 6); }
        else if (mutation == 5) { world.setObjAttr(6, 0, 5); }
        // mutation 4 leaves the original topology unchanged.
        script._frames.front().saves.push_back({5, 99});
        assert(!script.execFrame(false));
        if (amiga) assert(script.resumes == 1 && script.loaded == std::vector<ObjID>({0, 5, 1, 2, 3, 4, 99}));
        else assert(script.resumes == 0 && script.loaded == std::vector<ObjID>({0, 5, 1, 2, 99}));
        assert(script._frames.empty());
        script._frames.emplace_back(); script._frames.front().family = {2, 3, 4};
        script.reset(); assert(script._frames.empty() && !script.resume(false));
    }
    // Exercise the actual resume boundary before dispatch, after a yielding
    // load/resume, and after a completed frame with another frame queued.
    for (bool amiga : {false, true}) {
        for (bool quitRequested : {false, true}) {
            for (uint phase = 0; phase < 4; ++phase) {
                for (bool ending : {false, true}) {
                    MacVentureEngine engine; engine.amiga = amiga;
                    assert(!engine.isSessionEnding());
                    Save save; save.parent = {0, 0};
                    World world{&engine, &save}; engine.world = &world;
                    world._relations.resize(4); world._relations[0] = 1;
                    ScriptEngine script{&engine, &world};
                    script.quitOnEnd = quitRequested;
                    script.pauseId = 0;
                    script._frames.emplace_back();
                    script._frames.front().state.words = {123};
                    script._frames.emplace_back();
                    script._frames.back().state.words = {456};
                    script._frames.back().haltedInFirst = true;
                    if (phase >= 2) {
                        assert(script.resume(true));
                        assert(script._frames.size() == 2 && engine.prepared == 1);
                        script.loaded.clear();
                        script.pauseOnResume = phase == 2;
                    }
                    if (ending) {
                        if (phase == 0) script.endSession();
                        else if (phase == 1) script.endOnLoad = 0;
                        else script.endOnResume = true;
                    }
                    const bool halted = script.resume(phase < 2);
                    assert(engine.isSessionEnding() == ending);
                    if (ending && amiga) {
                        assert(!halted && script._frames.empty());
                        if (phase == 0) {
                            assert(script.loaded.empty() && !script.resumes && !engine.prepared);
                        } else if (phase == 1) {
                            assert(script.loaded == std::vector<ObjID>{0} && !script.resumes);
                        } else {
                            assert(script.resumes == 1);
                            assert(script.loaded == (phase == 2 ? std::vector<ObjID>{} : std::vector<ObjID>{0, 1}));
                        }
                    } else if (phase < 3) {
                        assert(halted && script._frames.size() == 2);
                        assert(script._frames.front().state.words == std::vector<int16>{123});
                        assert(script._frames.back().state.words == std::vector<int16>{456});
                        assert(script.loaded == (phase == 2 ? std::vector<ObjID>{} : std::vector<ObjID>{0}));
                    } else {
                        assert(!halted && script._frames.empty() && script.resumes == 2);
                        assert(script.loaded == std::vector<ObjID>({0, 1, 0, 1}));
                    }
                }
            }
        }
    }
    puts("PASS: traversal/CC stack, immediate capture/order, retained family across wait, D5/D6/E3, ending/non-ending resume and Macintosh guards");
}
'''.replace('PRODUCTION_FUNCTIONS', '\n'.join(functions)).replace('SESSION_ENDING_FUNCTION', ending_function)
    (out / 'probe.cpp').write_text(harness)
    (out / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(amiga_dispatch LANGUAGES CXX)\nadd_executable(probe probe.cpp)\ntarget_compile_features(probe PRIVATE cxx_std_11)\n')
    cmake = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe')
    subprocess.run([str(cmake), '-S', str(out), '-B', str(out / 'build'), '-G', 'Visual Studio 17 2022', '-A', 'x64'], check=True)
    subprocess.run([str(cmake), '--build', str(out / 'build'), '--config', 'Release'], check=True)
    result = subprocess.run([str(out / 'build/Release/probe.exe')], capture_output=True, text=True, check=True)
    (out / 'receipt.json').write_text(json.dumps({
        'result': 'PASS', 'gaps': ['G10', 'G13', 'G14', 'G15', 'G26', 'G37', 'G41'], 'stdout': result.stdout,
        'functions': {signature: hashlib.sha256(body.encode()).hexdigest() for (_, signature), body in zip(specs, functions)},
        'session_ending_function': hashlib.sha256(ending_function.encode()).hexdigest(),
        'limits': 'Compiled production functions with recording boundaries. Does not establish native rendering/overlap geometry, actual dialog input or full engine/reference equivalence.'
    }, indent=2) + '\n')
    print(result.stdout)


if __name__ == '__main__':
    main()
