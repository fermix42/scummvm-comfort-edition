#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute original restore metadata loop51d4..520a, including real6cb0.

Stops before resource-heap rebuilding. No helper is stubbed. Does not qualify
file I/O, whole restore, graphics rebuilding or the following movement frame.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY
from agi_atarist_frames_differential import view_bytes


def capture(prg):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000);u.mem_map(0,0x100000)
    text,data=struct.unpack_from('>II',prg,2);u.mem_write(0,prg[28:28+text+data])
    u.mem_write(0x919a,struct.pack('>I',0x26000));u.mem_write(0x8712,struct.pack('>I',0x26000));u.mem_write(0x86fc,struct.pack('>H',1));u.mem_write(0x8706,struct.pack('>H',36))
    u.mem_write(0x20000,view_bytes());u.mem_write(0x8732+254*4,struct.pack('>I',0x20000))
    results=[]
    for step,period,count in ((4,7,5),(0,0,0),(255,255,255)):
        obj=bytearray(66);struct.pack_into('>HHHH',obj,0,4,0,100,100);struct.pack_into('>H',obj,8,254)
        struct.pack_into('>HH',obj,0x26,99,99);struct.pack_into('>HHH',obj,0x2e,step,period,count);struct.pack_into('>H',obj,0x3c,0x55)
        u.mem_write(0x26000,bytes(obj));u.reg_write(UC_M68K_REG_SR,0x2000);u.reg_write(UC_M68K_REG_A7,0xf0000)
        u.emu_start(0x51d4,0x520a,count=10000);assert u.reg_read(UC_M68K_REG_PC)==0x520a
        after=bytes(u.mem_read(0x26000,66));values=struct.unpack_from('>HHH',after,0x2e)
        results.append(dict(before=dict(step=step,period=period,count=count),after=dict(step=values[0],period=values[1],count=values[2]),previous=struct.unpack_from('>HH',after,0x26),flags=struct.unpack_from('>H',after,0x3c)[0]))
    return dict(original_interpreter_sha256=IDENTITY,result='PASS',metadata_stage='51d4..520a',original_helpers=['6cb0','6e34','6e60','6ec8','6f42'],stubbed_helpers=[],results=results,limitations=['Post-payload metadata stage only; resource/disk/graphics/full restoration excluded'])


def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--interpreter',type=Path,required=True);ap.add_argument('--output',type=Path,required=True);a=ap.parse_args()
    p=a.interpreter.read_bytes();assert hashlib.sha256(p).hexdigest()==IDENTITY;r=capture(p);a.output.write_text(json.dumps(r,indent=2)+'\n');print(json.dumps(r))

if __name__=='__main__':main()
