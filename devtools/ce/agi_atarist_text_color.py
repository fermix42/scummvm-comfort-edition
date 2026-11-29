#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare original color-byte selection/getter with actual native text attributes and glyph ink."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY


def capture(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0)
    text,data=struct.unpack_from('>II',prg,2)
    rows=[]
    for hardware in (0,1):
        u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
        u.mem_map(0,0x40000);u.mem_write(0,prg[28:28+text+data]);u.mem_write(0x7b92,bytes([hardware]))
        def hook(cpu,pc,size,unused):
            if pc!=0x3e96:return
            sp=cpu.reg_read(UC_M68K_REG_A7)
            cpu.reg_write(UC_M68K_REG_D0,0);cpu.reg_write(UC_M68K_REG_A7,sp+4)
            cpu.reg_write(UC_M68K_REG_PC,int.from_bytes(cpu.mem_read(sp,4),'big'))
        u.hook_add(UC_HOOK_CODE,hook);u.reg_write(UC_M68K_REG_SR,0x2000)
        for operand in range(256):
            for address in (0x599a,0x59d0):
                u.reg_write(UC_M68K_REG_A7,0x30000)
                u.mem_write(0x30000,struct.pack('>IH',0x2ff00,operand))
                u.emu_start(address,0x2ff00,count=10000)
                assert u.reg_read(UC_M68K_REG_PC)==0x2ff00
            color=u.reg_read(UC_M68K_REG_D0)&65535
            assert color==operand&15
            rows.append(dict(hardware=hardware,operand=operand,color=color,attribute=u.mem_read(0x8bbe,1)[0]))
    return rows


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter','artifacts'):ap.add_argument('--'+name,type=Path,required=True)
    for name in ('exe','extra','game','reuse-original'):ap.add_argument('--'+name,type=Path)
    a=ap.parse_args();prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    if a.reuse_original:
        cached=json.loads(a.reuse_original.read_text());assert cached['original_interpreter_sha256']==IDENTITY
        rows=cached['rows']
    else:rows=capture(prg)
    assert [(r['hardware'],r['operand']) for r in rows]==[(h,v) for h in (0,1) for v in range(256)]
    a.artifacts.mkdir(parents=True,exist_ok=False)
    original=dict(original_interpreter_sha256=IDENTITY,rows=rows,
        limitations=['Actual599a selector/599d0 getter;only3e96 BIOS boundary for configuredhardware1 character-color send',
            'All256 operand bytes in both original display configurations;not physical BIOS character raster'])
    (a.artifacts/'original.json').write_text(json.dumps(original,indent=2)+'\n')
    print('Original text-color cases',len(rows))
    if not a.exe:return
    from test_cli_client import Client
    from test_kq2_atarist import enter_game
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve());comparisons=[]
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        for row in rows[:256]:
            got=c.command('agi_fixtures',cases=[dict(kind='text_mode',resource=0,value=row['operand'])])['results'][0]
            comparisons.append(dict(operand=row['operand'],original=row['color'],native_attribute=got['color'],
                native_glyph_ink=got['glyph_ink_color'],equal=got['color']==got['glyph_ink_color']==row['color']))
        c.close()
    except BaseException:c.abort();raise
    failed=[r for r in comparisons if not r['equal']]
    summary=dict(result='MISMATCH' if failed else 'PASS',cases=len(comparisons),mismatches=len(failed),comparisons=comparisons,
        exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),limitations=original['limitations']+[
            'Actual mapped text.screen byte operand,production TextMgr setter/getter and actual glyphA display pixels on a detached/restored owner context',
            'Native palette index maximum of isolated black display plus glyph ink;not original physical font/country/BIOS timing'])
    (a.artifacts/'summary.json').write_text(json.dumps(summary,indent=2)+'\n')
    print(summary['result'],len(comparisons),len(failed))
    if failed:print('First divergence',failed[0]);raise SystemExit(1)


if __name__=='__main__':main()
