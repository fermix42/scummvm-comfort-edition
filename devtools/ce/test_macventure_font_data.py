#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile production font methods and compare every glyph with the accepted asset.

Uses an owned surface boundary, not a ScummVM runtime or reference interpreter.
Native engine checks separately verify the packaged integration.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[2]
ACCEPTED_SHA256 = '212b287e13d2acd144c53472f0281d505fecdf392cba17e47baffa6b7a898aa4'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    data = (ROOT / 'devtools/create_macventure/amiga/classic-topaz8.font').read_bytes()
    assert hashlib.sha256(data).hexdigest() == ACCEPTED_SHA256
    header = (ROOT / 'graphics/fonts/amigafont.h').read_text()
    declaration = header[header.index('class AmigaFont : public Font {'):header.index('} // End of namespace Graphics')]
    declaration = declaration.replace(' : public Font', '').replace(' override', '')
    declaration = declaration.replace('#include "common/pack-start.h"', '#pragma pack(push, 1)')
    declaration = declaration.replace('#include "common/pack-end.h"', '#pragma pack(pop)')
    source = (ROOT / 'graphics/fonts/amigafont.cpp').read_text()
    methods = source[source.index('AmigaFont::AmigaFont(const byte *data'):]
    harness = r'''
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using byte=uint8_t; using uint=unsigned; using uint16=uint16_t;
using uint32=uint32_t; using int16=int16_t;
static uint16 fromBE16(uint16 n) { return uint16((n << 8) | (n >> 8)); }
static uint32 fromBE32(uint32 n) { return (n >> 24) | ((n >> 8) & 0xff00) | ((n << 8) & 0xff0000) | (n << 24); }
#define FROM_BE_16 fromBE16
#define FROM_BE_32 fromBE32
#define MIN std::min
[[noreturn]] void error(const char *, ...) { abort(); }
namespace Common { class SeekableReadStream; }
namespace Graphics {
struct PixelFormat { int bytesPerPixel=1; static PixelFormat createFormatCLUT8() { return {}; } };
struct Surface {
 int w=0,h=0,pitch=0; byte *pixels=nullptr; PixelFormat format;
 void init(int width,int height,int stride,void *data,PixelFormat f) {
  w=width;h=height;pitch=stride;pixels=static_cast<byte *>(data);format=f;
 }
 void *getBasePtr(int x,int y) { return pixels+y*pitch+x*format.bytesPerPixel; }
};
DECLARATION
METHODS
int main(int argc,char **argv) {
 assert(argc==2); FILE *file=fopen(argv[1],"rb");assert(file);
 std::vector<byte> bytes(2732);assert(fread(bytes.data(),1,bytes.size(),file)==bytes.size());fclose(file);
 Graphics::AmigaFont font(bytes.data(),uint32(bytes.size()),true);
 // The font must survive destruction of the temporary member buffer.
 std::fill(bytes.begin(),bytes.end(),0);bytes.clear();bytes.shrink_to_fit();
 assert(font.getFontHeight()==8 && font.getMaxCharWidth()==8);
 for(uint32 c=0;c<=512;++c) {
  const uint32 chr=c==512 ? 0xffffffffU : c;
  printf("%u %d %d %d %d %d ",chr,font.getCharWidth(chr),font.getCharAdvanceWidth(chr),
         font.getCharInkWidth(chr),font.getCharDrawOffset(chr),font.getCharRenderWidth(chr));
  for(int bpp : {1,2,4}) {
   std::vector<uint32> storage(256,0);Graphics::Surface surface;Graphics::PixelFormat format;format.bytesPerPixel=bpp;
   surface.init(8,8,8*bpp,storage.data(),format);font.drawChar(&surface,chr,0,0,1);
   for(int y=0;y<8;++y) { unsigned row=0;
    for(int x=0;x<8;++x) { const byte *p=static_cast<byte *>(surface.getBasePtr(x,y));row=(row<<1)|(p[0]!=0); }
    printf("%02x",row);
   }
   printf(" ");
  }
  byte pixels[128]={};Graphics::Surface doubleHeight;doubleHeight.init(8,16,8,pixels,Graphics::PixelFormat::createFormatCLUT8());
  font.drawCharDoubleHeight(&doubleHeight,chr,0,0,1);
  for(int y=0;y<16;++y) { unsigned row=0;for(int x=0;x<8;++x)row=(row<<1)|(pixels[y*8+x]!=0);printf("%02x",row); }
  puts("");
 }
}
'''.replace('DECLARATION', declaration).replace('METHODS', methods)
    (args.out / 'probe.cpp').write_text(harness, encoding='utf-8')
    (args.out / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(font_data LANGUAGES CXX)\nadd_executable(probe probe.cpp)\ntarget_compile_features(probe PRIVATE cxx_std_14)\n')
    cmake = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe')
    subprocess.run([str(cmake), '-S', str(args.out), '-B', str(args.out / 'build'), '-G', 'Visual Studio 17 2022', '-A', 'x64'], check=True)
    subprocess.run([str(cmake), '--build', str(args.out / 'build'), '--config', 'Release'], check=True)
    output = subprocess.check_output([str(args.out / 'build/Release/probe.exe'), str(ROOT / 'devtools/create_macventure/amiga/classic-topaz8.font')], text=True)
    bitmap, modulo, locations = struct.unpack_from('>IHI', data, 14)
    for line in output.splitlines():
        values = line.split()
        c = int(values[0])
        glyph = c - 32 if 32 <= c <= 255 else 224
        offset, ink = struct.unpack_from('>HH', data, locations + glyph * 4)
        expected = bytes(sum(bool(data[bitmap + row * modulo + (offset + x) // 8] & (128 >> ((offset + x) % 8))) << (7 - x)
                             for x in range(8)) for row in range(8))
        assert list(map(int, values[1:6])) == [8, 8, ink, 0, 8], line
        assert values[6:9] == [expected.hex()] * 3, line
        assert values[9] == b''.join(bytes([row, row]) for row in expected).hex(), line
    assert len(output.splitlines()) == 513
    (args.out / 'receipt.json').write_text(json.dumps(dict(status='PASS', accepted_font_sha256=ACCEPTED_SHA256,
        glyph_cases=513, pixel_depths=[1, 2, 4], double_height=True, copied_resource_lifetime=True,
        metrics=True, production_methods_sha256=hashlib.sha256(methods.encode()).hexdigest(),
        evidence='Compiled production font methods against an owned surface, compared to independent bitmap decoding'), indent=2) + '\n')
    print('PASS: exact glyph pixels, metrics, double height and resource-buffer lifetime')


if __name__ == '__main__':
    main()
