#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the native Mac cel drawing branch against bounded synthetic maps.

This checks actual CE source with a screen fixture, not full-engine gameplay.
No game assets, interpreter bytes or private reference receipts are required.
"""
import argparse
import hashlib
from pathlib import Path
import subprocess


def block(source, start):
    begin = source.index(start)
    end = source.index('{', begin) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[begin:end]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--compiler', type=Path, required=True)
    p.add_argument('--output', type=Path, required=True)
    a = p.parse_args()
    repo = Path(__file__).resolve().parents[2]
    source = (repo / 'engines/sci/graphics/view.cpp').read_text()
    draw = source.split('void GfxView::draw(', 1)[1]
    branch = block(draw, 'if (_macSci0Hires)')
    low = block(draw, 'if (_screen->getUpscaledHires() == GFX_SCREEN_UPSCALED_480x300)')
    fixture = r'''
#include <algorithm>
#include <cstdio>
#include <vector>
using byte=unsigned char;
template<typename T>T MIN(T a,T b){return std::min(a,b);}
namespace Common {
struct Rect {
 int left=0,top=0,right=0,bottom=0;
 Rect(){} Rect(int w,int h):right(w),bottom(h){}
 Rect(int l,int t,int r,int b):left(l),top(t),right(r),bottom(b){}
 int width()const{return right-left;} int height()const{return bottom-top;}
 void clip(const Rect&r){left=std::max(left,r.left);top=std::max(top,r.top);right=std::min(right,r.right);bottom=std::min(bottom,r.bottom);}
}; }
enum { GFX_SCREEN_UPSCALED_480x300=1 };
struct Screen {
 struct Driver { byte convertMacSci0HiresPixel(byte c,int,int){return c;} } driver;
 Driver *gfxDriver(){return &driver;}
 std::vector<byte> visual=std::vector<byte>(480*300,99), priority=visual;
 int invalid=0;
 int getUpscaledHires(){return 1;} int getDisplayWidth(){return 480;} int getDisplayHeight(){return 300;}
 byte vectorGetPriority(int x,int y){if(x<0||x>=480||y<0||y>=300){++invalid;return 255;}return priority[y*480+x];}
 byte getPriority(int x,int y){return vectorGetPriority(x*3/2,y*3/2);}
 void vectorPutPixel(int x,int y,byte mask,byte color,byte pri,byte){if(x<0||x>=480||y<0||y>=300){++invalid;return;}visual[y*480+x]=color;if(mask&2)priority[y*480+x]=pri;}
 void putPixel(int x,int y,byte mask,byte color,byte pri,byte ctl){for(int dy=0;dy<1+(y&1);++dy)for(int dx=0;dx<1+(x&1);++dx)vectorPutPixel(x*3/2+dx,y*3/2+dy,mask,color,pri,ctl);}
};
struct View {
 explicit View(Screen *s):_screen(s){}
 struct Resource { byte getUint8At(int){return 2;} } resource;
 Resource *_resource=&resource;
 Screen *_screen;
 bool _macSci0Hires=true;
 struct Mapping { bool enabled=false;operator bool()const{return enabled;} byte operator[](int i)const{return i^15;} } _EGAmapping;
 byte getMappedColor(byte c,int,int,int,int){return c;}
 void draw(const Common::Rect &rect,const Common::Rect &clipRect,const Common::Rect &clipRectTranslated,
           const std::vector<byte>&bitmap,int celWidth,int celHeight,byte clearKey,byte priority,byte drawMask){
 int scaleSignal=0,palette=0;
 BRANCH
 }
 void drawLow(const Common::Rect &rect,const Common::Rect &clipRect,const Common::Rect &clipRectTranslated,
           const std::vector<byte>&bitmap,int celWidth,int celHeight,byte clearKey,byte priority,byte drawMask){
 int scaleSignal=0,palette=0;
 LOW
 }
};
int main(){int checks=0,failures=0;
 for(int originX: {0,1,14,200,310})for(int originY: {0,1,20,190})
 for(int width: {1,2,3,52,223})for(int height: {1,2,19,64})for(bool remap:{false,true}) {
  Screen s;View v{&s};std::vector<byte> bitmap(width*height);
  v._EGAmapping.enabled=remap;
  for(int y=0;y<height;y++)for(int x=0;x<width;x++)bitmap[y*width+x]=(x+3*y)%16;
  for(int y=0;y<300;y++)for(int x=0;x<480;x++)s.priority[y*480+x]=((x+y)%3==0)?7:2;
  Common::Rect r(originX,originY,originX+(width*2+2)/3,originY+(height*2+2)/3);
  Common::Rect clip=r;clip.clip(Common::Rect(320,200));
  v.draw(r,clip,clip,bitmap,width,height,0,5,3);
  int left=originX*3/2,top=originY*3/2;
  for(int y=0;y<300;y++)for(int x=0;x<480;x++){
   byte expected=99;
   if(x>=left&&x<left+width&&y>=top&&y<top+height){byte c=bitmap[(y-top)*width+x-left];if(c&&((x+y)%3!=0))expected=remap?(c^15):c;}
   ++checks;if(s.visual[y*480+x]!=expected)++failures;
  }
  ++checks;if(s.invalid)++failures;
 }
 for(int originX:{0,1,14,200,310})for(int originY:{0,1,20,190})
 for(int width:{1,2,3,52,223})for(int height:{1,2,19,64})for(bool remap:{false,true}){
  Screen s;View v(&s);v._macSci0Hires=false;v._EGAmapping.enabled=remap;
  std::vector<byte> bitmap(width*height);
  for(int y=0;y<height;y++)for(int x=0;x<width;x++)bitmap[y*width+x]=(x+3*y)%16;
  for(int y=0;y<300;y++)for(int x=0;x<480;x++)s.priority[y*480+x]=((x+y)%3==0)?7:2;
  Common::Rect r(originX,originY,originX+width,originY+height),clip=r;clip.clip(Common::Rect(320,200));
  v.drawLow(r,clip,clip,bitmap,width,height,0,5,3);
  for(int y=0;y<300;y++)for(int x=0;x<480;x++){
   int sx=(2*x+1)/3,sy=(2*y+1)/3;byte expected=99;
   if(sx>=originX&&sx<originX+width&&sy>=originY&&sy<originY+height){
    byte c=bitmap[(sy-originY)*width+sx-originX];
    if(c&&((sx*3/2+sy*3/2)%3!=0))expected=remap?(c^15):c;
   }
   ++checks;if(s.visual[y*480+x]!=expected)++failures;
  }
  ++checks;if(s.invalid)++failures;
 }
 printf("checks=%d failures=%d\n",checks,failures);return failures!=0;
}
'''.replace('BRANCH', branch).replace('LOW', low)
    a.output.mkdir(parents=True, exist_ok=False)
    cpp = a.output / 'mac-cels.cpp'
    cpp.write_text(fixture)
    exe = a.output / 'mac-cels.exe'
    subprocess.run([str(a.compiler.resolve()), '-std=c++11', '-O2', '-static', str(cpp.resolve()), '-o', str(exe.resolve())], check=True)
    subprocess.run([str(exe.resolve())], check=True)
    print('drawing_branch_sha256=' + hashlib.sha256(branch.encode()).hexdigest())
    print('low_resolution_branch_sha256=' + hashlib.sha256(low.encode()).hexdigest())


if __name__ == '__main__':
    main()
