#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fixed SoundMgr stop/replacement notification sequences against original CPU."""
import argparse,hashlib,json,struct
from pathlib import Path
from audit_agi_atarist import IDENTITY
from agi_atarist_sound_differential import resources
from test_cli_client import Client
from test_kq2_atarist import enter_game,wait_for


def capture(prg,data,other,index):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
                                   UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0)
    text, initialized = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + initialized])
    u.reg_write(UC_M68K_REG_SR, 0x2000)
    u.mem_write(0x86ba, struct.pack('>BBIH', 0, 0, 0x20000, len(data)))
    u.mem_write(0x86c2, struct.pack('>BBIH', 1, 0, 0x24000, len(other)))
    u.mem_write(0x24000, other)
    u.mem_write(0x8704, b'\x00\x02')
    u.mem_write(0x20000, data)
    u.mem_write(0x8c0a, b'\x01')
    regs = [0] * 16
    trace = bytearray()
    tick = 0

    def hook(cpu, address, size, context):
        if address != 0x4a38:
            return
        sp = cpu.reg_read(UC_M68K_REG_A7)
        ret, reg, value = struct.unpack('>IHH', bytes(cpu.mem_read(sp, 8)))
        if reg & 128:
            regs[reg & 15] = value & 255
            trace.extend(struct.pack('>IBB', tick, reg & 15, value & 255))
        else:
            cpu.reg_write(UC_M68K_REG_D0, regs[reg & 15])
        cpu.reg_write(UC_M68K_REG_A7, sp + 4)
        cpu.reg_write(UC_M68K_REG_PC, ret)
    u.hook_add(UC_HOOK_CODE, hook)

    def call(address, args=b''):
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00) + args)
        u.emu_start(address, 0x2ff00, count=100000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00

    def flags(): return list(u.mem_read(0x8485+20,2))
    u.mem_write(0x8485+20,bytes([7,9]))
    call(0x6652,struct.pack('>HH',0,20)); started=flags()
    if index==0: call(0x6770)
    else: call(0x6652,struct.pack('>HH',1,21 if index==1 else 20))
    changed=flags()
    if index!=0:
        for tick in range(1,30000):
            state=u.mem_read(0x91f6,1)[0]
            call(0x66fc if state==1 else 0x3a14)
            if u.mem_read(0x91f6,1)[0]==0: break
        else: raise AssertionError('Original sequence did not finish')
    return dict(started=started,changed=changed,finished=flags())


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','game','extra','artifacts'): ap.add_argument('--'+n,type=Path,required=True)
    ap.add_argument('--exe',type=Path); ap.add_argument('--original-only',action='store_true');ap.add_argument('--reuse-original',type=Path)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    if a.reuse_original:
        orig=json.loads(a.reuse_original.read_text());assert orig['original_interpreter_sha256']==IDENTITY
    else:
        sounds=resources(a.game)
        orig=dict(original_interpreter_sha256=IDENTITY,results=[capture(prg,sounds[0],sounds[1],i) for i in range(3)],limitations=['Original6652 start/6770 stop/66fc driver; GIaccess register-file hardware boundary','Two fixed real resources, flags20/21; replacement before any driver ticks, no PCM/timer equivalence'])
    (a.artifacts/'original.json').write_text(json.dumps(orig,indent=2)+'\n')
    if a.original_only: print(orig); return
    assert a.exe; comparisons=[];c=None
    try:
        for i,want in enumerate(orig['results']):
            c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve(),transcript=a.artifacts/f'case-{i}.jsonl')
            c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c);wait_for(c,lambda s:s['can_save'])
            got=c.command('agi_fixtures',cases=[dict(kind='sound_sequence',resource=i)])['results'][0]
            comparisons.append(dict(index=i,original=want,ce=got,equal=all(got[k]==v for k,v in want.items())))
            c.close();c=None
    except BaseException:
        if c:c.abort()
        raise
    failures=[x for x in comparisons if not x['equal']]
    report=dict(result='MISMATCH' if failures else 'PASS',mismatches=len(failures),comparisons=comparisons,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),limitations=orig['limitations']+['Native actual SoundMgr; completion callback explicit; fresh process per case, stopped diagnostic history retained'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
    if failures:raise SystemExit(1)


if __name__=='__main__':main()
