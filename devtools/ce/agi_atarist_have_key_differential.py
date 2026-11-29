#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute fixed queued-event HAVE.KEY/NOT programs on original CPU and CE.

Hardware fetch boundaries return no new input; translated event records are
preloaded. No input translation, joystick polling or live input service claim.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import ready, wait_for

SEQUENCES = ((), ((1,97),), ((1,13),), ((2,1),), ((3,3),),
             ((1,97),(1,98)), ((2,1),(1,97)), ((1,97),(3,3),(1,98)))


def relocated_image(prg, base):
    text, data, bss, symbols = struct.unpack_from('>IIII', prg, 2)
    image = bytearray(prg[28:28 + text + data])
    at = 28 + text + data + symbols
    offset = struct.unpack_from('>I', prg, at)[0]
    at += 4
    while offset:
        assert offset + 4 <= len(image)
        struct.pack_into('>I', image, offset, struct.unpack_from('>I', image, offset)[0] + base)
        while True:
            delta = prg[at]
            at += 1
            if not delta:
                return bytes(image)
            offset += 254 if delta == 1 else delta
            if delta != 1:
                break
    return bytes(image)


def capture(prg, cases, base=0):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_A6, UC_M68K_REG_A0, UC_M68K_REG_D0, UC_M68K_REG_PC)
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x80000)
    image = relocated_image(prg, base)
    program_address = 0x50000
    observed = {}
    def hook(cpu, address, size, context):
        address -= base
        if address in (0x3510, 0x3660):
            sp = cpu.reg_read(UC_M68K_REG_A7)
            ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
            cpu.reg_write(UC_M68K_REG_D0, 0)
            cpu.reg_write(UC_M68K_REG_A7, sp + 4)
            cpu.reg_write(UC_M68K_REG_PC, ret)
        elif address == 0x5664:
            observed['fetches'] += 1
            if observed['fetches'] == 2:
                observed['ip'] = cpu.reg_read(UC_M68K_REG_A0) - program_address
                cpu.emu_stop()
        elif address == 0x56e2:
            observed['result'] = True
        elif address == 0x567a:
            observed['result'] = False
    u.hook_add(UC_HOOK_CODE, hook)
    results = []
    for case in cases:
        flows = []
        for negations in range(3):
            u.mem_write(base, image)
            u.mem_write(base + text + data, bytes(0x9400 - text - data))
            u.mem_write(base + 0x8494, bytes([case['value']]))
            events = SEQUENCES[case['resource']]
            records = b''.join(struct.pack('>BBH', t, 0, v) for t,v in events) + bytes(4)
            u.mem_write(base + 0x8f9e, records)
            u.mem_write(base + 0x8fee, struct.pack('>II', base + 0x8f9a, base + 0x8f9e + len(records)))
            program = bytes([255] + [253]*negations + [14,255,1,0]) + bytes(20)
            u.mem_write(program_address, program)
            if case.get('value2', 0):
                u.mem_write(base + 0x8c6c, bytes(1))
                u.reg_write(UC_M68K_REG_SR, 0x2000)
                u.reg_write(UC_M68K_REG_A7, 0x70000)
                u.mem_write(0x70000, struct.pack('>I', 0x6ff00))
                u.emu_start(base + 0x69de, 0x6ff00, count=100000)
                assert u.reg_read(UC_M68K_REG_PC) == 0x6ff00
            for call in range(4):
                u.mem_write(base + 0x909a, struct.pack('>I', program_address))
                u.reg_write(UC_M68K_REG_SR, 0x2000)
                u.reg_write(UC_M68K_REG_A7, 0x70000)
                u.reg_write(UC_M68K_REG_A6, 0)
                u.mem_write(0x70000, struct.pack('>I', 0x6ff00))
                observed.clear()
                observed['fetches'] = 0
                u.emu_start(base + 0x564c, 0x6ff00, count=100000)
                assert observed['fetches'] == 2 and 'result' in observed, (case,negations,call,observed)
                ptr,end = struct.unpack('>II', u.mem_read(base + 0x8fee,8))
                remaining = 0
                for at in range(ptr+4,end,4):
                    if not u.mem_read(at,1)[0]:
                        break
                    remaining += 1
                flows.append(dict(negations=negations, call=call, result=observed['result'],
                                  ip=observed['ip'], remaining=remaining,
                                  restart_byte=u.mem_read(base + 0x8494,1)[0]))
        results.append(flows)
    return results


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('extra','game','interpreter','artifacts'):
        ap.add_argument('--'+name,type=Path,required=True)
    ap.add_argument('--exe',type=Path)
    ap.add_argument('--original-only',action='store_true')
    ap.add_argument('--disabled-service',action='store_true')
    ap.add_argument('--reuse-original',type=Path)
    args=ap.parse_args()
    args.artifacts.mkdir(parents=True,exist_ok=False)
    prg=args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest()==IDENTITY
    cases=[dict(kind='have_key',resource=n,value=v, value2=int(args.disabled_service)) for n in range(8) for v in (0,1,128,255)]
    if args.reuse_original:
        original=json.loads(args.reuse_original.read_text())
        assert original['original_interpreter_sha256']==IDENTITY and original['cases']==cases
        assert original['relocated_base']==0x1b018 and original['relocation_equivalent']
        expected=original['flows']
    else:
        expected=capture(prg,cases)
        # Actual load base independently observed in the full-system original run.
        relocated=capture(prg,cases,0x1b018)
        assert relocated == expected, 'HAVE.KEY changed at observed original load base'
        original=dict(cases=cases,flows=expected,original_interpreter_sha256=IDENTITY,
            relocated_base=0x1b018,relocation_equivalent=True,
            stubbed_helpers=['joystick hardware fetch3510','keyboard hardware fetch3660'])
    (args.artifacts/'original.json').write_text(json.dumps(original,indent=2)+'\n',encoding='utf-8')
    if args.original_only:
        print(json.dumps(dict(original_predicates=sum(map(len,expected)),samples=expected[:5])))
        return
    assert args.exe
    c=Client(args.exe.resolve(),args.artifacts/'run',args.extra.resolve())
    actual=[]
    try:
        c.launch(args.game.resolve(),'atari','kq2','agi')
        ready(c)
        # Title HAVE.KEY briefly activates an inner loop between requests.
        # Keep the stable-state guard; retry a rejected, unexecuted request.
        for attempt in range(20):
            wait_for(c, lambda s:s['inner_loop']==-1)
            try:
                actual=c.command('agi_fixtures',cases=cases)['results']
                break
            except AssertionError as error:
                if not error.args or not isinstance(error.args[0],dict) or error.args[0].get('error')!='have_key_requires_stable_idle_input':
                    raise
        else:
            raise AssertionError('No stable input-fixture boundary')
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual)==len(cases) and all(len(x['flows'])==12 for x in actual)
    comparisons=[dict(input=case,original=want,ce=got,equal=want==got)
        for case,wants,result in zip(cases,expected,actual)
        for want,got in zip(wants,result['flows'])]
    assert len(comparisons)==384
    failures=[x for x in comparisons if not x['equal']]
    report=dict(result='MISMATCH' if failures else 'PASS',predicate_cases=len(comparisons),
        mismatches=len(failures),first_divergence=failures[0] if failures else None,
        original_interpreter_sha256=IDENTITY,
        ce_executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
        limitations=['Fixed translated event sequences; hardware polling returns no new input',
                     'No keyboard translation, enabled input-service order, joystick or host-repeat qualification',
                     'Original also executed at independently observed full-system load base0x1b018'],
        comparisons=comparisons)
    (args.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k!='comparisons'}))
    if failures:
        raise SystemExit(1)

if __name__=='__main__':
    main()
