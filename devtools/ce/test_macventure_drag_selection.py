#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the production drag selector against a recording engine.

Distinguishes missed hits and changed targets from retained group selections.
This component check does not establish original-interpreter equivalence.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--source', type=Path)
    parser.add_argument('--expect-failure', action='store_true')
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    source = args.source or repo / 'engines/macventure/gui.cpp'
    text = source.read_text(encoding='utf-8')
    start = text.index('void Gui::selectDraggable(')
    end = text.index('\nvoid Gui::handleDragRelease(', start)
    function = text[start:end]
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    harness = r'''
#include <cstdio>
#include <vector>
namespace Common {
template<class T> using Array = std::vector<T>;
struct Point {
    int x, y;
    Point(int a = 0, int b = 0) : x(a), y(b) {}
    Point operator-(Point p) const { return Point(x - p.x, y - p.y); }
    Point operator+(Point p) const { return Point(x + p.x, y + p.y); }
};
}
namespace Graphics { struct ManagedSurface {}; }
using ObjID = unsigned short;
using WindowReference = unsigned short;
struct DraggedObj {
    ObjID id;
    Common::Point pos, mouseOffset, startPos;
    WindowReference startWin;
    bool hasMoved;
};
struct Engine {
    Common::Array<ObjID> selection;
    bool isObjClickable(ObjID id) { return id != 9; }
    bool isObjDraggable(ObjID id) { return id != 8; }
    Common::Array<ObjID> &getSelectedObjects() { return selection; }
    Common::Point getObjPosition(ObjID id) { return Common::Point(id * 10, id); }
};
struct Gui {
    Engine *_engine;
    Common::Array<DraggedObj> _draggedObjects;
    Common::Array<Graphics::ManagedSurface> _draggedSurfaces;
    Common::Point getGlobalScrolledSurfacePosition(WindowReference) {
        return Common::Point(120, 80);
    }
    void selectDraggable(ObjID, WindowReference, Common::Point);
};
PRODUCTION_FUNCTION
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)
int main() {
    Engine engine;
    Gui gui{&engine, {}, {}};
    const auto reset = [&]() { gui._draggedObjects.clear(); gui._draggedSurfaces.clear(); };
    gui.selectDraggable(0, 129, {140, 100});
    CHECK(gui._draggedObjects.empty());
    engine.selection = {3};
    gui.selectDraggable(0, 129, {140, 100});
    CHECK(gui._draggedObjects.empty() && engine.selection == Common::Array<ObjID>{3});
    gui.selectDraggable(4, 129, {140, 100});
    CHECK(gui._draggedObjects.size() == 1 && gui._draggedObjects[0].id == 4);
    CHECK(gui._draggedSurfaces.size() == 1 && engine.selection.empty());
    const auto &drag = gui._draggedObjects[0];
    CHECK(drag.startWin == 129 && !drag.hasMoved);
    CHECK(drag.mouseOffset.x == 20 && drag.mouseOffset.y == -16);
    CHECK(drag.startPos.x == 160 && drag.startPos.y == 84);
    reset();
    engine.selection = {5, 6};
    gui.selectDraggable(4, 129, {140, 100});
    CHECK(gui._draggedObjects.size() == 1 && gui._draggedObjects[0].id == 4);
    reset();
    engine.selection = {4, 5};
    gui.selectDraggable(4, 129, {140, 100});
    CHECK(gui._draggedObjects.size() == 2);
    CHECK(gui._draggedObjects[0].id == 4 && gui._draggedObjects[1].id == 5);
    gui.selectDraggable(6, 129, {140, 100});
    CHECK(gui._draggedObjects.size() == 2);
    reset();
    engine.selection = {3};
    gui.selectDraggable(8, 129, {140, 100});
    CHECK(gui._draggedObjects.empty());
    engine.selection = {3};
    gui.selectDraggable(9, 129, {140, 100});
    CHECK(gui._draggedObjects.empty() && engine.selection == Common::Array<ObjID>{3});
    reset();
    engine.selection.clear();
    gui.selectDraggable(4, 129, {140, 100});
    CHECK(gui._draggedObjects.size() == 1 && gui._draggedObjects[0].id == 4);
    std::puts("PASS: production drag selection, target changes, groups and coordinates");
}
'''.replace('PRODUCTION_FUNCTION', function)
    (out / 'drag.cpp').write_text(harness, encoding='utf-8')
    (out / 'CMakeLists.txt').write_text(
        'cmake_minimum_required(VERSION 3.16)\n'
        'project(macventure_drag_selection LANGUAGES CXX)\n'
        'add_executable(drag_selection drag.cpp)\n', encoding='utf-8')
    cmake = (Path(r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools') /
             'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe')
    commands = [[str(cmake), '-S', str(out), '-B', str(out / 'build'),
                 '-G', 'Visual Studio 17 2022', '-A', 'x64'],
                [str(cmake), '--build', str(out / 'build'), '--config', 'Release']]
    with (out / 'build.log').open('w', encoding='utf-8') as log:
        for command in commands:
            subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=True)
    result = subprocess.run([str(out / 'build/Release/drag_selection.exe')],
                            capture_output=True, text=True)
    print(result.stdout + result.stderr)
    receipt = {'exit_code': result.returncode, 'stdout': result.stdout,
               'stderr': result.stderr, 'function_sha256': hashlib.sha256(
                   function.encode()).hexdigest(), 'expected_failure': args.expect_failure}
    (out / 'receipt.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    if args.expect_failure:
        assert result.returncode == 1 and 'FAIL' in result.stderr
    else:
        assert result.returncode == 0 and 'PASS' in result.stdout


if __name__ == '__main__':
    main()
