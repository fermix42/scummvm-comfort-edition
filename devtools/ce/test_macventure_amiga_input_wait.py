# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile actual event delivery across Amiga audio barriers and input owners.

The event manager, mixer state and GUI are recording adapters. This checks
delivery order and ownership, not physical audio timing or original execution.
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
source = repo / 'engines/macventure/macventure.cpp'
delivery = extract_function(source, 'void MacVentureEngine::processEvents(')
signature = 'bool MacVentureEngine::isAmigaSoundInputBlocked() const'
barrier = extract_function(source, signature) if signature in source.read_text() else ''
ending = extract_function(repo / 'engines/macventure/macventure.h', 'bool isSessionEnding() const')
cpp = r'''
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <vector>
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
namespace Common {
enum{EVENT_KEYDOWN,EVENT_KEYUP,EVENT_LBUTTONDOWN,EVENT_LBUTTONUP,EVENT_QUIT,EVENT_RETURN_TO_LAUNCHER,EVENT_SCREEN_CHANGED};
struct Event {int type,tag,modifiers;};
bool isMouseEvent(const Event&e){return e.type==EVENT_LBUTTONDOWN||e.type==EVENT_LBUTTONUP;}
template<class T>struct Queue:std::deque<T>{void push(const T&t){this->push_back(t);}T pop(){T t=this->front();this->pop_front();return t;}};
}
constexpr int kGameStatePlaying=1,kGameStateLosing=3,kGameStateQuitting=4;
struct Events {
 std::deque<Common::Event> pending;int modifiers=0;
 bool pollEvent(Common::Event&e){if(pending.empty())return false;e=pending.front();pending.pop_front();modifiers=e.modifiers;return true;}
 int getModifierState(){return modifiers;}
};
struct MacVentureEngine;
struct AmigaGui {
 MacVentureEngine *owner;bool dialog=false,pointer=false;int deaths=0;
 std::vector<int> delivered,modifiers;std::vector<bool> mainPorts;
 bool isDialogOpen()const{return dialog;}bool ownsPointerInput()const{return pointer;}
 bool processEvent(Common::Event&);
};
struct MacVentureEngine {
 bool amiga=true,playing=false,_waitingForSound=true,_commandInProgress=false,_clickToContinue=false;
 bool _deathRequesterPending=false,_amigaInputFromMainPort=false;
 bool quitRequested=false;
 int title=1,_gameState=kGameStatePlaying,_consolePendingCharacters=0,_inputModifiers=0;
 std::vector<int> _textQueue;
 struct DeferredAmigaInput {Common::Event event;int modifiers;bool fromMainPort=false;};
 using DeferredConsoleInput=DeferredAmigaInput;
 Common::Queue<DeferredAmigaInput> _amigaDeferredInput;
 Common::Queue<DeferredAmigaInput>&_consoleFeedbackInput=_amigaDeferredInput;
 Events events;Events *_eventMan=&events;AmigaGui gui{this};AmigaGui *_gui=&gui;
 bool isAmiga()const{return amiga;}bool isDejaVu()const{return title==0;}
 bool isSoundPlaying()const{return playing;}
 bool shouldQuit()const{return quitRequested;}
 SESSION_ENDING
 void showLoseGameDialogIfReady(){++gui.deaths;gui.dialog=true;}
 bool isAmigaSoundInputBlocked()const;
 void processEvents();
};
bool AmigaGui::processEvent(Common::Event&e){
 if(e.type==Common::EVENT_QUIT||e.type==Common::EVENT_RETURN_TO_LAUNCHER)return false;
 // Record the old GUI waiting gate too: it consumed input without preserving it.
 if(owner->_waitingForSound&&(Common::isMouseEvent(e)||e.type==Common::EVENT_KEYDOWN||e.type==Common::EVENT_KEYUP))return true;
 delivered.push_back(e.tag);modifiers.push_back(owner->_inputModifiers);mainPorts.push_back(owner->_amigaInputFromMainPort);return true;
}
BARRIER
DELIVERY
void input(MacVentureEngine&e){
 e.events.pending={{Common::EVENT_KEYDOWN,1,4},{Common::EVENT_LBUTTONDOWN,2,4},
                   {Common::EVENT_KEYUP,3,0},{Common::EVENT_SCREEN_CHANGED,4,0}};
}
int main(){
 for(int title=0;title<4;++title){
  MacVentureEngine e;e.title=title;input(e);e.processEvents();
  CHECK(e._amigaDeferredInput.size()==3&&e.gui.delivered==std::vector<int>({4}));
  e._waitingForSound=false;e.processEvents();
  CHECK(e._amigaDeferredInput.empty()&&e.gui.delivered==std::vector<int>({4,1,2,3}));
  CHECK(e.gui.modifiers==std::vector<int>({0,4,4,0}));
  CHECK(e.gui.mainPorts[1]&&e.gui.mainPorts[2]&&e.gui.mainPorts[3]);
  CHECK(!e._amigaInputFromMainPort);

  MacVentureEngine ordinary;ordinary.title=title;ordinary._waitingForSound=false;ordinary.playing=true;
  input(ordinary);ordinary.processEvents();
  CHECK(ordinary._amigaDeferredInput.size()==(title==0?0:3));
  MacVentureEngine capture;capture.title=title;capture._waitingForSound=false;capture.playing=true;capture.gui.pointer=true;
  input(capture);capture.processEvents();CHECK(capture._amigaDeferredInput.empty());
  MacVentureEngine prompt;prompt.title=title;input(prompt);prompt.processEvents();
  prompt._waitingForSound=false;prompt.playing=true;prompt._commandInProgress=true;prompt._clickToContinue=true;
  prompt.processEvents();CHECK(prompt._amigaDeferredInput.empty()&&prompt.gui.mainPorts.back());
  MacVentureEngine modal;modal.title=title;input(modal);modal.processEvents();
  modal._waitingForSound=false;modal.gui.dialog=true;modal.gui.delivered.clear();modal.processEvents();
  CHECK(modal._amigaDeferredInput.empty()&&modal.gui.delivered.empty());
 }
 MacVentureEngine mac;mac.amiga=false;input(mac);mac.processEvents();
 CHECK(mac._amigaDeferredInput.empty()&&mac.gui.delivered==std::vector<int>({4}));
 MacVentureEngine quit;input(quit);quit.events.pending.push_back({Common::EVENT_QUIT,5,0});quit.processEvents();
 CHECK(quit.isSessionEnding()&&quit._amigaDeferredInput.empty());
 for(bool amiga:{false,true}){
  for(int state:{kGameStatePlaying,kGameStateLosing,kGameStateQuitting}){
   for(bool requested:{false,true}){
    MacVentureEngine e;e.amiga=amiga;e._waitingForSound=false;
    e._gameState=state;e.quitRequested=requested;
    const bool ending=state==kGameStateQuitting||requested;
    CHECK(e.isSessionEnding()==ending);
    e._amigaDeferredInput.push({{Common::EVENT_KEYDOWN,7,4},4,true});
    e.processEvents();
    CHECK(e._amigaDeferredInput.empty()&&!e._amigaInputFromMainPort);
    CHECK(e.gui.delivered==(amiga&&ending?std::vector<int>{}:std::vector<int>{7}));
   }
  }
 }
 std::puts("PASS: audio input barriers, FIFO/modifier preservation, main-port ownership, ending/non-ending retirement and Macintosh isolation");
}
'''.replace('BARRIER', barrier).replace('DELIVERY', delivery).replace('SESSION_ENDING', ending)
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)
(out / 'probe.cpp').write_text(cpp)
(out / 'CMakeLists.txt').write_text(
    'cmake_minimum_required(VERSION 3.16)\nproject(amiga_input_wait LANGUAGES CXX)\n'
    'add_executable(probe probe.cpp)\ntarget_compile_features(probe PRIVATE cxx_std_14)\n')
subprocess.run([str(args.cmake), '-S', str(out), '-B', str(out / 'build'),
                '-G', 'Visual Studio 17 2022', '-A', 'x64'], check=True)
subprocess.run([str(args.cmake), '--build', str(out / 'build'), '--config', 'Release'], check=True)
result = subprocess.run([str(out / 'build/Release/probe.exe')], capture_output=True, text=True)
(out / 'result.json').write_text(json.dumps({'exit_code': result.returncode,
    'stdout': result.stdout, 'stderr': result.stderr,
    'delivery_sha256': hashlib.sha256(delivery.encode()).hexdigest(),
    'barrier_sha256': hashlib.sha256(barrier.encode()).hexdigest(),
    'session_ending_sha256': hashlib.sha256(ending.encode()).hexdigest(),
    'scope': 'Actual CE event delivery with recording mixer, event manager and GUI ownership boundaries.'}, indent=2))
print(result.stdout, result.stderr)
result.check_returncode()
