# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile command eligibility dispatch with recording world/geometry boundaries.

Checks all four Amiga policies separately from the unchanged shared World path.
This is a source-function regression, not a game-route or renderer test.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

from test_macventure_amiga_contracts import extract_function

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--out', type=Path, required=True)
parser.add_argument('--cmake', type=Path, required=True)
parser.add_argument('--mutant', action='store_true')
parser.add_argument('--unsigned-target-mutant', action='store_true')
args = parser.parse_args()
repo = Path(__file__).resolve().parents[2]
engine = repo / 'engines/macventure/macventure.cpp'
signature = 'bool MacVentureEngine::isAmigaCommandSourceEligible('
if signature in engine.read_text() and not args.mutant:
    eligibility = extract_function(engine, signature)
else:
    # The pre-correction dispatch goes directly to this same shared predicate.
    eligibility = ('bool MacVentureEngine::isAmigaCommandSourceEligible(ObjID object) '
                   '{ return _world->isObjActive(object); }')
if args.unsigned_target_mutant:
    eligibility = eligibility.replace('_destObject < 0x8000 && ', '')
readiness = extract_function(engine, 'void MacVentureEngine::refreshReady(')
position = extract_function(engine, 'bool MacVentureEngine::isAmigaMovePositionAllowed(')
geometry = extract_function(repo / 'engines/macventure/amiga_geometry.h',
                            'inline bool amigaMoveLeadingCoordinates(')
shared = extract_function(repo / 'engines/macventure/world.cpp',
                          'bool MacVenture::World::isObjActive(')
