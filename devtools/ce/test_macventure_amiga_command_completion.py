#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile command completion and its real loop handoff with recording boundaries.

Mutants deliberately violate cleanup timing or rerun the command on resumption.
No proprietary inputs or original-interpreter equivalence claims are included.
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
parser.add_argument('--mutant', choices=('none', 'cleanup', 'rerun', 'late-selection', 'queue-order'), default='none')
args = parser.parse_args()
repo = Path(__file__).resolve().parents[2]
engine = repo / 'engines/macventure/macventure.cpp'
completion = extract_function(engine, 'bool MacVentureEngine::finishAmigaCommandOutput(')
flush = extract_function(engine, 'void MacVentureEngine::updateState(')
runner = extract_function(engine, 'bool MacVenture::MacVentureEngine::runScriptEngine(')
runner = runner.replace('MacVenture::MacVentureEngine::runScriptEngine', 'MacVentureEngine::runConnectedScriptEngine')
source = engine.read_text()
start = source.index('if (isAmiga() && _amigaFinishingCommand) {')
end = source.index('if (_gameState == kGameStateLosing', start)
handoff = source[start:end]
if args.mutant == 'cleanup':
    completion = completion.replace('if (waiting)', 'if (false)')
if args.mutant == 'rerun':
    handoff = handoff.replace('if (isAmiga() && _amigaFinishingCommand)', 'if (false)')
if args.mutant == 'late-selection':
    completion = completion.replace('\tif (!_amigaFinishingCommand)\n\t\ttoggleExits();\n', '')
if args.mutant == 'queue-order':
    flush = flush.replace('playSounds(pause);', 'SWAP_TEXT();').replace('printTexts();', 'playSounds(pause);').replace('SWAP_TEXT();', 'printTexts();')
