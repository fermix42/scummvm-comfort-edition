# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the production MacVenture cursor against a recording GUI/timer.
Exercises border clicks, timer expiry, double clicks, content clicks and drags.
"""
from pathlib import Path
import argparse,subprocess,json,hashlib
p=argparse.ArgumentParser();p.add_argument('--out',type=Path,required=True);p.add_argument('--baseline',action='store_true');a=p.parse_args()
repo=Path(__file__).resolve().parents[2]; out=a.out.resolve();out.mkdir(parents=True,exist_ok=True);(out/'macventure').mkdir(exist_ok=True)
header=r'''
#pragma once
#undef NDEBUG
#include <cassert>
#include <cstdio>
using uint64 = unsigned long long;
namespace Common {
struct Point { int x=0,y=0; Point(){} Point(int a,int b):x(a),y(b){} };
enum {EVENT_MOUSEMOVE,EVENT_LBUTTONDOWN,EVENT_LBUTTONUP,KBD_SHIFT=1};
struct Event { int type; Point mouse; };
}
struct Timer { void (*proc)(void*)=nullptr; void *ctx=nullptr;
void installTimerProc(void(*p)(void*),int,void*c,const char*){proc=p;ctx=c;}
void removeTimerProc(void(*)(void*)){proc=nullptr;}
void fire(){auto p=proc;auto c=ctx;proc=nullptr;if(p)p(c);}
};
struct Events {int getModifierState(){return 0;}};
struct System {Timer timer;Events events;Timer*getTimerManager(){return &timer;} Events*getEventManager(){return &events;}};
extern System*g_system;
#define debugC(...) ((void)0)
namespace MacVenture {
enum ClickState {kCursorIdle,kCursorSCStart,kCursorSCDrag,kCursorDCStart,kCursorDCDo,kCursorSCSink,kCursorStateCount};
enum CursorInput {kButtonDownCol,kButtonUpCol,kTickCol,kCursorInputCount};
struct Gui {int selections=0,singles=0,doubles=0;
bool isContentPoint(Common::Point p){return p.x>=10&&p.x<110&&p.y>=10&&p.y<110;}
uint64 contentTarget(Common::Point p){return p.x<60?1:2;}
void select(Common::Point p,bool,bool){if(isContentPoint(p))++selections;}
void handleSingleClick(){++singles;} void handleDoubleClick(){++doubles;}
};
class Cursor { public: Cursor(Gui*);~Cursor();void reset();void tick();bool processEvent(const Common::Event&);Common::Point getPos();bool canSelectDraggable();
private:void changeState(CursorInput);void executeStateIn();void executeStateOut();Gui*_gui;Common::Point _pos;uint64 _clickTarget;ClickState _state;bool _shiftPressed;};
}
'''
(out/'macventure/gui.h').write_text(header)
cursor_source=repo/'engines/macventure/cursor.cpp'
if a.baseline:
 cursor_source=out/'cursor-before.cpp'
 cursor_source.write_bytes(subprocess.check_output(['git','show','HEAD:engines/macventure/cursor.cpp'],cwd=repo))
harness=r'''
#include "macventure/gui.h"
System systemInstance;System*g_system=&systemInstance;
#include "PRODUCTION_CURSOR"
#undef assert
#define assert(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
using namespace MacVenture;
static void send(Cursor&c,int t,int x=120,int y=30){Common::Event e{t,{x,y}};c.processEvent(e);}
static void click(Cursor&c,int x=120,int y=30){send(c,Common::EVENT_LBUTTONDOWN,x,y);send(c,Common::EVENT_LBUTTONUP,x,y);}
int main(){
 {Gui g;Cursor c(&g);for(int i=0;i<100;++i)click(c);g_system->timer.fire();assert(g.selections==0&&g.singles==0&&g.doubles==0);}
 {Gui g;Cursor c(&g);click(c,20,20);click(c,20,20);assert(g.selections==1&&g.doubles==1);}
 {Gui g;Cursor c(&g);click(c);click(c,20,20);assert(g.selections==1&&g.doubles==0);g_system->timer.fire();assert(g.singles==1);}
 {Gui g;Cursor c(&g);click(c,20,20);click(c);g_system->timer.fire();assert(g.selections==1&&g.doubles==0&&g.singles==0);}
 {Gui g;Cursor c(&g);send(c,Common::EVENT_LBUTTONDOWN,20,20);g_system->timer.fire();assert(c.canSelectDraggable());send(c,Common::EVENT_LBUTTONUP);assert(g.singles==1);}
 {Gui g;Cursor c(&g);for(auto p:{Common::Point(9,20),Common::Point(110,20),Common::Point(20,9),Common::Point(20,110)}){click(c,p.x,p.y);click(c,p.x,p.y);}assert(g.selections==0&&g.doubles==0);}
 {Gui g;Cursor c(&g);click(c,20,20);click(c,80,20);assert(g.selections==2&&g.doubles==0);}
 {Gui g;Cursor c(&g);click(c,20,20);click(c,80,20);click(c,80,20);assert(g.selections==2&&g.doubles==1);}
 {Gui g;{Cursor c(&g);click(c,20,20);assert(g_system->timer.proc);}assert(!g_system->timer.proc);}
 {Gui g;Cursor c(&g);click(c,20,20);c.reset();assert(!g_system->timer.proc);click(c,20,20);assert(g.selections==2&&g.doubles==0);}
 puts("PASS: ten production cursor gesture regressions");
}
'''.replace('PRODUCTION_CURSOR',cursor_source.as_posix())
harness=harness.replace('#include "macventure/gui.h"','#include <initializer_list>\n#include "macventure/gui.h"',1)
(out/'regression.cpp').write_text(harness)
cmake='cmake_minimum_required(VERSION 3.16)\nproject(macventure_cursor_regression LANGUAGES CXX)\nadd_executable(cursor-regression regression.cpp)\ntarget_include_directories(cursor-regression PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")\n'
(out/'CMakeLists.txt').write_text(cmake)
cm=Path(r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe')
for cmd in [[str(cm),'-S',str(out),'-B',str(out/'build'),'-G','Visual Studio 17 2022','-A','x64'],[str(cm),'--build',str(out/'build'),'--config','Release']]:subprocess.run(cmd,check=True)
r=subprocess.run([str(out/'build/Release/cursor-regression.exe')],text=True,capture_output=True);print(r.stdout+r.stderr)
if a.baseline:
 assert r.returncode==1, 'Original bug was not reproduced'
 print('PASS: baseline reproduces border activation');raise SystemExit(0)
assert r.returncode==0
# Assertions must remain active in the Release harness.
assert 'PASS' in r.stdout
(out/'receipt.json').write_text(json.dumps({'result':r.stdout.strip(),'production_cursor_sha256':hashlib.sha256((repo/'engines/macventure/cursor.cpp').read_bytes()).hexdigest()},indent=2))
