#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute bounded original object-list initialization and room-transition stages.

Original-only evidence. No CE equivalence is claimed by this tool. Proprietary
code stays private. The room case stops before resource loading at4218.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY


def capture(prg):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A6,UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0
    text,data=struct.unpack_from('>II',prg,2)
    image=prg[28:28+text+data]
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0,0x80000)
    stubs=set()
    calls=[]
    draws=0
    def hook(cpu,address,size,context):
        nonlocal draws
        if address==0x4daa: draws+=1
        if address not in stubs:
            return
        calls.append(hex(address))
        sp=cpu.reg_read(UC_M68K_REG_A7)
        ret=int.from_bytes(cpu.mem_read(sp,4),'big')
        cpu.reg_write(UC_M68K_REG_D0,32 if address==0x22f8 else 0x61000 if address==0x3c82 else 0)
        cpu.reg_write(UC_M68K_REG_A7,sp+4)
        cpu.reg_write(UC_M68K_REG_PC,ret)
    u.hook_add(UC_HOOK_CODE,hook)
    def setup():
        nonlocal calls
        calls=[]
        u.mem_write(0,image)
        u.mem_write(text+data,bytes(0x9400-text-data))
        u.mem_write(0x919a,struct.pack('>I',0x26000))
        u.mem_write(0x91ee,struct.pack('>H',3))
        u.mem_write(0x90c2,struct.pack('>I',0x70000))
        u.mem_write(0x90fa,struct.pack('>I',0x65000))
        u.mem_write(0x9102,struct.pack('>I',0x60000))
        u.mem_write(0x90ca,struct.pack('>I',0x63000))
        for n in range(4):
            obj=bytearray(66)
            struct.pack_into('>HHH',obj,2,n,30+20*n,100)
            struct.pack_into('>I',obj,0x0a,0x20000)
            struct.pack_into('>I',obj,0x1a,0x21000)
            struct.pack_into('>I',obj,0x22,0x60000+n*256)
            struct.pack_into('>HHH',obj,0x2a,6,32,1)
            struct.pack_into('>HHHH',obj,0x34,3,1,2,4)
            struct.pack_into('>H',obj,0x3c,0x71)
            u.mem_write(0x26000+66*n,bytes(obj))
        # Active prefix4, plus a deliberately controlled stale tail entry3.
        slots=(0,2,1,2,3,None,None,None)
        u.mem_write(0x86fc,struct.pack('>H',4))
        u.mem_write(0x8712,b''.join(struct.pack('>I',0 if n is None else 0x26000+66*n) for n in slots))
        u.mem_write(0x9048,struct.pack('>H',0xbeef))
    def call(address,arg=0,until=0x6ff00):
        u.reg_write(UC_M68K_REG_SR,0x2000)
        u.reg_write(UC_M68K_REG_A7,0x70000)
        u.reg_write(UC_M68K_REG_A6,0)
        u.mem_write(0x70000,struct.pack('>II' if arg>65535 else '>IH',0x6ff00,arg))
        u.emu_start(address,until,count=100000)
        assert u.reg_read(UC_M68K_REG_PC)==until
    def registration():
        ptrs=struct.unpack('>8I',u.mem_read(0x8712,32))
        ids=[]
        for ptr in ptrs:
            if not ptr:
                ids.append(None)
            else:
                assert 0x26000<=ptr<0x26000+4*66 and (ptr-0x26000)%66==0
                ids.append((ptr-0x26000)//66)
        return dict(active_count=struct.unpack('>H',u.mem_read(0x86fc,2))[0],slots=ids)
    def objects():
        result=[]
        for n in range(4):
            o=bytes(u.mem_read(0x26000+66*n,66))
            result.append(dict(id=n,flags=struct.unpack_from('>H',o,0x3c)[0],
                direction=struct.unpack_from('>H',o,0x34)[0],motion=struct.unpack_from('>H',o,0x36)[0],
                cycle=struct.unpack_from('>H',o,0x38)[0],
                view_pointer=struct.unpack_from('>I',o,0x0a)[0],cel_pointer=struct.unpack_from('>I',o,0x1a)[0],
                background_pointer=struct.unpack_from('>I',o,0x22)[0]))
        return result
    report={}
    setup()
    call(0x3d3a)
    report['arena_reset']=dict(cursor=struct.unpack('>I',u.mem_read(0x90fa,4))[0],
        bookmark=struct.unpack('>I',u.mem_read(0x90ca,4))[0],free_kb_byte=u.mem_read(0x8495,1)[0])
    assert report['arena_reset']==dict(cursor=0x60000,bookmark=0,free_kb_byte=64)
    allocations=[]
    for size in (0,1,2,3,31,255,1024):
        before=struct.unpack('>I',u.mem_read(0x90fa,4))[0]
        call(0x3c82,size)
        returned=u.reg_read(UC_M68K_REG_D0)
        assert returned==before
        allocations.append(dict(size=size,returned=returned,cursor=struct.unpack('>I',u.mem_read(0x90fa,4))[0],
            free_kb_byte=u.mem_read(0x8495,1)[0]))
    report['allocations']=allocations
    initialization=[]
    for replace_background in (0,1):
        setup()
        u.mem_write(0x900a,struct.pack('>H',replace_background))
        before=registration()
        stubs={0x599a,0x2fde,0x6c6c,0x22f8,0x3c82}
        call(0x2ea8)
        after=registration()
        assert after==dict(active_count=1,slots=[0,None,None,None,None,None,None,None])
        initialization.append(dict(replace_background=replace_background,before=before,after=after,
            objects=objects(),raw_variables=list(u.mem_read(0x8485,32)),helpers=calls[:]))
    report['initialization2ea8']=initialization
    setup()
    before=registration()
    before_objects=objects()
    stubs={0x6770}
    call(0x417c,7,0x4218)
    after=registration()
    assert after==dict(active_count=1,slots=before['slots'])
    report['new_room_prefix417c_to4218']=dict(before=before,after=after,before_objects=before_objects,
        after_objects=objects(),helpers=calls[:],limitation='Stops before horizon/resource loading/entry placement/room script execution')
    # Retained tail alias: register object2 again after room prefix. Slot3
    # still points at it even though active_count is only2.
    stubs={0x22f8,0x3c82,0x3ec0}
    u.mem_write(0x28000,bytes([10,2,0]))
    call(0x4c,0x28000)
    for n in range(4):
        obj=bytearray(u.mem_read(0x26000+66*n,66))
        struct.pack_into('>H',obj,0x3c,0x51 if n==2 else 0)
        if n==2:
            struct.pack_into('>HH',obj,0x26,70,100)
            struct.pack_into('>HH',obj,0x34,3,1)
            obj[0x3e]=0
        u.mem_write(0x26000+66*n,bytes(obj))
    u.mem_write(0x9048,bytes(2))
    draws=0
    call(0x1516)
    raw=bytes(u.mem_read(0x26000+132,66))
    report['retained_tail_ai']=dict(registration=registration(),direction=struct.unpack_from('>H',raw,0x34)[0],
        count=raw[0x3e],seed=struct.unpack('>H',u.mem_read(0x9048,2))[0],draws=draws,
        helpers=['22f8','3c82','3ec0'],limitation='Pre-motion only, position/graphics skipped')
    return report


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--interpreter',type=Path,required=True)
    ap.add_argument('--artifacts',type=Path,required=True)
    args=ap.parse_args()
    args.artifacts.mkdir(parents=True,exist_ok=False)
    prg=args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest()==IDENTITY
    report=dict(original_interpreter_sha256=IDENTITY,original_only=True,result='PASS',**capture(prg),
        limitations=['Original-only bounded stages; no CE equivalence claim',
            'World-init cleanup599a/2fde, set-view6c6c and allocation22f8/3c82 helpers stubbed, explicitly listed per capture',
            'Room-transition prefix sound-stop stubbed; later resource/entry phases unexecuted',
            'Arena reset/allocation run without helper stubs; no host obsolete-limit emulation requirement'])
    (args.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(dict(result='PASS',original_only=True,initialization_cases=2,new_room_prefix_cases=1,
        heap_reset_free_kb=report['arena_reset']['free_kb_byte'])))

if __name__=='__main__':
    main()
