#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original BIOS divider/counter kernel and native mixer-clock/game-speed cadence."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import time
from audit_agi_atarist import IDENTITY


def capture(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_PC)
    text,data=struct.unpack_from('>II',prg,2)
    rows=[]
    cases=[(3,12,0,0,0,0,4),(1,1,0,0,0,1,4),(2,5,5,9,3,2,4),
           (3,3,4294967295,65535,255,2,4)]
    for divider,interrupts,clock,elapsed,ready,timeout,lines in cases:
        u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
        u.mem_map(0,0x80000);u.mem_write(0,prg[28:28+text+data])
        u.mem_write(0x9094,bytes([divider]));u.mem_write(0x908c,struct.pack('>II',0x399e,0x30000))
        u.mem_write(0x30000,bytes.fromhex('4e75'))
        u.mem_write(0x8d96,struct.pack('>I',0x40000));u.mem_write(0x40000,bytes.fromhex('aaaa'))
        u.mem_write(0x90d0,struct.pack('>I',clock));u.mem_write(0x90e0,struct.pack('>H',elapsed));u.mem_write(0x90d4,bytes([ready]))
        u.mem_write(0x7b3c,struct.pack('>H',timeout));u.mem_write(0x7b40,bytes([lines]))
        chain=[]
        def hook(cpu,pc,size,unused):
            if pc==0x30000:chain.append(True)
        u.hook_add(UC_HOOK_CODE,hook);u.reg_write(UC_M68K_REG_SR,0x2000)
        trace=[]
        for _ in range(interrupts):
            u.reg_write(UC_M68K_REG_A7,0x70000);u.mem_write(0x70000,struct.pack('>I',0x6ff00))
            u.emu_start(0x69be,0x6ff00,count=10000);assert u.reg_read(UC_M68K_REG_PC)==0x6ff00
            trace.append(dict(divider=u.mem_read(0x9094,1)[0],clock=int.from_bytes(u.mem_read(0x90d0,4),'big'),
                elapsed=int.from_bytes(u.mem_read(0x90e0,2),'big'),input_ready=u.mem_read(0x90d4,1)[0],
                console_timeout=int.from_bytes(u.mem_read(0x7b3c,2),'big'),page_lines=u.mem_read(0x7b40,1)[0]))
        assert len(chain)==interrupts
        rows.append(dict(initial=dict(divider=divider,clock=clock,elapsed=elapsed,input_ready=ready,console_timeout=timeout,page_lines=lines),
            bios_interrupts=interrupts,old_timer_chain_calls=len(chain),trace=trace))
    assert [r['clock'] for r in rows[0]['trace']]==[0,0,1,1,1,2,2,2,3,3,3,4]
    assert rows[1]['trace'][-1]['page_lines']==0
    assert rows[-1]['trace'][-1]['clock']==rows[-1]['trace'][-1]['elapsed']==rows[-1]['trace'][-1]['input_ready']==0
    return rows


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter','clock-reference','artifacts'):ap.add_argument('--'+name,type=Path,required=True)
    for name in ('exe','extra','game','reuse-original'):ap.add_argument('--'+name,type=Path)
    a=ap.parse_args();prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    clock=json.loads(a.clock_reference.read_text());source=json.loads((a.clock_reference.parent/'summary.json').read_text())
    assert clock['result']==source['result']=='PASS'
    assert (clock['screen_frames'],clock['timer_ticks'],clock['logic_cycles'],clock['speed_threshold'])==(600,167,84,2)
    for name,digest in source['disk_sha256'].items():assert hashlib.sha256(Path(name).read_bytes()).hexdigest()==digest
    original=json.loads(a.reuse_original.read_text()) if a.reuse_original else dict(original_interpreter_sha256=IDENTITY,kernel_cases=capture(prg),live_original_clock=clock,
        original_clock_receipt_sha256=hashlib.sha256(a.clock_reference.read_bytes()).hexdigest(),
        limitations=['Actual69be divider and399e counter callback;old OS timer chain is a supplied RTS boundary;stack canary valid,soundidle',
            'Counter widths and console timeout tested;physical BIOS tick rate established independently by existing protected-original clock trace',
            'Supplied original RGB/low configuration;other original hardware/country/video modes not extrapolated'])
    assert original['original_interpreter_sha256']==IDENTITY and original['live_original_clock']==clock
    assert original['original_clock_receipt_sha256']==hashlib.sha256(a.clock_reference.read_bytes()).hexdigest()
    a.artifacts.mkdir(parents=True,exist_ok=False);(a.artifacts/'original.json').write_text(json.dumps(original,indent=2)+'\n')
    if not a.exe:print('Original clock kernel cases',len(original['kernel_cases']));return
    from test_cli_client import Client
    from test_kq2_atarist import enter_game,say,state
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve());rows=[]
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        for command in ('fast','normal','slow'):
            say(c,command);c.command('advance',frames=2)
            before=state(c);speed=before['time_delay'];assert 1<=speed<=255
            cycles=max(2,round(30/speed));expected=.060*speed*cycles
            start=time.monotonic();c.command('advance',frames=cycles,timeout=expected+5);duration=time.monotonic()-start
            after=state(c);delta=after['cycles_completed']-before['cycles_completed']
            ticks=after['sound']['generator']['timer_ticks']-before['sound']['generator']['timer_ticks']
            equal=(delta==cycles and abs(ticks-speed*delta)<=max(2,speed) and
                   expected-.060*speed-.08<duration<expected+max(.3,expected*.25))
            rows.append(dict(command=command,speed=speed,cycles=delta,expected_cycles=cycles,mixer_timer_ticks=ticks,
                expected_timer_ticks=speed*cycles,elapsed_seconds=duration,expected_seconds=expected,equal=equal))
        c.close()
    except BaseException:c.abort();raise
    failed=[row for row in rows if not row['equal']]
    summary=dict(result='MISMATCH' if failed else 'PASS',exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),comparisons=rows,
        limitations=original['limitations']+['Native actual mixer callback counter and completed VM cycles;steady-clock duration with one-cycle phase/scheduler tolerance',
            'Host monotonic clock and audio buffering are adapters,not cycle-accurate CPU/video behavior;no native mixer-unavailable/physical audio-device claim'])
    (a.artifacts/'summary.json').write_text(json.dumps(summary,indent=2)+'\n')
    print(summary['result'],[(r['speed'],r['cycles'],round(r['elapsed_seconds'],3),r['mixer_timer_ticks']) for r in rows])
    if failed:raise SystemExit(1)


if __name__=='__main__':main()