shared = shared.replace('MacVenture::World::', 'World::')
cpp = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <algorithm>
#include <vector>
#define MAX std::max
#define MIN std::min
using int16=int16_t;using uint16=uint16_t;using ObjID=unsigned;using ControlAction=unsigned;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
namespace Common {
struct Point {int16 x=0,y=0;};
struct Rect {int left=0,top=0,right=0,bottom=0;Rect(){}Rect(int w,int h):right(w),bottom(h){}Rect(int l,int t,int r,int b):left(l),top(t),right(r),bottom(b){}};
}
constexpr int kStartOrResume=1,kMoveObject=5,kAttrParentObject=0,kScreenWidth=320,kScreenHeight=200;
inline int16 amigaSignedWord(uint16 x){return x<=32767?int16(x):int16(int(x)-65536);}
GEOMETRY
bool translatedRectIntersects(Common::Rect object,Common::Point delta,Common::Rect view){
 return object.right>object.left&&object.bottom>object.top&&object.left+delta.x<view.right&&object.right+delta.x>view.left&&object.top+delta.y<view.bottom&&object.bottom+delta.y>view.top;
}
struct AmigaObjectBounds {int16 left=-500,top=-500,right=-480,bottom=-480;};
struct AmigaGui {AmigaObjectBounds bounds;AmigaObjectBounds getObjectBounds(ObjID){return bounds;}};
struct MacVentureEngine;
struct World {
 MacVentureEngine *_engine;
 bool sourceActive=true,targetActive=true,draggable=true;
 unsigned getAncestor(unsigned object){return (object==2?sourceActive:targetActive)?1:0;}
 unsigned getObjAttr(unsigned,int){return 5;}
 bool isObjDraggable(unsigned){return draggable;}
 bool isObjActive(ObjID);
};
struct MacVentureEngine {
 World world{this};World *_world=&world;
 bool amiga=true,shadowgate=true,dv2=false,dv=false,ui=false;
 AmigaGui gui;AmigaGui *_gui=&gui;
 unsigned _executingControl=kMoveObject,_destObject=5,involved=2,_selectedControl=8;
 bool _cmdReady=false;std::vector<unsigned> _currentSelection;
 void refreshReady();unsigned getInvolvedObjects(){return involved;}
 Common::Point _deltaPoint;
 int16 &left=gui.bounds.left,&top=gui.bounds.top;
 bool isAmiga(){return amiga;}bool isShadowgate(){return shadowgate;}bool isDejaVu2(){return dv2;}bool isDejaVu(){return dv;}bool isUninvited(){return ui;}
 unsigned getDestObject(){return _destObject;}unsigned getExecutingControl(){return _executingControl;}
 Common::Point getDeltaPoint(){return _deltaPoint;}
 unsigned getInvolvedObjects(unsigned){return involved;}
 Common::Rect getObjBounds(unsigned){auto b=gui.bounds;return Common::Rect(b.left,b.top,b.right,b.bottom);}
 bool isAmigaMovePositionAllowed(ObjID,Common::Point);
 bool isAmigaCommandSourceEligible(ObjID);
};
SHARED
POSITION
ELIGIBILITY
READINESS
int main(){
 MacVentureEngine e;
 CHECK(e.isAmigaCommandSourceEligible(2));
 e.left=158;e.top=99;CHECK(!e.isAmigaCommandSourceEligible(2));
 e.left=157;e.top=100;CHECK(!e.isAmigaCommandSourceEligible(2));
 e.top=99;CHECK(e.isAmigaCommandSourceEligible(2));
 e.left=32760;e._deltaPoint.x=16;CHECK(e.isAmigaCommandSourceEligible(2));
 e.world.sourceActive=false;CHECK(!e.isAmigaCommandSourceEligible(2));e.world.sourceActive=true;
 e.world.targetActive=false;CHECK(!e.isAmigaCommandSourceEligible(2));e.world.targetActive=true;
 e.world.draggable=false;CHECK(!e.isAmigaCommandSourceEligible(2));e.world.draggable=true;
 e.left=-500;e.top=-500;e._deltaPoint.x=0;
 e.amiga=false;CHECK(!e.isAmigaCommandSourceEligible(2));
 e.amiga=true;e.shadowgate=false;e.dv=true;CHECK(!e.isAmigaCommandSourceEligible(2));
 e.dv=false;e.dv2=true;CHECK(e.isAmigaCommandSourceEligible(2));
 e.shadowgate=true;e.dv2=false;e._destObject=7;CHECK(e.isAmigaCommandSourceEligible(2));
 e._destObject=5;e._executingControl=8;CHECK(e.isAmigaCommandSourceEligible(2));
 e.world.targetActive=false;
 for(unsigned reason:{0xffff,0xfffc,0xfffb,0xfff7}){
  e._destObject=reason;CHECK(e.isAmigaCommandSourceEligible(2));
 }
 e.world.targetActive=true;e._destObject=5;
 for(bool legacy:{true,false}){
  e._executingControl=kMoveObject;e.shadowgate=false;e.dv2=false;e.dv=legacy;e.ui=!legacy;
  e.gui.bounds={158,20,178,40};CHECK(!e.isAmigaCommandSourceEligible(2));
  e.gui.bounds={10,100,30,120};CHECK(!e.isAmigaCommandSourceEligible(2));
  e.gui.bounds={-10,20,4,40};CHECK(!e.isAmigaCommandSourceEligible(2));
  e.gui.bounds={10,-10,30,10};CHECK(!e.isAmigaCommandSourceEligible(2));
  e.gui.bounds={-10,20,5,40};CHECK(e.isAmigaCommandSourceEligible(2));
  e.gui.bounds={10,-10,30,11};CHECK(e.isAmigaCommandSourceEligible(2));
  e.gui.bounds={10,20,30,40};CHECK(e.isAmigaCommandSourceEligible(2));
 }
 for(int title=0;title<4;++title){
  MacVentureEngine e;e.dv=title==0;e.dv2=title==1;e.shadowgate=title==2;e.ui=title==3;
  e._destObject=0;e._currentSelection={2};e.refreshReady();
  CHECK(e._destObject==0xffff&&!e._cmdReady);
  e._currentSelection.clear();e.refreshReady();CHECK(!e._destObject&&!e._cmdReady);
  e._cmdReady=true;e.refreshReady();CHECK(e._cmdReady);
  e._cmdReady=false;e._destObject=5;e.refreshReady();CHECK(e._cmdReady);
 }
 MacVentureEngine mac;mac.amiga=false;mac.dv2=false;mac._destObject=0;mac._currentSelection={2};
 mac.refreshReady();CHECK(!mac._destObject&&!mac._cmdReady);
 std::puts("PASS: four Amiga command eligibility policies; ancestry, signed bounds and Macintosh isolation");
}
'''.replace('GEOMETRY', geometry).replace('SHARED', shared).replace('ELIGIBILITY', eligibility).replace('POSITION', position).replace('READINESS', readiness)
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)
(out / 'probe.cpp').write_text(cpp)
(out / 'CMakeLists.txt').write_text(
    'cmake_minimum_required(VERSION 3.16)\nproject(command_eligibility LANGUAGES CXX)\n'
    'add_executable(probe probe.cpp)\ntarget_compile_features(probe PRIVATE cxx_std_14)\n')
subprocess.run([str(args.cmake), '-S', str(out), '-B', str(out / 'build'),
                '-G', 'Visual Studio 17 2022', '-A', 'x64'], check=True)
subprocess.run([str(args.cmake), '--build', str(out / 'build'), '--config', 'Release'], check=True)
result = subprocess.run([str(out / 'build/Release/probe.exe')], capture_output=True, text=True)
(out / 'result.json').write_text(json.dumps({'exit_code': result.returncode,
    'mutant': args.mutant, 'stdout': result.stdout, 'stderr': result.stderr,
    'unsigned_target_mutant': args.unsigned_target_mutant,
    'source_sha256': hashlib.sha256(engine.read_bytes()).hexdigest(),
    'compiled_functions': {name: hashlib.sha256(body.encode()).hexdigest()
                           for name, body in [('eligibility', eligibility), ('position', position),
                                              ('shared', shared), ('geometry', geometry), ('readiness', readiness)]},
    'scope': 'Extracted CE eligibility and shared World predicate, recording ancestry and geometry; no runtime fidelity claim.'}, indent=2))
print(result.stdout, result.stderr)
result.check_returncode()