cpp = r"""
#include <cstdio>
#include <cstdlib>
#include <vector>
#define CHECK(value) do { if (!(value)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #value); std::exit(1); } } while (0)
#define debugC(...) ((void)0)
using ObjID = int;
const int kStartOrResume=1, kTick=3;
struct Point {int x=7,y=-2;};
struct Selection : std::vector<int> {void remove_at(int i){erase(begin()+i);}};
struct World {bool isObjActive(int object){return object!=9;}};
struct Script {
 std::vector<int> actions, sources, destinations;
 std::vector<bool> results;
 int resumes=0;
 bool runControl(int action,int source,int destination,Point delta){
  CHECK(delta.x==7&&delta.y==-2);
  actions.push_back(action);sources.push_back(source);destinations.push_back(destination);
  bool result=results.front();results.erase(results.begin());return result;
 }
 bool resume(bool all){CHECK(!all);++resumes;return false;}
};
struct Gui { int completed=0; void finishConsoleCommand(){++completed;} };
struct MacVentureEngine {
 Gui gui; Gui *_gui=&gui;
 World world; World *_world=&world; Script script; Script *_scriptEngine=&script;
 Selection _currentSelection;
 Point _deltaPoint;
 int _selectedControl=8,_executingControl=0,_destObject=22;
 bool connected=false,suspended=false,running=true,_commandInProgress=false;
 bool _haltedAtEnd=false,_haltedInSelection=false,_gameChanged=true;
 bool isConsoleWriteSuspended(){return suspended;}
 bool isGameRunning(){return running;}
 bool isAmigaCommandSourceEligible(ObjID object){return _world->isObjActive(object);}
 bool runConnectedScriptEngine();
 bool legacy=true;
 bool isDejaVu(){return legacy;}
 bool amiga=true, pending=true, _amigaFinishingCommand=false, _cmdReady=true, _halted=false, _paused=false;
 bool commandOwned=true, selectionVisible=true, _prepared=true;
 std::vector<int> events;
 int drains=0;
 int scriptCalls=0, controls=0, exits=0, flushes=0;
 bool isAmiga(){return amiga;}
 void updateState(bool);
 bool ending=false;
 bool cancelOnAudio=false;
 bool isSessionEnding(){return ending;}
 void toggleExits(){if(selectionVisible){selectionVisible=false;++drains;events.push_back(10);}}
 void runObjQueue(){++flushes;events.push_back(20);}
 void presentScreen(){events.push_back(30);}
 void playSounds(bool){CHECK(commandOwned);events.push_back(40);if(cancelOnAudio)ending=true;}
 void printTexts(){CHECK(commandOwned);events.push_back(50);}
 bool finishConsoleBlock(){events.push_back(60);return pending;}
 void updateControls(){++controls;_cmdReady=false;commandOwned=false;toggleExits();}
 void updateExits(){++exits;}
 bool runScriptEngine(){++scriptCalls;return connected?runConnectedScriptEngine():false;}
 bool finishAmigaCommandOutput();
 void step(){HANDOFF}
};
COMPLETION
FLUSH
RUNNER
int main(){
 {
  MacVentureEngine e;
  e.step();
  CHECK(e.scriptCalls==1&&e._amigaFinishingCommand&&e._paused);
  CHECK(e.commandOwned&&!e.controls&&!e.exits&&!e.gui.completed);
  CHECK(!e.selectionVisible&&e.drains==1);
  CHECK(e.events==std::vector<int>({10,20,30,40,50,60}));
  e.step();
  CHECK(e.scriptCalls==1&&e._amigaFinishingCommand&&e.commandOwned&&!e.controls&&e.drains==1);
  e.pending=false;e.step();
  CHECK(e.scriptCalls==1&&!e._amigaFinishingCommand&&!e._paused);
  CHECK(!e.commandOwned&&e.controls==1&&e.exits==1&&e.gui.completed==1);
 }
 {
  MacVentureEngine e;e.connected=true;
  e._currentSelection={};e._currentSelection.push_back(4);e._currentSelection.push_back(9);e._currentSelection.push_back(5);
  e.script.results={true,false,true};
  e.step();
  CHECK(e._haltedInSelection&&e._halted&&e._commandInProgress&&e.selectionVisible);
  CHECK(e.script.sources==std::vector<int>({4})&&e._currentSelection.size()==2);
  e._selectedControl=13; // Script-selected gadget must not replace executing command.
  e.step();
  CHECK(!e._haltedInSelection&&e.script.resumes==1&&e.script.actions.size()==1);
  CHECK(e._halted&&!e._amigaFinishingCommand&&e.selectionVisible);
  e.suspended=true;e.step();
  CHECK(e.script.resumes==1&&e.script.actions.size()==1);
  e.suspended=false;e.pending=false;e.step();
  CHECK(e._haltedAtEnd&&e.script.actions==std::vector<int>({8,8,3}));
  CHECK(e.script.sources==std::vector<int>({4,5,8}));
  CHECK(e.script.destinations==std::vector<int>({22,22,22}));
  CHECK(e.selectionVisible&&!e.controls);
  e.pending=true;e.step();
  CHECK(e.script.resumes==2&&e._amigaFinishingCommand&&!e.selectionVisible&&!e.controls);
  e.pending=false;e.step();
  CHECK(e.script.resumes==2&&e.script.actions.size()==3&&e.controls==1);
 }
 {
  MacVentureEngine e;e.connected=true;e.legacy=false;
  e._currentSelection.push_back(4);e._currentSelection.push_back(5);
  e.script.results={false,false,false};
  e.step();
  CHECK(e.script.actions==std::vector<int>({8,8,3}));
  CHECK(e.script.sources==std::vector<int>({4,5,8}));
  CHECK(e._amigaFinishingCommand&&e._paused&&!e._halted);
  CHECK(!e.selectionVisible&&!e.controls&&e.drains==1);
  int waits=0;for(int event:e.events)if(event==60)++waits;
  CHECK(waits==1);
  e.pending=false;e.step();
  CHECK(e.script.actions.size()==3&&e.controls==1);
 }
 MacVentureEngine cancelled;cancelled.ending=true;
 CHECK(!cancelled.finishAmigaCommandOutput());
 CHECK(cancelled.events.empty()&&!cancelled.controls&&!cancelled.gui.completed);
 MacVentureEngine interrupted;interrupted.cancelOnAudio=true;
 CHECK(!interrupted.finishAmigaCommandOutput());
 CHECK(interrupted.events==std::vector<int>({10,20,30,40}));
 CHECK(!interrupted.controls&&!interrupted.gui.completed);
 MacVentureEngine mac;mac.amiga=false;mac._paused=true;mac._amigaFinishingCommand=true;
 CHECK(!mac.finishAmigaCommandOutput()&&!mac.flushes&&!mac.controls);
 mac.step();
 CHECK(mac.scriptCalls==1&&mac._amigaFinishingCommand&&mac.controls==1);
 std::puts("PASS: command output owns completion through paging; no duplicate script; Macintosh completion preserved");
}
""".replace('HANDOFF', handoff).replace('COMPLETION', completion).replace('FLUSH', flush).replace('RUNNER', runner)
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)
(out / 'probe.cpp').write_text(cpp)
(out / 'CMakeLists.txt').write_text(
    'cmake_minimum_required(VERSION 3.16)\nproject(command_completion LANGUAGES CXX)\n'
    'add_executable(probe probe.cpp)\ntarget_compile_features(probe PRIVATE cxx_std_14)\n')
subprocess.run([str(args.cmake), '-S', str(out), '-B', str(out / 'build'),
                '-G', 'Visual Studio 17 2022', '-A', 'x64'], check=True)
subprocess.run([str(args.cmake), '--build', str(out / 'build'), '--config', 'Release'], check=True)
result = subprocess.run([str(out / 'build/Release/probe.exe')], capture_output=True, text=True)
(out / 'result.json').write_text(json.dumps({'exit_code': result.returncode,
    'mutant': args.mutant, 'stdout': result.stdout, 'stderr': result.stderr,
    'source_sha256': hashlib.sha256(engine.read_bytes()).hexdigest(),
    'compiled_functions': {name: hashlib.sha256(body.encode()).hexdigest()
                           for name, body in [('completion', completion), ('flush', flush),
                                              ('runner', runner), ('handoff', handoff)]},
    'scope': 'Actual CE completion, combined updateState and main-loop dispatch with recording queue/GUI/script boundaries; common handler coverage is not four independent title comparisons.'}, indent=2))
print(result.stdout, result.stderr)
result.check_returncode()
