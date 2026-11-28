#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Requires Unicorn >= 2 with M68000 support. No original interpreter or music
# is distributed. The generated corpus contains private game resources.
from pathlib import Path
import sys, struct, json, hashlib
import argparse, os
parser=argparse.ArgumentParser(description='Execute original KQ2 ST sound routines on a Unicorn M68000 and export register traces.')
parser.add_argument('--interpreter',type=Path,required=True,help='Original extracted KQ.PRG (kept private)')
parser.add_argument('--game',type=Path,required=True,help='Directory containing extracted kq2st1.img and kq2st2.img')
parser.add_argument('--output',type=Path,required=True,help='Private output prefix for .json and .bin')
args=parser.parse_args()
from unicorn import *
from unicorn.m68k_const import *
prg=args.interpreter.read_bytes()
if hashlib.sha256(prg).hexdigest() != '7b39211f615672eb5efc027d0d192eb9b3c535b5f6278801fcfcacd432e1c51e':
 raise SystemExit('This oracle supports only the verified KQ2 ST 1.0 interpreter')
a=(args.game/'kq2st1.img').read_bytes(); b=(args.game/'kq2st2.img').read_bytes()
def sound(n):
 x,y,z=a[73221+3*n:73224+3*n]
 off=(((x&63)*2+((y>>1)&1))*9+(y>>2)-1)*512+((y&1)<<8)+z
 disk=b if x>>6==2 else a
 assert disk[off:off+2]==b'\x12\x34'
 size=int.from_bytes(disk[off+3:off+5],'little')
 return disk[off+5:off+5+size]
def oracle(data,enabled=True,stop_tick=None):
 u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
 u.mem_map(0,0x40000);u.mem_write(0,prg[28:]);u.reg_write(UC_M68K_REG_SR,0x2000)
 u.mem_write(0x86ba,struct.pack('>BBIH',0,0,0x20000,len(data)))
 u.mem_write(0x8704,b'\0\1');u.mem_write(0x20000,data);u.mem_write(0x8c0a,bytes([int(enabled)]))
 regs=[0]*16;writes=[];tick=0
 def hook(u,addr,size,unused):
  if addr!=0x4a38:return
  sp=u.reg_read(UC_M68K_REG_A7);ret,reg,val=struct.unpack('>IHH',bytes(u.mem_read(sp,8)))
  if reg&128:
   regs[reg&15]=val&255;writes.append([tick,reg&15,val&255])
  else:u.reg_write(UC_M68K_REG_D0,regs[reg&15])
  u.reg_write(UC_M68K_REG_A7,sp+4);u.reg_write(UC_M68K_REG_PC,ret)
 u.hook_add(UC_HOOK_CODE,hook)
 def call(addr,args=b''):
  u.reg_write(UC_M68K_REG_A7,0x30000);u.mem_write(0x30000,struct.pack('>I',0x2ff00)+args)
  u.emu_start(addr,0x2ff00,count=100000)
  assert u.reg_read(UC_M68K_REG_PC)==0x2ff00
 call(0x6652,struct.pack('>HH',0,20));finish=None
 for tick in range(1,30000):
  state=u.mem_read(0x91f6,1)[0]
  if stop_tick==tick:call(0x6770);state=u.mem_read(0x91f6,1)[0]
  call(0x66fc if state==1 else 0x3a14)
  if u.mem_read(0x8485+20,1)[0] and finish is None:finish=tick
  if u.mem_read(0x91f6,1)[0]==0:break
 else:raise AssertionError('timeout')
 h=2166136261
 for _,r,v in writes:
  h=((h^r)*16777619)&0xffffffff;h=((h^v)*16777619)&0xffffffff
 return {'completion_tick':finish,'silence_tick':tick,'writes':len(writes),'register_hash':h,'trace':writes}
if __name__=='__main__':
 results=[]
 for n in range(44):
  if a[73221+3*n:73224+3*n]==b'\xff'*3:continue
  data=sound(n);r=oracle(data);r.update(resource=n,size=len(data),sha256=hashlib.sha256(data).hexdigest());results.append(r)
 report={'original_prg_sha256':hashlib.sha256(prg).hexdigest(),'clock':'50 Hz system timer / 3','resources':results}
 args.output.with_suffix('.json').write_text(json.dumps(report,indent=2))
 with args.output.with_suffix('.bin').open('wb') as f:
  f.write(struct.pack('<II',0x31545341,len(results)))
  for r in results:
   data=sound(r['resource'])
   f.write(struct.pack('<II',r['resource'],len(data)));f.write(data)
   f.write(struct.pack('<III',r['completion_tick'],r['silence_tick'],r['writes']))
   for row in r['trace']:f.write(struct.pack('<III',*row))
 print([(r['resource'],r['completion_tick'],r['writes'],r['register_hash']) for r in results])
