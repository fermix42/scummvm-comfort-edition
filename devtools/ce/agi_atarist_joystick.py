#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original joystick packet translation and actual native axis input comparison."""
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
        UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0)
    text,data=struct.unpack_from('>II',prg,2)
    rows=[]
    for packet in list(range(16))+list(range(128,144)):
        u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
        u.mem_map(0,0x40000);u.mem_write(0,prg[28:28+text+data])
        u.mem_write(0x7c12,b'\1');u.mem_write(0x7c38,bytes([packet,128]))
        u.mem_write(0x901c,struct.pack('>II',0x900c,0x900c))
        def hook(cpu,pc,size,unused):
            if pc!=0x3e96:return
            sp=cpu.reg_read(UC_M68K_REG_A7)
            cpu.reg_write(UC_M68K_REG_A7,sp+4)
            cpu.reg_write(UC_M68K_REG_PC,int.from_bytes(cpu.mem_read(sp,4),'big'))
        u.hook_add(UC_HOOK_CODE,hook);u.reg_write(UC_M68K_REG_SR,0x2000)
        events=[]
        for _ in range(3 if packet&128 else 2):
            u.mem_write(0x90d4,b'\1')
            u.reg_write(UC_M68K_REG_A7,0x30000);u.mem_write(0x30000,struct.pack('>I',0x2ff00))
            u.emu_start(0x3510,0x2ff00,count=10000)
            assert u.reg_read(UC_M68K_REG_PC)==0x2ff00
            pointer=u.reg_read(UC_M68K_REG_D0)
            if pointer:
                raw=bytes(u.mem_read(pointer,4));events.append(dict(type=raw[0],data=int.from_bytes(raw[2:4],'big')))
            else:events.append(None)
        assert events[-1] is None
        if packet&128:assert events[0]==dict(type=3,data=11)
        assert events[-2]['type']==2
        rows.append(dict(packet=packet,events=events))
    return rows


