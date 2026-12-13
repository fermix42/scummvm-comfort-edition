# SPDX-License-Identifier: GPL-3.0-or-later
"""Port-aware console input policy, independent of unresolved audio duration."""
import argparse,json,hashlib,subprocess
from pathlib import Path
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--out',type=Path,required=True)
parser.add_argument('--cmake',type=Path,required=True)
parser.add_argument('--mutant',action='store_true')
parser.add_argument('--key-mutant',action='store_true')
args=parser.parse_args()
REPO=Path(__file__).resolve().parents[2]
out=args.out.resolve();out.mkdir(parents=True,exist_ok=True)
include=REPO/'engines'
if args.mutant or args.key_mutant:
    include=out/'mutant-include';(include/'macventure').mkdir(parents=True,exist_ok=True)
    header=(REPO/'engines/macventure/amiga_console_input.h').read_text()
    if args.mutant:
        header=header.replace('pressed && (policy == kLegacyConsoleInput || leftButton)', 'policy == kLegacyConsoleInput || (pressed && leftButton)')
    if args.key_mutant:
        header=header.replace('promptPort && !released ? kAdvanceConsoleInput', 'promptPort ? kAdvanceConsoleInput')
    (include/'macventure/amiga_console_input.h').write_text(header)

gui_source=(REPO/'engines/macventure/amiga_gui.cpp').read_text()
start=gui_source.index('\tif (_engine->needsClickToContinue() && (event.type == Common::EVENT_KEYDOWN || event.type == Common::EVENT_KEYUP)) {')
end=gui_source.index('\n\tif (event.type == Common::EVENT_KEYDOWN) {',start)
key_dispatch=gui_source[start:end]
start=gui_source.index('\tif (_engine->needsClickToContinue() && !_consoleInputSession.active())')
end=gui_source.index('\n\tif (_engine->needsClickToContinue() && !_engine->isAmigaInputFromMainPort()',start)
startup_sync=gui_source[start:end]
start=gui_source.index('\tif (_engine->needsClickToContinue() && !_engine->isAmigaInputFromMainPort() && !_menuOpen && !_engine->isWaitingForSound() &&')
end=gui_source.index('\n\tif (completeRectangleButton(event))',start)
mouse_dispatch=gui_source[start:end]
start=gui_source.index('\t\t\t\tif (_consoleInputSession.mouse(!_engine->isAmigaInputFromMainPort() && reference == kCommandsWindow, true, false) == kAdvanceConsoleInput)')
end=gui_source.index('\n\t\t\t} else if (reference == kCommandsWindow)',start)
release_dispatch=gui_source[start:end]


