"""Compile the production container reader with a bounded recording stream.
Checks short final length words, truncation, and optionally every real item byte.
No game executable is run. --baseline reproduces the old short-read failure.
"""
from pathlib import Path
import argparse,importlib.util,subprocess,struct,json,hashlib
p=argparse.ArgumentParser();p.add_argument('--out',type=Path,required=True);p.add_argument('--container',type=Path,action='append',default=[]);p.add_argument('--baseline',action='store_true');a=p.parse_args()
repo=Path(__file__).resolve().parents[2];out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
(out/'macventure').mkdir(exist_ok=True);(out/'common').mkdir(exist_ok=True)
header='\n#pragma once\n#include <vector>\n#include <string>\n#include <fstream>\n#include <iterator>\n#include <algorithm>\n#include <stdexcept>\n#include <cstdio>\n#include <cstdint>\nusing int64=int64_t;using uint=unsigned int;using byte=uint8_t;using uint8=uint8_t;using uint16=uint16_t;using uint32=uint32_t;\n#define debugC(...) ((void)0)\n#define error(...) throw std::runtime_error("container error")\nnamespace Common {\nstruct Path {std::string p;Path(const char*s):p(s){}Path(){}std::string toString()const{return p;}};\ntemplate<class T>using Array=std::vector<T>;\nclass SeekableReadStream {public:std::vector<byte>d;int64_t p=0;SeekableReadStream(std::vector<byte> b):d(std::move(b)){}int64_t size(){return d.size();}int64_t pos(){return p;}bool seek(int64_t n,int mode=SEEK_SET){p=mode==SEEK_CUR?p+n:n;return true;}uint32 read(void* dst,uint32 n){n=std::min<uint32>(n,(uint32)(d.size()-p));std::copy_n(d.data()+p,n,(byte*)dst);p+=n;return n;}byte readByte(){return p<(int64_t)d.size()?d[p++]:0;}uint16 readUint16BE(){uint16 a=readByte();return (a<<8)|readByte();}uint32 readUint32BE(){uint32 a=readUint16BE();return (a<<16)|readUint16BE();}SeekableReadStream*readStream(int64_t n){n=std::min<int64_t>(n,d.size()-p);auto*r=new SeekableReadStream(std::vector<byte>(d.begin()+p,d.begin()+p+n));p+=n;return r;}};\nclass File {bool opened=false;public:bool open(const Path&){opened=true;return true;}bool isOpen(){return opened;}void close(){opened=false;}};\nstruct MacResManager {static SeekableReadStream*openFileOrDataFork(const Path&p){std::ifstream f(p.p,std::ios::binary);return new SeekableReadStream(std::vector<byte>(std::istreambuf_iterator<char>(f),{}));}};\n}\nnamespace MacVenture {struct ItemGroup {uint32 bitOffset,offset;uint32 lengths[64];};using ContainerHeader=uint32;\nclass Container {public:Container(const Common::Path&);~Container();uint32 getItemByteSize(uint32);Common::SeekableReadStream*getItem(uint32);protected:bool _simplified;uint _lenObjs,_numObjs;ContainerHeader _header;Common::Array<uint16>_huff;Common::Array<uint8>_lens;Common::Array<ItemGroup>_groups;Common::Path _filename;Common::File _file;Common::SeekableReadStream*_res;};}\n'

(out/'macventure/container.h').write_text(header)
(out/'common/macresman.h').write_text('#include "macventure/container.h"\n')
source=repo/'engines/macventure/container.cpp'
if a.baseline:
 source=out/'container-before.cpp';source.write_bytes(subprocess.check_output(['git','show','HEAD:engines/macventure/container.cpp'],cwd=repo))
main=r'''#include "SOURCE"
int main(int argc,char**argv){try{MacVenture::Container c{Common::Path(argv[1])};uint32 count=(uint32)std::stoul(argv[2]);for(uint32 i=0;i<count;++i){auto n=c.getItemByteSize(i);auto*r=c.getItem(i);printf("%u %u ",i,n);for(uint32 j=0;j<n;++j)printf("%02x",r->readByte());puts("");delete r;}return 0;}catch(const std::exception&e){fprintf(stderr,"%s\n",e.what());return 2;}}
'''.replace('SOURCE',source.as_posix())
(out/'probe.cpp').write_text(main)
(out/'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(macventure_container_regression LANGUAGES CXX)\nadd_executable(probe probe.cpp)\ntarget_include_directories(probe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")\n')
cm=r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
subprocess.run([cm,'-S',str(out),'-B',str(out/'build'),'-G','Visual Studio 17 2022','-A','x64'],check=True)
subprocess.run([cm,'--build',str(out/'build'),'--config','Release'],check=True)
def read(path,count):
 r=subprocess.run([str(out/'build/Release/probe.exe'),str(path),str(count)],capture_output=True,text=True,timeout=30)
 if r.returncode:return r,[]
 return r,[bytes.fromhex(line.split(maxsplit=2)[2]) if len(line.split(maxsplit=2))>2 else b'' for line in r.stdout.splitlines()]
program=bytes.fromhex('890d83058c98890800bc89054abc');results=[]
for tail in [1,2,3,4]:
 path=out/f'final-word-{tail}.bin'
 table=struct.pack('>H',1)+struct.pack('>15H',0x8000,*([65535]*14))+bytes([0x41]+[0]*15)
 table+=(54*8).to_bytes(3,'big')+bytes(3)+b'\x60'+bytes(tail-1)
 path.write_bytes(struct.pack('>I',0x80000000|(4+len(program)))+program+table)
 r,items=read(path,1);matched=r.returncode==0 and items==[program];results.append({'case':f'final-word-{tail}','passed':matched})
if a.baseline:
 assert not all(x['passed'] for x in results),'Baseline did not reproduce short-word corruption'
 print('PASS: baseline reproduces final-word corruption',results);raise SystemExit(0)
assert all(x['passed'] for x in results),results
# Same table with an actual length code longer than the remaining data must fail.
path=out/'truncated-code.bin';data=bytearray((out/'final-word-1.bin').read_bytes());data[4+len(program)+32]=0xf1;path.write_bytes(data)
r,_=read(path,1);assert r.returncode==2;results.append({'case':'truncated-code','passed':True})
spec=importlib.util.spec_from_file_location('exporter',repo/'devtools/macventure_export_all.py');exporter=importlib.util.module_from_spec(spec);spec.loader.exec_module(exporter)
for path in a.container:
 expected=exporter.parse_container(path)['items'];r,items=read(path,len(expected));assert r.returncode==0,(path,r.stderr)
 assert items==[row['data'] for row in expected],str(path)
 results.append({'case':str(path),'items':len(items),'passed':True})
receipt={'result':'PASS','source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),'results':results}
(out/'receipt.json').write_text(json.dumps(receipt,indent=2));print(json.dumps(receipt,indent=2))