def capture_service(prg, packets):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0)
    text,data=struct.unpack_from('>II',prg,2)
    rows=[]
    for packet in list(range(16))+list(range(128,144)):
        for keyboard in (0,3):
            u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
            u.mem_map(0,0x80000);u.mem_write(0,prg[28:28+text+data])
            u.mem_write(0x7c12,b'\1');u.mem_write(0x7c38,bytes([packet,128]))
            u.mem_write(0x901c,struct.pack('>II',0x900c,0x900c))
            u.mem_write(0x8fee,struct.pack('>II',0x8f9a,0x8f9e))
            u.mem_write(0x8c6c,b'\1');u.mem_write(0x8581,b'\3');u.mem_write(0x8708,bytes([keyboard]))
            u.mem_write(0x919a,struct.pack('>I',0x50000));u.mem_write(0x842a,struct.pack('>I',0x60000))
            def hook(cpu,pc,size,unused):
                if pc not in (0x3e96,0x570a):return
                sp=cpu.reg_read(UC_M68K_REG_A7)
                cpu.reg_write(UC_M68K_REG_D0,0)
                cpu.reg_write(UC_M68K_REG_A7,sp+4)
                cpu.reg_write(UC_M68K_REG_PC,int.from_bytes(cpu.mem_read(sp,4),'big'))
            u.hook_add(UC_HOOK_CODE,hook);u.reg_write(UC_M68K_REG_SR,0x2000)
            boundaries=[]
            for _ in range(3):
                u.mem_write(0x90d4,b'\1')
                u.reg_write(UC_M68K_REG_A7,0x70000);u.mem_write(0x70000,struct.pack('>I',0x6ff00))
                u.emu_start(0x69de,0x6ff00,count=100000)
                assert u.reg_read(UC_M68K_REG_PC)==0x6ff00
                boundaries.append(dict(input_direction=u.mem_read(0x8581,1)[0],keyboard=u.mem_read(0x8708,1)[0],
                    fire=u.mem_read(0x910c+11,1)[0]))
            # The impossible all-opposites15 entry aliases mutable packet
            # bytes7c38/39. Reuse actual cached driver output,not an immutable
            # table assumption;native host axes only produce9 valid states.
            want=3 if keyboard else next(row['events'][-2]['data']&255 for row in packets if row['packet']==packet)
            assert boundaries[-1]==dict(input_direction=want,keyboard=keyboard,fire=int(bool(packet&128))), (packet,keyboard,boundaries,want)
            rows.append(dict(packet=packet,keyboard=keyboard,boundaries=boundaries))
    return rows


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter','artifacts'):ap.add_argument('--'+name,type=Path,required=True)
    for name in ('exe','extra','game','reuse-original'):ap.add_argument('--'+name,type=Path)
    ap.add_argument('--service-only',action='store_true')
    ap.add_argument('--button-ui',action='store_true')
    ap.add_argument('--host-opposites-only',action='store_true')
    a=ap.parse_args();prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    if a.service_only:
        assert a.reuse_original
        cached=json.loads(a.reuse_original.read_text());assert cached['original_interpreter_sha256']==IDENTITY
        packets=cached['rows']
        rows=capture_service(prg,packets);a.artifacts.mkdir(parents=True,exist_ok=False)
        (a.artifacts/'original.json').write_text(json.dumps(dict(original_interpreter_sha256=IDENTITY,rows=rows,
            limitations=['Actual3510/25dc/69de joystick queue and input service;three device-ready outer poll boundaries percase',
                'Only3e96 BIOS/XBIOS empty keyboard/send boundary and570a character sink;not physical packet timing']),indent=2)+'\n')
        print('Original joystick service',len(rows),'cases',len(rows)*3,'boundaries');return
    if a.reuse_original:
        cached=json.loads(a.reuse_original.read_text());assert cached['original_interpreter_sha256']==IDENTITY
        rows=cached['rows']
    else:rows=capture(prg)
    assert [row['packet'] for row in rows]==list(range(16))+list(range(128,144))
    a.artifacts.mkdir(parents=True,exist_ok=False)
    result=dict(original_interpreter_sha256=IDENTITY,rows=rows,
        limitations=['Actual3510 joystick packet-to-event queue;only3e96 XBIOS command supplied,enabled/data-ready state set beforepoll',
            'All16 directional bitmaps andfire0/1;physical IKBD installation/timing excluded;native adapter uses standard host axes'])
    (a.artifacts/'original.json').write_text(json.dumps(result,indent=2)+'\n')
    print('Original joystick packet cases',len(rows))
    if not a.exe:return
    from test_cli_client import Client
    from test_kq2_atarist import enter_game,state,key,wait_for,say
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve());comparisons=[]
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        if a.host_opposites_only:
            for button in (12,13,14,15):c.command('input',kind='button',button=button,phase='down')
            c.command('advance',frames=2);opposed=state(c)
            for button in (12,13,14,15):c.command('input',kind='button',button=button,phase='up')
            c.command('advance',frames=2);neutral=state(c);c.close()
            assert opposed['st_input_direction']==neutral['st_input_direction']==0
            summary=dict(result='PASS',exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),
                original_impossible_packet_data=next(row['events'][0]['data'] for row in rows if row['packet']==15),
                host_opposed_direction=opposed['st_input_direction'],host_release_direction=neutral['st_input_direction'],
                limitation='Intentional safe host cancellation of opposed contacts;original15lookup aliases mutable packet bytes7c38/39,not an original-equivalence claim')
            (a.artifacts/'summary.json').write_text(json.dumps(summary,indent=2)+'\n')
            print('PASS safe opposed Dpad and release');return
        if a.button_ui:
            say(c,'fast');wait_for(c,lambda s:s['time_delay']==1)
            c.command('input',kind='axis',axis=0,position=0);c.command('advance',frames=2)
            key(c,27,27)
            paused=state(c)
            time.sleep(.2)
            assert state(c)['cycles_completed']==paused['cycles_completed']
            c.command('input',kind='button',button=1,phase='down')
            time.sleep(.04)
            try:
                resumed=wait_for(c,lambda s:s['cycles_completed']>paused['cycles_completed'],seconds=2)
            except AssertionError:
                resumed=state(c)
            held_resume=False
            if resumed['cycles_completed']>paused['cycles_completed']:
                time.sleep(.2)
                held_before=state(c)
                key(c,27,27);time.sleep(.2)
                held_resume=state(c)['cycles_completed']>held_before['cycles_completed']
            c.command('input',kind='button',button=1,phase='up')
            c.close()
            passed=resumed['cycles_completed']>paused['cycles_completed'] and held_resume
            summary=dict(result='PASS' if passed else 'MISMATCH',exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),before=paused,after=resumed,
                held_fire_resumes_again=held_resume,
                coverage='Active centered joystick does not hang queue clearing;ESC pause then joystickA resumes;heldA resumes secondpause without newpress')
            (a.artifacts/'summary.json').write_text(json.dumps(summary,indent=2)+'\n')
            print(summary['result'],'joystick fire resume')
            if not passed:raise SystemExit(1)
            return
        # Physical packet bits:up1,down2,left4,right8. Hostaxis0=X,1=Y.
        for x,y,packet in [(0,0,0),(32767,0,8),(32767,32767,10),(0,32767,2),(-32768,32767,6),
                           (-32768,0,4),(-32768,-32768,5),(0,-32768,1),(32767,-32768,9),(0,0,0)]:
            before=state(c)
            c.command('input',kind='axis',axis=0,position=x)
            c.command('input',kind='axis',axis=1,position=y)
            c.command('advance',frames=2)
            after=state(c)
            want=next(row['events'][0]['data'] for row in rows if row['packet']==packet)
            comparisons.append(dict(x=x,y=y,packet=packet,original=want,ce=after['st_input_direction'],
                keyboard_latch_before=before['st_key_direction'],keyboard_latch_after=after['st_key_direction'],
                equal=want==after['st_input_direction'] and before['st_key_direction']==after['st_key_direction']))
        key(c,275);c.command('advance',frames=2)
        keyboard=state(c);assert keyboard['st_key_direction']==3
        c.command('input',kind='axis',axis=0,position=-32768);c.command('advance',frames=2)
        held=state(c)
        comparisons.append(dict(phase='keyboard-priority',original=3,ce=held['st_input_direction'],equal=held['st_input_direction']==3 and held['st_key_direction']==3))
        key(c,275);c.command('advance',frames=2)
        released=state(c)
        comparisons.append(dict(phase='joystick-after-keyboard-release',original=7,ce=released['st_input_direction'],equal=released['st_input_direction']==7 and released['st_key_direction']==0))
        c.command('input',kind='axis',axis=0,position=0)
        buttons={1:12,2:13,4:14,8:15}
        held_bits=0
        for packet in (8,10,2,6,4,5,1,9,0):
            for bit,button in buttons.items():
                if bool(held_bits&bit)!=bool(packet&bit):
                    c.command('input',kind='button',button=button,phase='down' if packet&bit else 'up')
            held_bits=packet;c.command('advance',frames=2);got=state(c)
            want=next(row['events'][0]['data'] for row in rows if row['packet']==packet)
            comparisons.append(dict(phase='dpad',packet=packet,original=want,ce=got['st_input_direction'],equal=want==got['st_input_direction'] and got['st_key_direction']==0))
        for position,want in ((8192,0),(8193,3),(-8192,0),(-8193,7)):
            c.command('input',kind='axis',axis=0,position=position);c.command('advance',frames=2)
            got=state(c)
            comparisons.append(dict(phase='host-deadzone',position=position,host_expected=want,ce=got['st_input_direction'],equal=want==got['st_input_direction']))
        c.command('input',kind='focus',phase='lost');c.command('advance',frames=2)
        got=state(c)
        comparisons.append(dict(phase='host-focus-stop',host_expected=0,ce=got['st_input_direction'],equal=got['st_input_direction']==0))
        c.close()
    except BaseException:c.abort();raise
    failed=[row for row in comparisons if not row['equal']]
    summary=dict(result='MISMATCH' if failed else 'PASS',cases=len(comparisons),mismatches=len(failed),
        comparisons=comparisons,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),limitations=result['limitations']+[
            'Actual native event-manager axis/Dpad injection/poll/service;neutral,8directions,keyboard priority/release;host deadzone/focus cases labeled separately',
            'Native host deadzone/button mapping and original disabled-device/physical hook installation are separate boundaries'])
    (a.artifacts/'summary.json').write_text(json.dumps(summary,indent=2)+'\n')
    print(summary['result'],len(comparisons),len(failed))
    if failed:raise SystemExit(1)


if __name__=='__main__':main()