(out/'probe.cpp').write_text(r'''
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "macventure/amiga_console_input.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#undef assert
#define assert(value) do { if (!(value)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#value); std::exit(1); } } while(0)
#include <initializer_list>
using namespace MacVenture;
namespace Common { enum { EVENT_KEYDOWN, EVENT_KEYUP, EVENT_LBUTTONDOWN, EVENT_LBUTTONUP, EVENT_RBUTTONDOWN, EVENT_RBUTTONUP }; struct Event { int type; int mouse=1; bool kbdRepeat=false; }; }
constexpr int kClickToContinue=1,kCommandsWindow=1;
struct Engine { bool pending=true,mainPort=false; unsigned accepted=0; bool isAmigaInputFromMainPort() const { return mainPort; } bool needsClickToContinue() const { return pending; } bool isWaitingForSound() const { return false; } void selectControl(int action) { assert(action==kClickToContinue); ++accepted; } };
struct Gui { Engine *_engine; struct Counter {void nonMenuEvent(){}} _menuSoundCounter; AmigaConsoleInputSession _consoleInputSession; AmigaConsoleInputPolicy policy=kPromptKeyReleaseConsoleInput;unsigned begins=0;void beginConsoleContinuation(){++begins;_consoleInputSession.begin(policy);} bool _menuOpen=false,_pointerDown=false; int at(int point) const { return point; } struct Bounds { bool contains(int point) const { return point==1; } }; Bounds content(int) const { return {}; } bool dispatch(Common::Event &event) {
''' + startup_sync + key_dispatch + mouse_dispatch + r'''
 return false;
} void release(int reference) {
''' + release_dispatch + r'''
} };
int main(){
 {Engine engine;Gui gui{&engine};Common::Event release{Common::EVENT_KEYUP};assert(!gui._consoleInputSession.active());assert(gui.dispatch(release)&&engine.accepted==1&&gui.begins==1);gui._consoleInputSession.focusPrompt(false);assert(gui.dispatch(release)&&engine.accepted==1&&gui.begins==1);gui._consoleInputSession.close();engine.pending=false;assert(!gui.dispatch(release)&&gui.begins==1);}

 for(auto policy:{kLegacyConsoleInput,kMainKeyReleaseConsoleInput,kPromptKeyReleaseConsoleInput}){
  for(int type:{Common::EVENT_LBUTTONDOWN,Common::EVENT_LBUTTONUP,Common::EVENT_RBUTTONDOWN,Common::EVENT_RBUTTONUP}){
   Engine engine;Gui gui{&engine};gui._consoleInputSession.begin(policy);Common::Event event{type};
   assert(gui.dispatch(event));assert(engine.accepted==((type==Common::EVENT_LBUTTONDOWN||(policy==kLegacyConsoleInput&&type==Common::EVENT_RBUTTONDOWN))?1u:0u));
   engine.accepted=0;event.mouse=2;assert(!gui.dispatch(event)&&engine.accepted==0);
   event.mouse=1;gui._pointerDown=true;assert(!gui.dispatch(event));gui._pointerDown=false;
   gui._menuOpen=true;assert(!gui.dispatch(event));gui._menuOpen=false;
   engine.pending=false;assert(!gui.dispatch(event));
  }
 }
 for(auto policy:{kLegacyConsoleInput,kMainKeyReleaseConsoleInput,kPromptKeyReleaseConsoleInput}){
  Engine releaseEngine;Gui releaseGui{&releaseEngine};releaseGui._consoleInputSession.begin(policy);releaseGui.release(2);assert(releaseEngine.accepted==0);releaseGui.release(kCommandsWindow);assert(releaseEngine.accepted==0);
  Engine engine; Gui gui{&engine}; Common::Event down{Common::EVENT_KEYDOWN},up{Common::EVENT_KEYUP};
  gui._consoleInputSession.begin(policy);
  assert(gui.dispatch(down)&&gui.dispatch(up));assert(engine.accepted==1u);
  engine.accepted=0;down.kbdRepeat=true;up.kbdRepeat=true;
  assert(gui.dispatch(down)&&gui.dispatch(up));assert(engine.accepted==0u);
  down.kbdRepeat=false;up.kbdRepeat=false;
  gui._consoleInputSession.focusPrompt(false);engine.accepted=0;
  assert(gui.dispatch(down)&&gui.dispatch(up));assert(engine.accepted==(policy==kMainKeyReleaseConsoleInput?1u:0u));
  gui._consoleInputSession.focusPrompt(true);engine.mainPort=true;engine.accepted=0;
  assert(gui.dispatch(down)&&gui.dispatch(up));assert(engine.accepted==(policy==kMainKeyReleaseConsoleInput?1u:0u));
  releaseEngine.mainPort=true;releaseEngine.accepted=0;releaseGui.release(kCommandsWindow);assert(!releaseEngine.accepted);
  engine.pending=false;assert(!gui.dispatch(down)&&!gui.dispatch(up));
 }

 for(auto policy:{kLegacyConsoleInput,kMainKeyReleaseConsoleInput,kPromptKeyReleaseConsoleInput}){
  AmigaConsoleInputSession session;assert(!session.active()&&!session.promptFocused()&&session.key(true)==kIgnoreConsoleInput&&session.mouse(true,true,true)==kIgnoreConsoleInput);
  session.focusPrompt(true);assert(!session.promptFocused());assert(session.begin(policy)&&session.active()&&session.promptFocused());
  assert(session.mouse(false,true,true)==kFeedbackConsoleInput&&session.active()&&!session.promptFocused());
  assert(!session.begin(kLegacyConsoleInput)&&!session.promptFocused());
  assert(session.key(false)==kIgnoreConsoleInput);
  assert(session.key(true)==(policy==kMainKeyReleaseConsoleInput?kAdvanceConsoleInput:kIgnoreConsoleInput));
  assert(session.mouse(true,true,true)==kAdvanceConsoleInput&&session.promptFocused()&&session.active());
  assert(session.key(false)==(policy==kLegacyConsoleInput?kAdvanceConsoleInput:kIgnoreConsoleInput));
  assert(session.key(true)==(policy==kLegacyConsoleInput?kIgnoreConsoleInput:kAdvanceConsoleInput));session.focusPrompt(false);assert(!session.promptFocused());
  assert(session.close()&&!session.close()&&!session.active());session.focusPrompt(true);assert(!session.promptFocused()&&session.key(true)==kIgnoreConsoleInput);
  assert(session.begin(policy)&&session.promptFocused());
  assert(session.mouse(true,true,true)==kAdvanceConsoleInput);
  assert(session.close()&&session.begin(policy));
  assert(session.mouse(true,true,false)==kIgnoreConsoleInput);
  assert(session.mouse(true,false,false)==kIgnoreConsoleInput);
  assert(session.key(false)==(policy==kLegacyConsoleInput?kAdvanceConsoleInput:kIgnoreConsoleInput));
  assert(session.close()&&session.begin(policy));
  assert(session.key(true)==(policy==kLegacyConsoleInput?kIgnoreConsoleInput:kAdvanceConsoleInput));
 }

 constexpr auto I=kIgnoreConsoleInput,A=kAdvanceConsoleInput,F=kFeedbackConsoleInput;
 const AmigaConsoleInputAction keys[3][2][2]={{{I,I},{A,I}},{{I,A},{I,A}},{{I,I},{I,A}}};
 const AmigaConsoleInputAction mouse[3][2][2][2]={{{{I,I},{I,F}},{{I,A},{I,A}}},{{{I,I},{I,F}},{{I,I},{I,A}}},{{{I,I},{I,F}},{{I,I},{I,A}}}};
 for(unsigned p=0;p<3;++p)for(unsigned port=0;port<2;++port){
  for(unsigned release=0;release<2;++release)assert(amigaConsoleKeyAction(AmigaConsoleInputPolicy(p),port,release)==keys[p][port][release]);
  for(unsigned left=0;left<2;++left)for(unsigned down=0;down<2;++down)assert(amigaConsoleMouseAction(AmigaConsoleInputPolicy(p),port,left,down)==mouse[p][port][left][down]);
 }
 puts("PASS console input policy: main feedback never advances; per-port/per-title raw key edges and prompt mouse edges classified independently");
}
''')
(out/'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(console_input_probe LANGUAGES CXX)\nadd_executable(probe probe.cpp)\ntarget_include_directories(probe PRIVATE "'+include.resolve().as_posix()+'")\ntarget_compile_features(probe PRIVATE cxx_std_14)\n')
cmake=str(args.cmake.resolve());subprocess.run([cmake,'-S',str(out),'-B',str(out/'build'),'-G','Visual Studio 17 2022','-A','x64'],check=True);subprocess.run([cmake,'--build',str(out/'build'),'--config','Release'],check=True)
r=subprocess.run([str(out/'build/Release/probe.exe')],capture_output=True,text=True)
if r.returncode:
    (out/'failure.json').write_text(json.dumps({'mutant':args.mutant,'key_mutant':args.key_mutant,'exit_code':r.returncode,'stderr':r.stderr}))
    print(r.stderr)
    r.check_returncode()
(out/'receipt.json').write_text(json.dumps({'result':'PASS','source_sha256':hashlib.sha256((REPO/'engines/macventure/amiga_console_input.h').read_bytes()).hexdigest(),'stdout':r.stdout,'limits':'Actual GUI key/prompt-mouse/generic-release dispatch and production classification tested with recording engine. Full native runtime and feedback duration/audio equivalence remain open.'},indent=2)+'\n');print(r.stdout)
