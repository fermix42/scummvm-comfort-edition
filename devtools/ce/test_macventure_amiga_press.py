# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile Amiga press/capture completion with actual selection-list methods.

World geometry and GUI presentation are recording boundaries. This test does
not claim original runtime, raster or complete pointer protocol equivalence.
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
args = parser.parse_args()
repo = Path(__file__).resolve().parents[2]
engine = repo / 'engines/macventure/macventure.cpp'
signatures = ['bool MacVentureEngine::beginAmigaObjectPress(',
              'bool MacVentureEngine::beginAmigaSourcePress(',
              'void MacVentureEngine::finishAmigaObjectPress(',
              'void MacVentureEngine::finishAmigaRectangleSelection(',
              'bool MacVentureEngine::isAmigaCommandCapturePending() const',
              'void MacVentureEngine::selectObject(', 'void MacVentureEngine::unselectObject(',
              'void MacVentureEngine::unselectAll(', 'void MacVentureEngine::selectPrimaryObject(',
              'int MacVentureEngine::findObjectInArray(']
functions = [extract_function(engine, signature) for signature in signatures]
destination = extract_function(repo / 'engines/macventure/macventure.h', 'bool isAmigaDestinationPending() const')
cpp = r'''
#include <cstdio>
#include <cstdlib>
#include <vector>
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
#define debugC(...) ((void)0)
using uint=unsigned;using ObjID=unsigned;using WindowReference=int;
constexpr int kNoCommand=0,kActivateObject=4,kMainGameWindow=129,kExitsWindow=132;
namespace Common {
struct Point {int x=0,y=0;Point(int a,int b):x(a),y(b){}};
template<class T>struct Array:std::vector<T>{void remove_at(uint i){this->erase(this->begin()+i);}};
}
struct WindowData {ObjID objRef=100;};
struct AmigaGui {
 WindowData data;bool capture=false;mutable int queries=0;
 WindowData &getWindowData(int){return data;}
 bool hasPendingObjectCapture()const{++queries;return capture;}
 bool hasPendingCommandCapture()const{++queries;return capture;}
};
struct World {bool isObjDraggable(ObjID object){return object!=77;}};
struct MacVentureEngine {
 AmigaGui gui;AmigaGui *_gui=&gui;World world;World *_world=&world;
 bool amiga=true,ending=false,_cmdReady=false;int title=0,prepared=0,highlights=0;
 unsigned _selectedControl=8,_destObject=0,arity=1;
 Common::Array<ObjID> _currentSelection,_selectedObjs;
 Common::Point delta{0,0};
 bool isAmiga()const{return amiga;}bool isSessionEnding(){return ending;}
 bool isDejaVu(){return title==0;}bool isDejaVu2(){return title==1;}
 bool isShadowgate(){return title==2;}bool isUninvited(){return title==3;}
 uint getInvolvedObjects(){return _selectedControl?arity:3000;}
 void preparedToRun(){++prepared;}
 void selectControl(unsigned control){_selectedControl=control;}
 void setDeltaPoint(Common::Point point){delta=point;}
 int findParentWindow(ObjID object){return object==20?2:1;}
 void highlightExit(ObjID){++highlights;}
 bool beginAmigaObjectPress(ObjID,int,bool,bool,bool);
 bool beginAmigaSourcePress(ObjID,bool,bool,bool);
 void finishAmigaObjectPress(bool);
 void finishAmigaRectangleSelection(int,const Common::Array<ObjID>&,bool,bool);
 bool isAmigaCommandCapturePending()const;
 DESTINATION
 void selectObject(ObjID);void unselectObject(ObjID);void unselectAll();void selectPrimaryObject(ObjID);
 int findObjectInArray(ObjID,const Common::Array<ObjID>&);
};
FUNCTIONS
int main(){
 for(int title=0;title<4;++title){
  MacVentureEngine e;e.title=title;
  CHECK(e.beginAmigaObjectPress(10,129,false,false,true));
  CHECK(e._currentSelection.size()==1&&e._currentSelection[0]==10&&e._selectedObjs[0]==10);
  CHECK(!e._cmdReady&&!e.prepared);
  e.gui.capture=true;CHECK(e.isAmigaCommandCapturePending());
  e.gui.capture=false;e.finishAmigaObjectPress(false);CHECK(e._cmdReady&&e.prepared==1);

  MacVentureEngine modified;modified.title=title;
  bool supportsModifier=title==1||title==2;
  CHECK(modified.beginAmigaObjectPress(10,129,true,false,true));
  modified.finishAmigaObjectPress(true);
  CHECK(modified._cmdReady==!supportsModifier);
  modified._cmdReady=false;
  CHECK(modified.beginAmigaObjectPress(10,129,true,false,true)==!supportsModifier);
  CHECK(modified._currentSelection.empty()==supportsModifier);

  MacVentureEngine target;target.title=title;target.arity=2;target.selectObject(10);target._destObject=0xffff;
  CHECK(!target.beginAmigaObjectPress(20,129,true,false,true));
  CHECK(target._destObject==20&&target._cmdReady&&target._currentSelection.size()==1);
  CHECK(target._currentSelection[0]==10&&target._selectedObjs.size()==2);
  MacVentureEngine background;background.title=title;background.arity=2;
  background.selectObject(10);background._destObject=0xffff;
  CHECK(!background.beginAmigaObjectPress(0,1,true,false,false));
  CHECK(background._destObject==100&&background._cmdReady&&background._currentSelection[0]==10);

  MacVentureEngine twice;twice.title=title;twice._selectedControl=0;twice.selectObject(10);
  CHECK(!twice.beginAmigaObjectPress(10,129,false,true,true));
  CHECK(twice._selectedControl==kActivateObject&&twice._cmdReady&&twice._destObject==10);
  CHECK(twice._currentSelection.size()==1&&twice._selectedObjs.size()==1);
  CHECK(!twice.beginAmigaObjectPress(10,129,false,true,true));

  MacVentureEngine fixed;fixed.title=title;
  CHECK(!fixed.beginAmigaObjectPress(77,129,false,false,true));
  CHECK(fixed._cmdReady&&fixed.prepared==1&&fixed._currentSelection[0]==77);

  MacVentureEngine blank;blank.title=title;
  CHECK(!blank.beginAmigaObjectPress(0,129,false,false,false));
  CHECK(blank._currentSelection[0]==100&&blank._cmdReady);

  MacVentureEngine cross;cross.title=title;cross.selectObject(10);
  CHECK(cross.beginAmigaObjectPress(20,129,true,false,true));
  CHECK(cross._currentSelection.size()==(supportsModifier&&title!=1?2:1));

  Common::Array<ObjID> hits;hits.push_back(10);hits.push_back(11);
  MacVentureEngine rectangle;rectangle.title=title;
  rectangle.finishAmigaRectangleSelection(1,hits,false,false);
  CHECK(rectangle._currentSelection.size()==2&&rectangle._cmdReady&&rectangle.prepared==1);
  MacVentureEngine toggled;toggled.title=title;toggled.selectObject(10);
  if(!supportsModifier)toggled.unselectAll();
  toggled.finishAmigaRectangleSelection(1,hits,true,false);
  CHECK(toggled._currentSelection.size()==(supportsModifier?1:2));
  CHECK(toggled._cmdReady==!supportsModifier);
  if(supportsModifier)CHECK(toggled._currentSelection[0]==11);
  Common::Array<ObjID> empty;
  MacVentureEngine owner;owner.title=title;owner._selectedControl=0;
  owner.finishAmigaRectangleSelection(1,empty,false,true);
  CHECK(owner._currentSelection[0]==100);
  CHECK(owner._selectedControl==(supportsModifier?kActivateObject:0));
  CHECK(owner._cmdReady==supportsModifier);
 }
 MacVentureEngine mac;mac.amiga=false;mac.gui.capture=true;
 CHECK(!mac.isAmigaCommandCapturePending()&&!mac.gui.queries);
 CHECK(!mac.beginAmigaObjectPress(10,129,false,false,true));mac.finishAmigaObjectPress(false);
 CHECK(mac._currentSelection.empty()&&!mac.prepared&&!mac.highlights);
 MacVentureEngine ended;ended.ending=true;
 CHECK(!ended.beginAmigaObjectPress(10,129,false,false,true));ended.finishAmigaObjectPress(false);
 CHECK(ended._currentSelection.empty()&&!ended.prepared);
 std::puts("PASS: Amiga press feedback, capture completion, modified selection, targets, double clicks and Macintosh isolation");
}
'''.replace('FUNCTIONS', '\n'.join(functions)).replace('DESTINATION', destination)
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)
(out / 'probe.cpp').write_text(cpp)
(out / 'CMakeLists.txt').write_text(
    'cmake_minimum_required(VERSION 3.16)\nproject(amiga_press LANGUAGES CXX)\n'
    'add_executable(probe probe.cpp)\ntarget_compile_features(probe PRIVATE cxx_std_14)\n')
subprocess.run([str(args.cmake), '-S', str(out), '-B', str(out / 'build'),
                '-G', 'Visual Studio 17 2022', '-A', 'x64'], check=True)
subprocess.run([str(args.cmake), '--build', str(out / 'build'), '--config', 'Release'], check=True)
result = subprocess.run([str(out / 'build/Release/probe.exe')], capture_output=True, text=True)
(out / 'result.json').write_text(json.dumps({'exit_code': result.returncode,
    'stdout': result.stdout, 'stderr': result.stderr,
    'functions': {signature: hashlib.sha256(body.encode()).hexdigest()
                  for signature, body in zip(signatures, functions)},
    'scope': 'Actual CE press/completion and selection-list methods with recording world/GUI boundaries.'}, indent=2))
print(result.stdout, result.stderr)
result.check_returncode()
