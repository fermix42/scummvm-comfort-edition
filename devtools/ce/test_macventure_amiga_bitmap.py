# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the production bitmap functions with an owned synthetic surface.

No original resources are included. This is a source-function probe, not
whole-engine or original-interpreter equivalence evidence.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from test_macventure_amiga_contracts import extract_function


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    engine = repo / 'engines/macventure'
    signatures = ['void ImageAsset::blitInto(', 'bool ImageAsset::isPointInside(',
                  'int ImageAsset::getWidth(', 'int ImageAsset::getHeight(',
                  'Common::Point ImageAsset::getBoundsSize(']
    functions = [extract_function(engine / 'image.cpp', signature) for signature in signatures]
    helper = engine / 'amiga_bitmap.h'
    helpers = [extract_function(helper, signature) for signature in
               ['inline byte amigaBitmapColor(', 'inline byte amigaBitmapPixel(']]
    gui = extract_function(engine / 'amiga_gui.cpp', 'Common::Point AmigaGui::getObjMeasures(')
    harness = r"""
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>
using byte = uint8_t; using uint = unsigned; using ObjID = uint32_t;
#define MAX std::max
namespace Common {
struct Point { int x=0,y=0; Point() {} Point(int a,int b):x(a),y(b) {} };
struct Rect { Rect(int,int,int,int) {} };
}
namespace Graphics {
struct ManagedSurface {
 int w=3,h=2; std::vector<byte> pixels=std::vector<byte>(6,8);
 void *getBasePtr(int x,int y) { return &pixels.at(y*w+x); }
 void fillRect(Common::Rect,byte) { assert(false); }
};
}
namespace MacVenture {
enum BlitMode { kBlitDirect, kBlitBIC, kBlitOR, kBlitXOR };
enum AmigaBitmapStyle { kAmigaDejaVuBitmap, kAmigaUninvitedBitmap, kAmigaOccupancyBitmap };
constexpr byte kColorWhite=0,kColorBlack=1;
HELPERS
struct Container { uint getItemByteSize(uint) { return 0; } };
struct ImageAsset {
 bool _amiga=true;
 AmigaBitmapStyle _amigaBitmapStyle=kAmigaDejaVuBitmap;
 uint _planes=4,_maskPlanes=4,_id=0,_mask=1;
 uint _imgRowBytes=2,_imgBitWidth=2,_imgBitHeight=2;
 uint _maskRowBytes=2,_maskBitWidth=2,_maskBitHeight=2;
 std::vector<byte> _imgData{0x0f,0,0xf0,0},_maskData{0xff,0,0xff,0};
 Container *_container=nullptr;
 void blitInto(Graphics::ManagedSurface *,int,int,BlitMode);
 bool isPointInside(Common::Point);
 int getWidth(); int getHeight(); Common::Point getBoundsSize(bool) const;
 void blitDirect(Graphics::ManagedSurface *,int,int,const std::vector<byte>&,uint,uint,uint) { assert(false); }
 void blitBIC(Graphics::ManagedSurface *,int,int,const std::vector<byte>&,uint,uint,uint) { assert(false); }
 void blitOR(Graphics::ManagedSurface *,int,int,const std::vector<byte>&,uint,uint,uint) { assert(false); }
 void blitXOR(Graphics::ManagedSurface *,int,int,const std::vector<byte>&,uint,uint,uint) { assert(false); }
};
struct AmigaGui {
 ImageAsset *image=nullptr; ImageAsset *asset(ObjID) { return image; }
 Common::Point getObjMeasures(ObjID);
};
FUNCTIONS
GUI
}
int main() {
 using namespace MacVenture;
 for (auto style : {kAmigaDejaVuBitmap,kAmigaUninvitedBitmap}) {
  ImageAsset image; image._amigaBitmapStyle=style;
  Graphics::ManagedSurface surface;
  image.blitInto(&surface,0,0,kBlitBIC);
  assert(surface.pixels == std::vector<byte>({0,15,8,15,0,8}));
  surface.pixels.assign(6,8);image.blitInto(&surface,0,0,kBlitXOR);
  assert(surface.pixels == std::vector<byte>({15,0,8,0,15,8}));
  image._imgData.clear();image._imgBitWidth=image._imgBitHeight=0;
  AmigaGui gui{&image};auto size=gui.getObjMeasures(1);assert(size.x==2 && size.y==2);
  surface.pixels.assign(6,8);image.blitInto(&surface,0,0,kBlitBIC);
  assert(surface.pixels == std::vector<byte>({0,0,8,0,0,8}));
  image._maskData.clear();image._maskBitWidth=image._maskBitHeight=0;
  size=gui.getObjMeasures(1);assert(!size.x && !size.y);
  ImageAsset noMask;noMask._amigaBitmapStyle=style;noMask._maskData.clear();
  assert(noMask.isPointInside(Common::Point(0,0)));assert(noMask.isPointInside(Common::Point(1,0)));
  assert(!noMask.isPointInside(Common::Point(-1,0)));assert(!noMask.isPointInside(Common::Point(2,0)));
  noMask._planes=3;noMask._imgData={0x80,0,0,0};surface.pixels.assign(6,8);
  noMask.blitInto(&surface,0,0,kBlitBIC);assert(surface.pixels[0]==9 && surface.pixels[1]==8);
 }
 for (uint depth=1;depth<=4;++depth) {
  ImageAsset image;image._amigaBitmapStyle=kAmigaOccupancyBitmap;image._planes=depth;
  image._imgData={0x1f,0,0,0};image._maskData.assign(4,0);
  assert(image.isPointInside(Common::Point(0,0)));assert(!image.isPointInside(Common::Point(0,1)));
  Graphics::ManagedSurface surface;image.blitInto(&surface,0,0,kBlitBIC);
  assert(surface.pixels[0]==(8 & ((1U<<depth)-1)));assert(surface.pixels[1]==((1U<<depth)-1));
  assert(surface.pixels[3]==8);
  image.blitInto(&surface,0,0,kBlitXOR);assert(surface.pixels[0]==((8 & ((1U<<depth)-1))^15));
  if(depth==4)assert(surface.pixels[1]==0);
 }
 ImageAsset clipped;Graphics::ManagedSurface surface;clipped.blitInto(&surface,-1,-1,kBlitBIC);
 assert(surface.pixels==std::vector<byte>({0,8,8,8,8,8}));
 ImageAsset shortMask;shortMask._maskBitHeight=1;shortMask._maskData.resize(2);
 shortMask.blitInto(&surface,0,0,kBlitXOR); // Owned row safety, no second-row mask read.
 puts("PASS: production raster phases, mask-only dimensions, depth/occupancy, point hit and owned clipping");
}
""".replace('HELPERS', '\n'.join(helpers)).replace('FUNCTIONS', '\n'.join(functions)).replace('GUI', gui)
    (out / 'probe.cpp').write_text(harness)
    (out / 'CMakeLists.txt').write_text(
        'cmake_minimum_required(VERSION 3.16)\nproject(amiga_bitmap LANGUAGES CXX)\n'
        'add_executable(probe probe.cpp)\ntarget_compile_features(probe PRIVATE cxx_std_14)\n')
    cmake = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe')
    subprocess.run([str(cmake), '-S', str(out), '-B', str(out / 'build'), '-G',
                    'Visual Studio 17 2022', '-A', 'x64'], check=True)
    subprocess.run([str(cmake), '--build', str(out / 'build'), '--config', 'Release'], check=True)
    result = subprocess.run([str(out / 'build/Release/probe.exe')], check=True, capture_output=True, text=True)
    (out / 'receipt.json').write_text(json.dumps({
        'result': 'PASS', 'stdout': result.stdout,
        'functions': {signature: hashlib.sha256(body.encode()).hexdigest()
                      for signature, body in zip(signatures, functions)},
        'limits': 'Actual production functions with owned synthetic bitmap/surface boundaries; not native-engine execution or original-equivalence qualification.'}, indent=2) + '\n')
    print(result.stdout)


if __name__ == '__main__':
    main()
