#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise actual CE saved-rectangle methods with bounded synthetic maps."""
import argparse
import hashlib
from pathlib import Path
import subprocess
from test_sci_mac_cels import block


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--compiler', type=Path, required=True)
    p.add_argument('--output', type=Path, required=True)
    a = p.parse_args()
    repo = Path(__file__).resolve().parents[2]
    source = (repo / 'engines/sci/graphics/screen.cpp').read_text()
    names = ['bitsGetMapRect', 'bitsGetDataSize', 'bitsSave', 'bitsSaveScreen',
             'bitsSaveDisplayScreen', 'bitsRestore', 'bitsRestoreScreen', 'bitsRestoreDisplayScreen']
    methods = [block(source, ('Common::Rect' if n == 'bitsGetMapRect' else 'int' if n == 'bitsGetDataSize' else 'void') + ' GfxScreen::' + n + '(') for n in names]
    declarations = '\n'.join(m.split('{', 1)[0].replace('GfxScreen::', '') + ';' for m in methods)
    fixture = r'''
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <vector>
#include <cstdint>
using byte=uint8_t;using uint16=uint16_t;
namespace Common {struct Rect {int16_t left,top,right,bottom;int width()const{return right-left;}int height()const{return bottom-top;}};}
enum {GFX_SCREEN_UPSCALED_480x300=1,GFX_SCREEN_MASK_VISUAL=1,GFX_SCREEN_MASK_PRIORITY=2,GFX_SCREEN_MASK_CONTROL=4};
struct GfxScreen {
 int _width,_displayWidth,_upscaledHires; int _upscaledWidthMapping[321],_upscaledHeightMapping[201];
 byte *_visualScreen,*_displayScreen,*_priorityScreen,*_controlScreen,*_paletteMapScreen=nullptr;
 DECLARATIONS
};
METHODS
int main(){long long checks=0,failures=0;
 for(int mode:{0,1,2})for(int mask=1;mask<8;mask++)for(Common::Rect r: {Common::Rect{0,0,320,200},Common::Rect{1,3,53,67},Common::Rect{299,189,320,200},Common::Rect{79,11,80,12}}){
  GfxScreen s; s._upscaledHires=mode;s._width=mode==1?480:320;s._displayWidth=mode==2?640:s._width;
  for(int x=0;x<=320;x++)s._upscaledWidthMapping[x]=mode==1?x*3/2:mode==2?x*2:x;
  for(int y=0;y<=200;y++)s._upscaledHeightMapping[y]=mode==1?y*3/2:mode==2?y*2:y;
  int height=mode==1?300:200,dh=mode==2?400:height;
  std::vector<byte> v(s._width*height),p=v,c=v,d(s._displayWidth*dh);
  for(size_t i=0;i<v.size();i++){v[i]=1+i%251;p[i]=1+(i*3)%251;c[i]=1+(i*7)%251;}
  for(size_t i=0;i<d.size();i++)d[i]=1+(i*11)%251;
  s._visualScreen=v.data();s._priorityScreen=p.data();s._controlScreen=c.data();s._displayScreen=d.data();
  auto ov=v,op=p,oc=c,od=d;int n=s.bitsGetDataSize(r,mask);std::vector<byte> bytes(n+32,0xa5);
  s.bitsSave(r,mask,bytes.data()+16);
  for(int i=0;i<16;i++){++checks;if(bytes[i]!=0xa5||bytes[n+16+i]!=0xa5)++failures;}
  std::fill(v.begin(),v.end(),0);std::fill(p.begin(),p.end(),0);std::fill(c.begin(),c.end(),0);std::fill(d.begin(),d.end(),0);
  s.bitsRestore(bytes.data()+16);
  int l=mode==1?r.left*3/2:r.left,t=mode==1?r.top*3/2:r.top;
  int rr=mode==1?r.right*3/2:r.right,b=mode==1?r.bottom*3/2:r.bottom;
  int expectedSize=sizeof(r)+1+(rr-l)*(b-t)*((mask&1?1:0)+(mask&2?1:0)+(mask&4?1:0));
  int dl=s._upscaledWidthMapping[r.left],dt=s._upscaledHeightMapping[r.top],dr=s._upscaledWidthMapping[r.right],db=s._upscaledHeightMapping[r.bottom];
  if(mask&1)expectedSize+=(dr-dl)*(db-dt);
  ++checks;if(n!=expectedSize)++failures;
  for(int y=0;y<height;y++)for(int x=0;x<s._width;x++){
   bool inside=x>=l&&x<rr&&y>=t&&y<b;int i=y*s._width+x;
   checks+=3;if(v[i]!=(inside&&(mask&1)?ov[i]:0))++failures;if(p[i]!=(inside&&(mask&2)?op[i]:0))++failures;if(c[i]!=(inside&&(mask&4)?oc[i]:0))++failures;
  }
  for(int y=0;y<dh;y++)for(int x=0;x<s._displayWidth;x++){
   bool inside=x>=dl&&x<dr&&y>=dt&&y<db;int i=y*s._displayWidth+x;
   ++checks;if(d[i]!=(inside&&(mask&1)?od[i]:0))++failures;
  }
 }
 printf("checks=%lld failures=%lld\n",checks,failures);return failures!=0;
}
'''.replace('DECLARATIONS', declarations).replace('METHODS', '\n'.join(methods))
    a.output.mkdir(parents=True, exist_ok=False)
    cpp = a.output / 'mac-bits.cpp'
    cpp.write_text(fixture)
    exe = a.output / 'mac-bits.exe'
    subprocess.run([str(a.compiler.resolve()), '-std=c++11', '-O2', '-static', str(cpp.resolve()), '-o', str(exe.resolve())], check=True)
    subprocess.run([str(exe.resolve())], check=True)
    print('methods_sha256=' + hashlib.sha256('\n'.join(methods).encode()).hexdigest())


if __name__ == '__main__':
    main()
