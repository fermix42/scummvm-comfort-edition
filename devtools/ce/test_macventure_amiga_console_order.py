# SPDX-License-Identifier: GPL-3.0-or-later
"""Actual DVII/SG GUI history handoff functions with owned ring/page core."""
import argparse,hashlib,json,subprocess,sys
from pathlib import Path
REPO=Path(__file__).resolve().parents[2]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--out',type=Path,required=True)
parser.add_argument('--cmake',type=Path,required=True)
args=parser.parse_args()
HERE=args.out.resolve();HERE.mkdir(parents=True,exist_ok=True)
sys.path.insert(0,str(REPO/'devtools/ce'))
from test_macventure_amiga_contracts import extract_function
names=['void AmigaGui::beginConsoleContinuation(', 'void AmigaGui::endConsoleContinuation(', 'bool AmigaGui::usesSynchronousConsoleWriter(', 'bool AmigaGui::isConsoleWriteSuspended(', 'void AmigaGui::enableLegacyConsolePage(', 'void AmigaGui::syncLegacyConsolePage(', 'bool AmigaGui::usesEncodedConsoleHistory(', 'bool AmigaGui::hasUnreadConsoleOutput(', 'bool AmigaGui::hasPendingConsoleOutput(', 'void AmigaGui::enableEncodedConsoleHistory(', 'void AmigaGui::renderEncodedConsolePage(', 'void AmigaGui::advanceConsolePage(', 'void AmigaGui::finishConsoleCommand(', 'void AmigaGui::setConsoleText(', 'uint AmigaGui::appendConsoleText(', 'bool AmigaGui::appendExplicitConsoleReturn(', 'uint AmigaGui::consoleRows(', 'uint AmigaGui::consoleColumns(', 'uint AmigaGui::consoleScrollPageCharacters(', 'void AmigaGui::scrollConsoleToPot(']
names.append('void AmigaGui::acceptConsoleContinuation(')
functions=[extract_function(REPO/'engines/macventure/amiga_gui.cpp',n) for n in names]
engine_names=['void MacVentureEngine::clickToContinue(', 'void MacVentureEngine::appendConsoleChunk(', 'void MacVentureEngine::selectControl(', 'void MacVentureEngine::pauseForConsole(', 'bool MacVentureEngine::finishConsoleBlock(']
engine_functions=[extract_function(REPO/'engines/macventure/macventure.cpp',n) for n in engine_names]
out=HERE/'i05-gui-history-probe';out.mkdir(exist_ok=True);(out/'common').mkdir(exist_ok=True)
(out/'common/scummsys.h').write_text('#pragma once\n#include <cstdint>\nusing byte=uint8_t;using uint=unsigned;using uint16=uint16_t;using uint32=uint32_t;using uint64=uint64_t;using int32=int32_t;\n')
(out/'common/array.h').write_text('#pragma once\n#include <vector>\nnamespace Common {template<class T>using Array=std::vector<T>;}\n')
(out/'common/str.h').write_text('#pragma once\n#include <string>\nnamespace Common {using String=std::string;enum{kLatin1,kUtf8};struct U32String {String value;U32String(const char*s):value(s){}U32String(const String&s,int):value(s){}auto begin(){return value.begin();}auto end(){return value.end();}bool empty()const{return value.empty();}unsigned size()const{return value.size();}String encode(int)const{return value;}};}\n')
source=r'''
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "macventure/amiga_console_history.h"
#include "macventure/amiga_console_input.h"
using namespace MacVenture;
#include <cassert>
using MacVenture::AmigaConsolePage;using MacVenture::AmigaConsoleHistory;using MacVenture::AmigaLegacyConsolePage;
using MacVenture::layoutAmigaConsoleWrites;
#include <algorithm>
#include <memory>
namespace Common {template<class T>using ScopedPtr=std::unique_ptr<T>;}
#include <cstdio>
#include <cstdlib>
#undef assert
#define assert(value) do { if (!(value)) { std::fprintf(stderr, "Assertion at %d: %s\n", __LINE__, #value); std::exit(1); } } while (0)
#define MAX std::max
#define MIN std::min
namespace Common {struct Rect {int w=52,h=16;int width()const{return w;}int height()const{return h;}};}
struct AmigaGui;
using ControlAction=int;constexpr int kClickToContinue=100;
#define debugC(...) ((void)0)
struct Engine {int title=1;bool amiga=true;AmigaGui *_gui=nullptr;
 bool _consoleExplicitAfterWrite=false,_consoleExplicitPause=false,_consolePaging=false,_clickToContinue=false,_enginePaused=false,_paused=false,_prepared=false;
 uint _consolePageStartRow=0,_consoleRowsSincePause=0,_consolePendingCharacters=0;int _selectedControl=0;
 bool isAmiga(){return amiga;}void printTexts(){}void appendConsoleChunk(const Common::String&);void selectControl(ControlAction);void pauseForConsole();bool finishConsoleBlock();
 bool ending=false;bool isSessionEnding(){return ending;}
 void clickToContinue(bool=true);void refreshReady(){}void updateState(bool){}
bool isUninvited(){return title==3;}bool isDejaVu2(){return title==1;}bool isShadowgate(){return title==2;}bool isDejaVu(){return title==0;}};
enum AmigaConsoleScrollMode {kAmigaConsoleReflow,kAmigaConsoleScrollForward,kAmigaConsoleScrollBackward};
uint amigaConsoleScrollLength(const Common::String&s){return s.size();}
uint amigaLegacyConsoleScrollCharacter(const Common::String&,uint,uint16,bool){return 0;}
uint amigaConsoleScrollCharacter(const Common::String&,uint,uint16,AmigaConsoleScrollMode){return 0;}
constexpr int kOutConsoleWindow=130;
struct Font {int getMaxCharWidth(){return 8;}}font;
struct AmigaGui {Engine *_engine;Font *_font=&font;MacVenture::AmigaConsoleHistory _consoleHistory;Common::ScopedPtr<MacVenture::AmigaLegacyConsolePage> _legacyConsolePage;AmigaConsoleInputSession _consoleInputSession;
 bool _encodedConsoleEnabled=true,_consoleThumbPositioned=false;Common::String _console;
 Common::Array<Common::String> _lines;Common::Array<uint32> _lineStarts;
 uint _consoleRow=0;uint32 _consoleCharacter=0xffffffff,_consoleBlockStart=0;
 uint16 _consoleBody=65535,_consolePot=0;int layouts=0,redraws=0,separators=0;
 Common::Rect content(int)const{return {};}
 void layoutConsole(){++layouts;}void markRedraw(){++redraws;}bool appendConsoleReturn(){++separators;return false;}
 uint getConsoleRowCount(){return _lines.size();}uint getConsoleFirstVisibleRow(){return _consoleRow;}uint getConsoleCharacterCount(){return _console.size();}void scrollConsoleToPage(uint){}uint getConsoleVisibleRows(){return consoleRows();}uint getConsoleRowAtCharacter(uint){return 0;}
 void beginConsoleContinuation();void endConsoleContinuation();bool usesSynchronousConsoleWriter()const;bool isConsoleWriteSuspended()const;void enableLegacyConsolePage();void syncLegacyConsolePage(bool updateScrollBar=true);bool usesEncodedConsoleHistory()const;bool hasUnreadConsoleOutput()const;bool hasPendingConsoleOutput()const;
 void enableEncodedConsoleHistory();void renderEncodedConsolePage(bool);void advanceConsolePage();void finishConsoleCommand();void setConsoleText(const Common::String&);
 void acceptConsoleContinuation();
 uint appendConsoleText(const Common::U32String&,bool);bool appendExplicitConsoleReturn();uint consoleRows()const;uint consoleColumns()const;
 uint consoleScrollPageCharacters(bool=false)const;void scrollConsoleToPot(uint16,bool=false);
};
FUNCTIONS
using MacVentureEngine=Engine;
ENGINE_FUNCTIONS
int main(){
 {Engine e{0};AmigaGui g{&e};e._gui=&g;g.setConsoleText("");
  e._clickToContinue=true;e.selectControl(kClickToContinue);
  g.appendExplicitConsoleReturn();g.appendConsoleText("ab",true);
  assert(g._lines==Common::Array<Common::String>({"ab"}));
 }
 {Engine e{0};AmigaGui g{&e};e._gui=&g;g.setConsoleText("");
 for(int command=0;command<8;++command){
  g.appendConsoleText("x",true);g.appendExplicitConsoleReturn();
  assert(!g.isConsoleWriteSuspended()&&!e._clickToContinue);
  auto before=g._consoleHistory.bytes();auto lines=g._lines;
  g.finishConsoleCommand();
  assert(g._consoleHistory.bytes()==before&&g._lines==lines);
 }
 g.appendConsoleText("ab cd ef gh ij kl",true);
 assert(g.isConsoleWriteSuspended()&&e._clickToContinue);
 for(int page=0;page<10&&g.isConsoleWriteSuspended();++page)e.selectControl(kClickToContinue);
 assert(!g.isConsoleWriteSuspended()&&!e._clickToContinue);
 g.finishConsoleCommand();
 g.setConsoleText("");g.appendConsoleText("a",true);g.finishConsoleCommand();
 g.appendConsoleText("b",true);
 assert(g._lines==Common::Array<Common::String>({"ab"}));
 }

 for(int title:{1,2,3}){
 Engine e{title};AmigaGui g{&e};e._gui=&g;g.setConsoleText("");
 g.appendConsoleText("ab",true);
 assert(!e.finishConsoleBlock()&&!e._clickToContinue&&!g.hasUnreadConsoleOutput());
 assert(g._lines==Common::Array<Common::String>({"ab"}));
 g.appendConsoleText("cd",true);
 assert(!e.finishConsoleBlock()&&!e._clickToContinue&&g._lines==Common::Array<Common::String>({"cd"}));
 g.appendConsoleText("abcdefgh ij",true);
 assert(e.finishConsoleBlock()&&e._clickToContinue);
 assert(g.hasUnreadConsoleOutput());
 auto first=g._lines;
 assert(std::any_of(first.begin(),first.end(),[](const Common::String &line){return !line.empty();}));
 e.selectControl(kClickToContinue);
 assert(!e._clickToContinue&&!e._enginePaused&&e._prepared&&!g.hasUnreadConsoleOutput());
 assert(g._lines!=first);
 g.appendExplicitConsoleReturn();assert(!e.finishConsoleBlock()&&g.hasUnreadConsoleOutput());
 g.appendConsoleText("ok",true);e.pauseForConsole();
 assert(e._consoleExplicitPause&&e._clickToContinue&&!g.hasUnreadConsoleOutput());
 assert(g._lines==Common::Array<Common::String>({"ok"}));
 e.selectControl(kClickToContinue);assert(!e._clickToContinue&&!e._consoleExplicitPause);
 g.setConsoleText("");g.appendConsoleText("abcdefgh ij",true);e.pauseForConsole();
 assert(e._consoleExplicitPause&&e._clickToContinue&&g.hasUnreadConsoleOutput());
 e._prepared=false;e.selectControl(kClickToContinue);
 assert(!g.hasUnreadConsoleOutput()&&e._clickToContinue&&e._enginePaused&&!e._prepared);
 e.selectControl(kClickToContinue);
 assert(!e._clickToContinue&&!e._enginePaused&&e._prepared);
 e.ending=true;e.pauseForConsole();
 assert(!e._clickToContinue&&!e._consoleExplicitPause);
 }
 puts("PASS: automatic first page, short responses without Continue, real multipage continuation, explicit pause, inactive returns");
}
'''.replace('ENGINE_FUNCTIONS','\n'.join(engine_functions)).replace('FUNCTIONS','\n'.join(functions))
(out/'probe.cpp').write_text(source);(out/'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(gui_history_probe LANGUAGES CXX)\nadd_executable(probe probe.cpp)\ntarget_include_directories(probe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "'+(REPO/'engines').resolve().as_posix()+'")\ntarget_compile_features(probe PRIVATE cxx_std_14)\n')
cmake=str(args.cmake.resolve())
subprocess.run([cmake,'-S',str(out),'-B',str(out/'build'),'-G','Visual Studio 17 2022','-A','x64'],check=True);subprocess.run([cmake,'--build',str(out/'build'),'--config','Release'],check=True)
r=subprocess.run([str(out/'build/Release/probe.exe')],capture_output=True,text=True)
print(r.stdout, r.stderr)
(out/'execution-result.json').write_text(json.dumps({'exit_code':r.returncode,'stdout':r.stdout,'stderr':r.stderr},indent=2))
r.check_returncode()
(out/'receipt.json').write_text(json.dumps({'result':'PASS','stdout':r.stdout,'functions':{n:hashlib.sha256(f.encode()).hexdigest() for n,f in zip(names,functions)},'engine_functions':{n:hashlib.sha256(f.encode()).hexdigest() for n,f in zip(engine_names,engine_functions)},'limits':'Actual GUI functions plus actual ring core, recording layout/redraw and Common stubs. Extracted production handoff and GUI functions with owned ring core and recording Common/layout boundaries; full application rendering and clothing are covered separately by the installed-data runtime regression.'},indent=2)+'\n');print(r.stdout)
