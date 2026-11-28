#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bounded original relocation searches; non-return is censored, not infinity.
No helper stubs. A single open priority pixel or an entirely blocked scene.
"""
import argparse,hashlib,json,struct
from pathlib import Path
from audit_agi_atarist import IDENTITY
TARGETS=((1,38),(100,100),(127,165),(128,165),(158,167),None,((129,37),(129,166)))
def capture(prg):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D7
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000);u.mem_map(0,0x80000)
    t,d=struct.unpack_from('>II',prg,2);image=prg[28:28+t+d];results=[];observed={}
    def hook(cpu,address,size,unused):
        if address!=0x293c:return
        observed['checks']+=1
        observed['hash'].update(bytes(cpu.mem_read(0x26046,4)))
        if cpu.reg_read(UC_M68K_REG_D7)&65535>=256:observed['after_rollover']+=1
    u.hook_add(UC_HOOK_CODE,hook)
    for target in TARGETS:
        u.mem_write(0,image);u.mem_write(t+d,bytes(0x9400-t-d))
        u.mem_write(0x9030,struct.pack('>I',0x50000));u.mem_write(0x8d9a,struct.pack('>168H',*(160*y for y in range(168))))
        u.mem_write(0x919a,struct.pack('>I',0x26000));u.mem_write(0x8712,struct.pack('>II',0x26000,0x26042));u.mem_write(0x86fc,struct.pack('>H',2))
        u.mem_write(0x26000,bytes(132));obj=bytearray(66)
        struct.pack_into('>HHH',obj,2,1,0,37);struct.pack_into('>I',obj,0x1a,0x20000)
        struct.pack_into('>HHHH',obj,0x26,0,37,1,1);struct.pack_into('>HH',obj,0x3a,4,5)
        u.mem_write(0x26042,bytes(obj));u.mem_write(0x20000,bytes([1]));u.mem_write(0x8706,struct.pack('>H',36))
        plane=bytearray(26880)
        opens=target if target and isinstance(target[0],tuple) else (target,) if target else ()
        for point in opens:plane[point[1]*160+point[0]]=4
        u.mem_write(0x50000,bytes(plane));u.mem_write(0x8489,bytes([17]));u.mem_write(0x848f,bytes([23]))
        observed.update(checks=0,after_rollover=0,hash=hashlib.sha256())
        u.reg_write(UC_M68K_REG_SR,0x2000);u.reg_write(UC_M68K_REG_D7,0);u.reg_write(UC_M68K_REG_A7,0x70000)
        u.mem_write(0x70000,struct.pack('>II',0x6ff00,0x26042));u.emu_start(0x27c8,0x6ff00,count=10000000)
        returned=u.reg_read(UC_M68K_REG_PC)==0x6ff00
        result=dict(target=target,returned=returned,candidate_checks=observed['checks'],checks_after_byte_rollover=observed['after_rollover'],candidate_trace_sha256=observed['hash'].hexdigest(),position=list(struct.unpack('>hh',bytes(u.mem_read(0x26046,4)))),pc=hex(u.reg_read(UC_M68K_REG_PC)))
        if returned:assert tuple(result['position']) in opens
        assert bytes(u.mem_read(0x50000,26880))==plane
        results.append(result)
    return results
def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--interpreter',type=Path,required=True);a.add_argument('--output',type=Path,required=True);args=a.parse_args()
    assert not args.output.exists();p=args.interpreter.read_bytes();assert hashlib.sha256(p).hexdigest()==IDENTITY
    result=dict(original_interpreter_sha256=IDENTITY,stubbed_helpers=[],instruction_budget=10000000,records=capture(p),limitations=['Budget-exhausted searches do not prove nontermination','Synthetic width1/height1,NPC start0,37,fixed4,horizon36','No graphics or unsafe host-memory reproduction'])
    args.output.write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))
if __name__=='__main__':main()
