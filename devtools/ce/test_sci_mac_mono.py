#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile Macintosh monochrome pattern handling against synthetic resources."""
import argparse
from pathlib import Path
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
repo = Path(__file__).resolve().parents[2]
a.output.mkdir(parents=True, exist_ok=False)
source = r'''
#include <cstdint>
#include <cstdio>
#include <vector>
using byte=uint8_t;using uint=unsigned;using uint16=uint16_t;using uint32=uint32_t;
#include "engines/sci/graphics/macmono.h"
int main(){
 std::vector<byte> b(258,0);uint16 patterns[128];
 for(int i=0;i<128;i++){
  patterns[i]=i<8?0xffff:i>=120?0xf000:(0xf000|(1<<(i%12)));
  b[2+2*i]=patterns[i]>>8;b[3+2*i]=patterns[i];
 }
 int checks=0, failures=0;
 auto check=[&](bool v){++checks;if(!v)++failures;};
 check(Sci::findMacSci0Patterns(b.data(),b.size())==2);
 for(int size=0;size<258;size++)check(Sci::findMacSci0Patterns(b.data(),size)==-1);
 auto duplicate=b;duplicate.insert(duplicate.end(),b.begin(),b.end());
 check(Sci::findMacSci0Patterns(duplicate.data(),duplicate.size())==-1);
 for(int i=0;i<128;i++){
  auto damaged=b;damaged[2+2*i]&=0x7f;
  check(Sci::findMacSci0Patterns(damaged.data(),damaged.size())==-1);
 }
 for(int y=0;y<300;y++)for(int x=0;x<480;x++){
  check(Sci::macSci0MonoPixel(patterns,0,x,y)==0);
  check(Sci::macSci0MonoPixel(patterns,15,x,y)==1);
  check(Sci::macSci0MonoCelPixel(patterns,0,x,y)==0);
  check(Sci::macSci0MonoCelPixel(patterns,15,x,y)==15);
  for(int c=1;c<15;c++){
   // A single marked column per pattern row tests polarity and orientation.
   int marked=(c*8+(y%8))%12;
   check(Sci::macSci0MonoPixel(patterns,c,x,y)==(x%12==11-marked?0:1));
   check(Sci::macSci0MonoCelPixel(patterns,c,x,y)==(marked<8&&x%8==7-marked?0:15));
  }
 }
 printf("checks=%d failures=%d\n",checks,failures);return failures?1:0;
}
'''
cpp = a.output / 'mono.cpp'
cpp.write_text(source)
exe = a.output / 'mono.exe'
subprocess.run([str(a.compiler), '-std=c++17', '-O2', '-static', '-I', str(repo), str(cpp), '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True)
