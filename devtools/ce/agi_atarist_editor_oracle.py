#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute original normal-editor length guard, Return and actual parser.

Only570a character/display output is intercepted. No keyboard timing claim.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY
from extract_kq2_atarist import init_resource


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','game','output'):ap.add_argument('--'+n,type=Path,required=True)
    a=ap.parse_args();assert not a.output.exists()
    prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    dictionary=init_resource((a.game/'kq2st1.img').read_bytes(),2,True)
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC
    cpu=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);cpu.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    cpu.mem_map(0,0x40000);text,data=struct.unpack_from('>II',prg,2)
    cpu.mem_write(0,prg[28:28+text+data]);cpu.mem_write(0x22000,dictionary);output=bytearray()
    def sink(u,address,size,context):
        if address!=0x570a:return
        sp=u.reg_read(UC_M68K_REG_A7);ret,char=struct.unpack('>IH',bytes(u.mem_read(sp,6)))
        output.append(char&255);u.reg_write(UC_M68K_REG_A7,sp+4);u.reg_write(UC_M68K_REG_PC,ret)
    cpu.hook_add(UC_HOOK_CODE,sink)
    def key(value):
        cpu.reg_write(UC_M68K_REG_SR,0x2000);cpu.reg_write(UC_M68K_REG_A7,0x30000)
        cpu.mem_write(0x30000,struct.pack('>IH',0x2ff00,value))
        cpu.emu_start(0x6a7c,0x2ff00,count=100000)
        assert cpu.reg_read(UC_M68K_REG_PC)==0x2ff00
    results=[]
    for length in (0,37,38,45,79,85):
        cpu.mem_write(0x8485,bytes(256));cpu.mem_write(0x9106,bytes(2))
        cpu.mem_write(0x9200,bytes(166));cpu.mem_write(0x91fa,struct.pack('>I',0x22000))
        cpu.mem_write(0x8c6e,bytes(1))
        for _ in range(length):key(ord('x'))
        count=int.from_bytes(cpu.mem_read(0x9106,2),'big')
        before=bytes(cpu.mem_read(0x9200,82)).split(bytes(1))[0].decode('ascii')
        assert count==len(before)==min(length,79)
        output.clear();key(13)
        previous=bytes(cpu.mem_read(0x9252,82)).split(bytes(1))[0].decode('ascii')
        assert previous==before and cpu.mem_read(0x9200,1)[0]==0
        message=output.decode('ascii');prefix='I don\'t understand "'
        response=message[message.index(prefix):].split('".',1)[0]+'".' if before else ''
        assert response==('I don\'t understand "'+before+'".' if before else '')
        results.append(dict(input_length=length,accepted_length=count,previous_input=previous,response=response,
                            word_count=cpu.mem_read(0x848e,1)[0],accepted_state=cpu.mem_read(0x8490,1)[0]))
    report=dict(result='PASS',original_interpreter_sha256=IDENTITY,results=results,
                dictionary_sha256=hashlib.sha256(dictionary).hexdigest(),
                stubbed_helpers=['570a character output / display+OS boundary'],
                limitations=['Actual6a7c editor,79-byte guard,Return,copy and4362 parser execute; direct character operands,not physical keyboard timing','Full-system normal-prompt acceptance/rejection/recovery through45 bytes is separate evidence; overcapacity full-system attempt excluded'])
    a.output.write_text(json.dumps(report,indent=2)+'\n');print('PASS',[(r['input_length'],r['accepted_length']) for r in results])


if __name__=='__main__':main()
