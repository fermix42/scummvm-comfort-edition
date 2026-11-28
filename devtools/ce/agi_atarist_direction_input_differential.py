#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original keyboard translation/queue/enabled service versus compiled input.
Only the TOS console BIOS boundary is stubbed with fixed raw key records.
"""
import argparse,hashlib,itertools,json,struct
from pathlib import Path
from audit_agi_atarist import IDENTITY
from agi_atarist_have_key_differential import relocated_image
from test_cli_client import Client
from test_kq2_atarist import enter_game
# Default original table7c5e: cardinal navigation scans, diagonal keypad
# characters. CE receives the corresponding normalized logical direction key.
RAW_KEYS=(0x480000,ord('9'),0x4d0000,ord('3'),0x500000,ord('1'),0x4b0000,ord('7'))
def capture(prg,cases,base=0):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_D0,UC_M68K_REG_PC
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000);u.mem_map(0,0x80000)
    image=relocated_image(prg,base);pending=[];bios=[]
    def hook(cpu,address,size,unused):
        if address!=base+0x3e96:return
        sp=cpu.reg_read(UC_M68K_REG_A7);ret=int.from_bytes(cpu.mem_read(sp,4),'big')
        function=bytes(cpu.mem_read(sp+4,6));assert function==bytes.fromhex('0001000600ff'),function.hex()
        value=pending.pop(0) if pending else 0;bios.append(value)
        cpu.reg_write(UC_M68K_REG_D0,value);cpu.reg_write(UC_M68K_REG_A7,sp+4);cpu.reg_write(UC_M68K_REG_PC,ret)
    u.hook_add(UC_HOOK_CODE,hook);results=[]
    for case in cases:
        u.mem_write(base,image);u.mem_write(base+len(image),bytes(0x9400-len(image)))
        u.mem_write(base+0x8c6c,bytes([1]));u.mem_write(base+0x8581,bytes([case['value']]))
        u.mem_write(base+0x8708,bytes([case['value2']]));u.mem_write(base+0x8582,bytes(1))
        u.mem_write(base+0x8fee,struct.pack('>II',base+0x8f9a,base+0x8f9e))
        u.mem_write(base+0x919a,struct.pack('>I',0x50000));obj=bytearray(66)
        struct.pack_into('>HH',obj,0x34,case['old_count'],case['flags']);u.mem_write(0x50000,bytes(obj))
        u.mem_write(base+0x857f,bytes([case['ego']]))
        pending[:]=[RAW_KEYS[case['resource']]];bios.clear()
        u.reg_write(UC_M68K_REG_SR,0x2000);u.reg_write(UC_M68K_REG_A7,0x70000);u.mem_write(0x70000,struct.pack('>I',0x6ff00))
        u.emu_start(base+0x69de,0x6ff00,count=100000);assert u.reg_read(UC_M68K_REG_PC)==0x6ff00,case
        assert bios and not pending and bytes(u.mem_read(0x50000,66))==obj
        results.append(dict(input_direction=u.mem_read(base+0x8581,1)[0],key_direction=u.mem_read(base+0x8708,1)[0],ego_direction=case['old_count'],motion=case['flags']))
    return results

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','artifacts'):ap.add_argument('--'+n,type=Path,required=True)
    for n in ('exe','game','extra'):ap.add_argument('--'+n,type=Path)
    ap.add_argument('--baseline-no-key-latch',action='store_true');a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    p=a.interpreter.read_bytes();assert hashlib.sha256(p).hexdigest()==IDENTITY
    cases=[dict(kind='direction_input',resource=key,value=latch,value2=previous,old_count=ego,flags=mode,ego=control)
        for key,latch,previous,ego,mode,control in itertools.product(range(8),(0,3,7),(0,3,7),(0,3),(0,3),(0,1))]
    expected=capture(p,cases);assert capture(p,cases,0x1b018)==expected
    report=dict(raw_console_keys=RAW_KEYS,baseline_missing_key_latch=a.baseline_no_key_latch,original_interpreter_sha256=IDENTITY,cases=cases,results=expected,stubbed_helpers=['TOS console BIOS3e96 fixed key records'],relocated_base=0x1b018)
    (a.artifacts/'original.json').write_text(json.dumps(report,indent=2)+'\n')
    if not a.exe:print('Original direction cases',len(cases));return
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve());actual=[]
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        for start in range(0,len(cases),128):actual.extend(c.command('agi_fixtures',cases=cases[start:start+128])['results'])
        c.close()
    except BaseException:c.abort();raise
    failed=[dict(input=case,original=want,ce={k:got[k] for k in want if not(a.baseline_no_key_latch and k=='key_direction')}) for case,want,got in zip(cases,expected,actual) if any(got[k]!=v for k,v in want.items() if not(a.baseline_no_key_latch and k=='key_direction'))]
    report.update(result='MISMATCH' if failed else 'PASS',mismatches=len(failed),first_divergence=failed[0] if failed else None,ce_executable_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest())
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],len(cases),len(failed))
    if failed:print(failed[0]);raise SystemExit(1)
if __name__=='__main__':main()
