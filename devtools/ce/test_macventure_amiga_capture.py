# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile actual Amiga capture event boundaries with recording GUI effects."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

from test_macventure_amiga_contracts import extract_function

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--out', type=Path, required=True)
parser.add_argument('--cmake', type=Path, required=True)
parser.add_argument('--old-menu-dispatch', type=Path,
                    help='Compile a retained before-fix dispatch body for regression sensitivity')
args = parser.parse_args()
repo = Path(__file__).resolve().parents[2]
source = repo / 'engines/macventure/amiga_gui.cpp'
header = repo / 'engines/macventure/amiga_gui.h'
signatures = ['bool AmigaGui::completeRectangleButton(', 'bool AmigaGui::ownsCaptureKey(',
              'void AmigaGui::dispatchMenuPick(', 'void AmigaGui::processPendingMenuAction(',
              'void AmigaGui::cancelInteraction(']
functions = [extract_function(source, signature) for signature in signatures]
if args.old_menu_dispatch:
    functions[2] = extract_function(args.old_menu_dispatch, signatures[2])
getters = [extract_function(header, signature) for signature in
           ['bool hasPendingObjectCapture() const', 'bool hasPendingCommandCapture() const']]
cpp = r'''
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <cstdint>
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
using int16=int16_t;constexpr int kNoWindow=0;
namespace Common {
enum{EVENT_LBUTTONDOWN,EVENT_LBUTTONUP,EVENT_RBUTTONDOWN,EVENT_RBUTTONUP,EVENT_KEYDOWN,EVENT_KEYUP,EVENT_QUIT,EVENT_MOUSEMOVE};
struct Point{};struct Event{int type;Point mouse;};
}
enum AmigaMenuSoundPolicy{kNoAmigaMenuSound,kDejaVu2MenuSound,kShadowgateMenuSound};
constexpr int kSoundPlay=1;using uint=unsigned;
struct Engine {
 int title=0,sounds=0;bool prompt=false,ending=false,waiting=false,command=false;
 bool needsClickToContinue(){return prompt;}bool isDejaVu(){return title==0;}bool isDejaVu2(){return title==1;}bool isShadowgate(){return title==2;}
 bool isSessionEnding(){return ending;}bool isWaitingForSound(){return waiting;}bool isCommandInProgress(){return command;}
 void enqueueSound(int,int){++sounds;}void playSounds(bool){}
};
template<class T>struct Array:std::vector<T>{void remove_at(int n){this->erase(this->begin()+n);}};
struct Counter {int calls=0;int16 select(AmigaMenuSoundPolicy,int,int){++calls;return 6;}};
struct AmigaGui {
 Engine engine;Engine *_engine=&engine;Counter _menuSoundCounter;
 bool _pointerDown=true,_objectCapture=false,_modifiedObjectCapture=false,_modifiedRectangleCapture=false,_moved=true;
 enum{kRectangleSelection=4};int _gesture=kRectangleSelection,_gestureWindow=1;
 int completed=0,_pendingMenuAction=-1;Array<int16>_pendingMenuSounds;std::vector<uint>actions;bool dialog=false;
 GETTERS
 void completeRectangleSelection(Common::Point){++completed;}
 void cancelInteraction();bool completeRectangleButton(const Common::Event &);
 bool ownsCaptureKey(const Common::Event &)const;void dispatchMenuPick(int,int);
 bool isDialogOpen(){return dialog;}void processPendingMenuAction();void menuAction(uint action){actions.push_back(action);}
};
FUNCTIONS
int main(){
 using namespace Common;
 for(int title=0;title<4;++title){
  for(int button:{EVENT_LBUTTONDOWN,EVENT_LBUTTONUP,EVENT_RBUTTONDOWN,EVENT_RBUTTONUP}){
   AmigaGui g;g.engine.title=title;
   CHECK(g.hasPendingCommandCapture());
   CHECK(g.completeRectangleButton({button,{}})==(button!=EVENT_RBUTTONDOWN));
   CHECK(g.completed==1&&!g._pointerDown&&!g.hasPendingCommandCapture());
   CHECK(!g.completeRectangleButton({EVENT_LBUTTONUP,{}})&&g.completed==1);
  }
  AmigaGui keys;keys.engine.title=title;
  CHECK(keys.ownsCaptureKey({EVENT_KEYDOWN,{}})&&keys.ownsCaptureKey({EVENT_KEYUP,{}}));
  CHECK(!keys.ownsCaptureKey({EVENT_QUIT,{}}));
  keys._pointerDown=false;CHECK(!keys.ownsCaptureKey({EVENT_KEYDOWN,{}}));
  AmigaGui held;held.engine.title=title;held._gesture=0;held._objectCapture=true;
  CHECK(held.hasPendingCommandCapture());
  held.dispatchMenuPick(1,2);held.dispatchMenuPick(0,0);
  CHECK(held._pendingMenuAction==-1&&held._pendingMenuSounds.empty()&&!held._menuSoundCounter.calls);
  held.cancelInteraction();held.dispatchMenuPick(1,2);
  CHECK(held._pendingMenuAction==-1&&held.actions==std::vector<uint>({3}));
  held.dispatchMenuPick(1,3);CHECK(held.actions==std::vector<uint>({3,4}));
  held.dispatchMenuPick(0,0);CHECK(held._pendingMenuSounds.empty()&&held.engine.sounds==1);
  held.engine.ending=true;held.dispatchMenuPick(1,1);CHECK(held.actions.size()==2);
  AmigaGui unmoved;unmoved.engine.title=title;unmoved._moved=false;
  CHECK(!unmoved.completeRectangleButton({EVENT_RBUTTONDOWN,{}})&&unmoved.completed==1);
  AmigaGui prompt;prompt.engine.title=title;prompt._pointerDown=false;prompt.engine.prompt=true;
  prompt.dispatchMenuPick(1,2);prompt.dispatchMenuPick(0,0);
  CHECK(prompt._pendingMenuAction==-1&&prompt._pendingMenuSounds.empty()&&!prompt._menuSoundCounter.calls);
 }
 std::puts("PASS: all Amiga rectangle button boundaries, capture key ownership and menu-pick discard");
}
'''.replace('GETTERS', '\n'.join(getters)).replace('FUNCTIONS', '\n'.join(functions))
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)
(out / 'probe.cpp').write_text(cpp)
(out / 'CMakeLists.txt').write_text(
    'cmake_minimum_required(VERSION 3.16)\nproject(amiga_capture LANGUAGES CXX)\n'
    'add_executable(probe probe.cpp)\ntarget_compile_features(probe PRIVATE cxx_std_14)\n')
subprocess.run([str(args.cmake), '-S', str(out), '-B', str(out / 'build'),
                '-G', 'Visual Studio 17 2022', '-A', 'x64'], check=True)
subprocess.run([str(args.cmake), '--build', str(out / 'build'), '--config', 'Release'], check=True)
result = subprocess.run([str(out / 'build/Release/probe.exe')], capture_output=True, text=True)
(out / 'result.json').write_text(json.dumps({'exit_code': result.returncode,
    'stdout': result.stdout, 'stderr': result.stderr,
    'functions': {signature: hashlib.sha256(body.encode()).hexdigest()
                  for signature, body in zip(signatures, functions)},
    'scope': 'Actual CE capture boundary methods and inline ownership queries with recording presentation/menu effects.'}, indent=2))
print(result.stdout, result.stderr)
result.check_returncode()
