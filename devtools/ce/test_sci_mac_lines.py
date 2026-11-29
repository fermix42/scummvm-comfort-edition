#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile actual SCI vector line methods against guarded synthetic maps."""
import argparse
from pathlib import Path
import subprocess
from test_sci_mac_cels import block

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
repo = Path(__file__).resolve().parents[2]
source = (repo / 'engines/sci/graphics/screen.cpp').read_text()
methods = '\n'.join(block(source, name) for name in [
    'void GfxScreen::vectorAdjustLineCoordinates(',
    'void GfxScreen::vectorPutLinePixel480x300(', 'void GfxScreen::drawLine('])
fixture = r'''
#include <algorithm>
#include <cstdio>
#include <vector>
using byte=unsigned char;using int16=short;
template<typename T>T CLIP(T v,T lo,T hi){return std::min(hi,std::max(lo,v));}
#define SWAP(a,b) std::swap(a,b)
#define ABS(a) ((a)<0?-(a):(a))
namespace Common {struct Point{int16 x,y;Point(int a,int b):x(a),y(b){}};}
enum{GFX_SCREEN_UPSCALED_480x300=1,GFX_SCREEN_MASK_VISUAL=1,GFX_SCREEN_MASK_PRIORITY=2,GFX_SCREEN_MASK_CONTROL=4};
struct GfxScreen {
 int _upscaledHires,_width,_height,_scriptWidth=320,_scriptHeight=200,_displayWidth;
 std::vector<byte> v,p,c,d;byte *_visualScreen,*_priorityScreen,*_controlScreen,*_displayScreen;
 GfxScreen(int mode):_upscaledHires(mode),_width(mode?480:320),_height(mode?300:200),_displayWidth(_width),v(480*600,99),p(v),c(v),d(v){_visualScreen=v.data();_priorityScreen=p.data();_controlScreen=c.data();_displayScreen=d.data();}
 byte getDrawingMask(byte color,byte pri,byte ctl){return (color!=255?1:0)|(pri!=255?2:0)|(ctl!=255?4:0);}
 void vectorPutLinePixel(int16 x,int16 y,byte mask,byte color,byte pri,byte ctl){if(_upscaledHires){vectorPutLinePixel480x300(x,y,mask,color,pri,ctl);return;}if(x<0||x>=_width||y<0||y>=_height)return;int pos=y*_width+x;if(mask&1)v[pos]=d[pos]=color;if(mask&2)p[pos]=pri;if(mask&4)c[pos]=ctl;}
 void vectorAdjustLineCoordinates(int16*,int16*,int16*,int16*,byte,byte,byte,byte);
 void vectorPutLinePixel480x300(int16,int16,byte,byte,byte,byte);
 void drawLine(Common::Point,Common::Point,byte,byte,byte);
};
METHODS
int main(){int checks=0,failures=0;
 auto check=[&](bool b){++checks;if(!b)++failures;};
 const Common::Point points[]={{0,0},{1,1},{318,198},{319,199},{320,200},{479,299},{-1,-1},{0,199},{319,0},{160,99},{-20,220},{400,-20}};
 for(int mode:{0,1})for(const auto&a:points)for(const auto&b:points)for(int mask=1;mask<8;mask++){
  GfxScreen s(mode),clipped(mode);byte color=mask&1?3:255,pri=mask&2?7:255,ctl=mask&4?11:255;
  s.drawLine(a,b,color,pri,ctl);
  Common::Point ca(CLIP<int>(a.x,0,319),CLIP<int>(a.y,0,199)),cb(CLIP<int>(b.x,0,319),CLIP<int>(b.y,0,199));
  clipped.drawLine(ca,cb,color,pri,ctl);
  int pixels=s._width*s._height;
  for(int i=0;i<(int)s.v.size();i++){
   if(i>=pixels){check(s.v[i]==99&&s.p[i]==99&&s.c[i]==99&&s.d[i]==99);continue;}
   check(s.v[i]==clipped.v[i]&&s.p[i]==clipped.p[i]&&s.c[i]==clipped.c[i]);
   check((mask&1)||(s.v[i]==99&&s.d[i]==99));check((mask&2)||s.p[i]==99);check((mask&4)||s.c[i]==99);
  }
 }
 GfxScreen edge(1);edge.vectorPutLinePixel480x300(479,299,7,3,7,11);
 check(edge.v[480*300-1]==3&&edge.p[480*300-1]==7&&edge.c[480*300-1]==11);
 check(edge.v[480*300]==99&&edge.p[480*300]==99&&edge.c[480*300]==99);
 printf("checks=%d failures=%d\n",checks,failures);return failures?1:0;
}
'''.replace('METHODS', methods)
a.output.mkdir(parents=True, exist_ok=False)
cpp = a.output / 'lines.cpp'
cpp.write_text(fixture)
exe = a.output / 'lines.exe'
subprocess.run([str(a.compiler), '-std=c++17', '-O2', '-static', str(cpp), '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True)
