#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Observe original accepted geometry and out-of-plane reads, not host emulation.
No helper stubs. Synthetic mapped memory confines all original accesses.
"""
import argparse,hashlib,json,struct
from pathlib import Path
from audit_agi_atarist import IDENTITY
GEOMETRIES=((0,0,1,1),(80,-1,6,32),(80,-31,6,32),(80,-32,6,32),(32767,100,2,32),(32767,100,49,32),(160,100,1,32),(158,167,1,32),(159,167,1,32),(0,168,1,32))
def capture(prg):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0,UC_M68K_REG_D1,UC_M68K_REG_A1,UC_M68K_REG_A2
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000);u.mem_map(0,0x80000)
    t,d=struct.unpack_from('>II',prg,2);u.mem_write(0,prg[28:28+t+d]);u.mem_write(0x50000,bytes([4])*26880)
    u.mem_write(0x9030,struct.pack('>I',0x50000));u.mem_write(0x8d9a,struct.pack('>168H',*(160*y for y in range(168))))
    reads=[]
    def hook(cpu,address,size,unused):
        if address not in (0x1c30,0x1c42,0x1c6c):return
        if address==0x1c6c:
            pointer=cpu.reg_read(UC_M68K_REG_A2);region=(0x50000,0x50000+26880);name='priority-plane'
        else:
            offset=cpu.reg_read(UC_M68K_REG_D1)&65535;offset=offset if offset<32768 else offset-65536
            pointer=cpu.reg_read(UC_M68K_REG_A1)+offset
            region=(0x8eea,0x8eea+168) if address==0x1c30 else (0x8d9a,0x8d9a+336);name='priority-table' if address==0x1c30 else 'row-table'
        reads.append(dict(pc=hex(address),region=name,offset=pointer-region[0],in_bounds=region[0]<=pointer<region[1]))
    u.hook_add(UC_HOOK_CODE,hook)
    def call(address):
        u.reg_write(UC_M68K_REG_SR,0x2000);u.reg_write(UC_M68K_REG_A7,0x70000);u.mem_write(0x70000,struct.pack('>II',0x6ff00,0x26000))
        u.emu_start(address,0x6ff00,count=10000);assert u.reg_read(UC_M68K_REG_PC)==0x6ff00
        return u.reg_read(UC_M68K_REG_D0)&65535
    call(0x1bec);results=[]
    for x,y,w,h in GEOMETRIES:
        for fixed in (0,1):
            obj=bytearray(66);struct.pack_into('>Hhh',obj,2,1,x,y);struct.pack_into('>I',obj,0x1a,0x20000)
            struct.pack_into('>HH',obj,0x2a,w,h);struct.pack_into('>HH',obj,0x3a,4,8|(4 if fixed else 0))
            u.mem_write(0x26000,bytes(obj));u.mem_write(0x20000,bytes([w]));u.mem_write(0x8706,struct.pack('>H',36));reads.clear()
            valid=call(0x293c)
            if valid:call(0x1c10)
            results.append(dict(x=x,y=y,width=w,height=h,fixed=fixed,ignore_horizon=True,original_position_valid=bool(valid),reads=reads[:],out_of_bounds_reads=any(not r['in_bounds'] for r in reads)))
    return results
def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--interpreter',type=Path,required=True);a.add_argument('--output',type=Path,required=True);args=a.parse_args();assert not args.output.exists()
    p=args.interpreter.read_bytes();assert hashlib.sha256(p).hexdigest()==IDENTITY
    report=dict(original_interpreter_sha256=IDENTITY,stubbed_helpers=[],results=capture(p),limitations=['Out-of-range original reads are evidence for a safe host boundary, not a behavior to reproduce','Only predicate/priority stages; no original graphics writes'])
    args.output.write_text(json.dumps(report,indent=2)+'\n');print([(r['x'],r['y'],r['width'],r['fixed'],r['original_position_valid'],r['out_of_bounds_reads']) for r in report['results']])
if __name__=='__main__':main()
