# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile named production functions against recording ownership boundaries.

These are bounded source-function regressions, not whole-engine runtime or
original-interpreter equivalence tests. No proprietary resources are included.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def extract_function(path, signature):
    source = path.read_text()
    begin = source.index(signature)
    opening = source.index('{', begin)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[begin:end]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    engine = repo / 'engines/macventure'
    specifications = [('script.cpp', 'void ScriptEngine::opceVERS('),
                      ('world.cpp', 'bool World::isValidParentChange('),
                      ('world.cpp', 'void World::setObjAttr('),
                      ('image.cpp', 'void ImageAsset::decodePPIC(ObjID'),
                      ('macventure.cpp', 'void MacVentureEngine::enqueueObject(')]
    functions = [extract_function(engine / name, signature) for name, signature in specifications]
    queue_ids = extract_function(engine / 'macventure.h', 'enum ObjectQueueID') + ';'
    harness = r'''
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <vector>
using byte = uint8_t; using uint = unsigned; using uint16 = uint16_t;
using uint32 = uint32_t; using ObjID = uint32; using Attribute = uint16;
#define debugC(...) ((void)0)
template<class... Args> void error(const char *, Args...) { throw std::runtime_error("expected error"); }
template<class... Args> void warning(const char *, Args...) {}
namespace Common {
template<class T> using Array = std::vector<T>;
struct SeekableReadStream {
    uint id; std::vector<byte> bytes;
    uint16 readUint16BE() { assert(bytes.size() >= 2); return uint16(bytes[0] * 256 + bytes[1]); }
};
}
namespace MacVenture {
constexpr uint kAttrOtherDoor = 12, kAttrParentObject = 0;
QUEUE_IDENTIFIERS
constexpr uint kAttrPosX = 1, kAttrPosY = 2, kAttrExitX = 9, kAttrExitY = 10;
constexpr uint kAttrHiddenExit = 11, kAttrInvisible = 3, kAttrUnclickable = 4;
struct QueuedObject {
    uint id, target, object, parent, x, y, exitx, exity;
    bool hidden, offscreen, invisible;
};
struct World;
struct Settings { std::vector<uint> _attrIndices, _attrShifts; std::vector<uint16> _attrMasks; };
struct MacVentureEngine {
    bool amiga = true, dejaVu = true; uint changes = 0, notifications = 0;
    World *_world = nullptr; std::vector<QueuedObject> _objQueue; Settings settings;
    bool isAmiga() const { return amiga; }
    bool isDejaVu() const { return dejaVu; }
    Settings &getGlobalSettings() { return settings; }
    bool isObjEnqueued(ObjID id) const {
        for (const auto &entry : _objQueue)
            if (entry.id == kUpdateObject && entry.object == id) return true;
        return false;
    }
    void enqueueObject(ObjectQueueID type, ObjID id, ObjID target = 0);
    void gameChanged() { ++changes; }
    void checkDejaVuAchievementObjectChange(ObjID, uint32, Attribute, Attribute) { ++notifications; }
};
struct EngineState { std::vector<uint16> words; void push(uint16 word) { words.push_back(word); } };
struct EngineFrame {};
struct ScriptEngine {
    MacVentureEngine *_engine;
    void opceVERS(EngineState *, EngineFrame *);
};
struct RecordingSave {
    Attribute word = 0x5a5a; uint writes = 0;
    std::vector<ObjID> parents;
    Attribute getAttr(ObjID obj, uint32 index) const {
        return !parents.empty() && index == kAttrParentObject ? Attribute(parents.at(obj)) : word;
    }
    void setAttr(uint32, ObjID, Attribute value) { word = value; ++writes; }
};
struct World {
    MacVentureEngine *_engine; RecordingSave *_saveGame; uint parentWrites = 0;
    Common::Array<ObjID> _relations;
    bool isValidParentChange(ObjID, ObjID) const;
    Attribute getObjAttr(ObjID, uint32) const { return _saveGame->word; }
    void setParent(ObjID, Attribute) { ++parentWrites; }
    void setObjAttr(ObjID, uint32, Attribute);
};
struct Container {
    bool amiga = true;
    std::vector<std::vector<byte>> items;
    bool isAmiga() const { return amiga; }
    uint getItemCount() const { return uint(items.size()); }
    uint32 getItemByteSize(uint id) const { assert(id < items.size()); return uint32(items[id].size()); }
    Common::SeekableReadStream *getItem(uint id) {
        assert(id < items.size()); return new Common::SeekableReadStream{id, items[id]};
    }
};
struct ImageAsset {
    Container *_container; uint decoded = 0, terminal = 0;
    void decodePPIC(ObjID, Common::Array<byte> &, uint &, uint &, uint &);
    void decodePPIC(Common::SeekableReadStream *stream, Common::Array<byte> &data,
                    uint &height, uint &width, uint &row) {
        ++decoded; terminal = stream->id; data = stream->bytes;
        height = 1; width = uint(data.size()); row = width; delete stream;
    }
};
PRODUCTION_FUNCTIONS
}
int main() {
    using namespace MacVenture;
    for (uint title = 0; title < 5; ++title) {
        MacVentureEngine engine; engine.amiga = title != 4; engine.dejaVu = title == 0;
        ScriptEngine script{&engine}; EngineState stack; EngineFrame frame;
        script.opceVERS(&stack, &frame);
        assert(stack.words.size() == 1 && stack.words.back() == (title == 4 ? 86 : title == 0 ? 3 : 4));
        engine.settings._attrIndices.assign(32, 0x82);
        engine.settings._attrShifts.assign(32, 0);
        engine.settings._attrMasks.assign(32, 0xffff);
        RecordingSave save; World world{&engine, &save}; engine._world = &world;
        if (title == 4) {
            bool rejected = false;
            try { world.setObjAttr(5, 8, 0); } catch (const std::runtime_error &) { rejected = true; }
            assert(rejected && engine._objQueue.empty());
        } else {
            world.setObjAttr(5, 8, 0); world.setObjAttr(5, 8, 0xffff);
            world.setObjAttr(5, 16, 0);
            assert(engine._objQueue.size() == 2 && engine._objQueue[0].object == 5 && engine._objQueue[1].object == 5);
            assert(!save.writes && save.word == 0x5a5a && !engine.changes && !engine.notifications);
            engine.settings._attrIndices[6] = 0;
            engine.settings._attrMasks[6] = 0x00f0;
            engine.settings._attrShifts[6] = 4;
            world.setObjAttr(5, 6, 3);
            assert(save.word == 0x5a3a && save.writes == 1 && engine.changes == 1);
            world.setObjAttr(5, 6, 3);
            assert(save.word == 0x5a3a && save.writes == 2 && engine.changes == 2);
        }
        engine._objQueue.clear(); save.word = 1;
        engine.enqueueObject(kUpdateObject, 5); save.word = 2;
        engine.enqueueObject(kUpdateObject, 5);
        assert(engine._objQueue.size() == (engine.amiga ? 2U : 1U));
        assert(engine._objQueue[0].x == 1 && engine._objQueue[0].parent == 1);
        if (engine.amiga) assert(engine._objQueue[1].x == 2 && engine._objQueue[1].parent == 2);
    }
    for (uint test = 0; test < 6; ++test) {
        Container container;
        switch (test) {
        case 0: container.items = {{0, 1}, {0, 2}, {7, 8, 9}}; break;
        case 1: container.items = {{0, 0}}; break;
        case 2: container.items = {{0, 1}, {0, 0}}; break;
        case 3: container.items = {{0, 9}}; break;
        case 4: container.items = {{}}; break;
        case 5: container.items = {{1}}; break;
        }
        ImageAsset image{&container}; Common::Array<byte> data{42}; uint h = 9, w = 9, row = 9;
        image.decodePPIC(ObjID(0), data, h, w, row);
        if (!test) {
            assert(image.decoded == 1 && image.terminal == 2 && data == std::vector<byte>({7, 8, 9}));
            assert(h == 1 && w == 3 && row == 3);
        } else assert(!image.decoded && data.empty() && !h && !w && !row);
    }
    Container mac; mac.amiga = false; mac.items = {{0, 1}, {7, 8, 9}};
    ImageAsset image{&mac}; Common::Array<byte> data; uint h = 0, w = 0, row = 0;
    image.decodePPIC(ObjID(0), data, h, w, row);
    assert(image.decoded == 1 && image.terminal == 1 && data == std::vector<byte>({7, 8, 9}));
    for (bool amiga : {false, true}) {
        MacVentureEngine engine; engine.amiga = amiga;
        engine.settings._attrIndices.assign(32, 0);
        engine.settings._attrShifts.assign(32, 0);
        engine.settings._attrMasks.assign(32, 0xffff);
        RecordingSave save; save.parents = {0, 0, 1, 2};
        World world{&engine, &save}; engine._world = &world;
        world._relations.resize(8);
        assert(world.isValidParentChange(3, 0));
        assert(!world.isValidParentChange(1, 3));
        assert(!world.isValidParentChange(3, 3));
        assert(!world.isValidParentChange(4, 0));
        assert(!world.isValidParentChange(3, 4));
        world.setObjAttr(1, kAttrParentObject, 3);
        assert(save.writes == (amiga ? 0U : 1U));
        assert(world.parentWrites == (amiga ? 0U : 1U));
        assert(engine.changes == (amiga ? 0U : 1U));
        assert(engine.notifications == (amiga ? 0U : 1U));
        assert(engine._objQueue.size() == (amiga ? 0U : 1U));
        engine._objQueue.clear(); save.writes = 0; world.parentWrites = 0;
        world.setObjAttr(3, kAttrParentObject, 0);
        assert(save.writes == 1 && world.parentWrites == 1 && engine._objQueue.size() == 1);
        engine._objQueue.clear();
        save.word = 7;
        engine.enqueueObject(kFocusWindow, 3);
        engine.enqueueObject(kFocusWindow, 65538);
        assert(engine._objQueue.size() == 2 && engine._objQueue.front().object == 3);
        assert(engine._objQueue.back().object == (amiga ? 2U : 65538U));
        assert(engine._objQueue.back().parent == (amiga ? 0U : 7U));
    }
    puts("PASS: platform versions, constant-store and parent-validation boundaries, alias ownership/bounds and copied snapshots; Macintosh guards");
}
'''.replace('PRODUCTION_FUNCTIONS', '\n'.join(functions)).replace('QUEUE_IDENTIFIERS', queue_ids)
    (out / 'probe.cpp').write_text(harness)
    (out / 'CMakeLists.txt').write_text(
        'cmake_minimum_required(VERSION 3.16)\n'
        'project(macventure_amiga_contracts LANGUAGES CXX)\n'
        'add_executable(probe probe.cpp)\n'
        'target_compile_features(probe PRIVATE cxx_std_11)\n')
    cmake = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe')
    subprocess.run([str(cmake), '-S', str(out), '-B', str(out / 'build'), '-G',
                    'Visual Studio 17 2022', '-A', 'x64'], check=True)
    subprocess.run([str(cmake), '--build', str(out / 'build'), '--config', 'Release'], check=True)
    result = subprocess.run([str(out / 'build/Release/probe.exe')], check=True, capture_output=True, text=True)
    receipt = {'result': 'PASS', 'gaps': ['G06', 'G19', 'G20'], 'stdout': result.stdout,
               'queue_identifiers_sha256': hashlib.sha256(queue_ids.encode()).hexdigest(),
               'source_sha256': {name: hashlib.sha256((engine / name).read_bytes()).hexdigest()
                                 for name, _ in specifications},
               'limits': 'Compiled production functions with recording boundaries; G19 queue integration remains G29. Not whole-engine runtime or original-equivalence qualification.'}
    (out / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print(result.stdout)


if __name__ == '__main__':
    main()
