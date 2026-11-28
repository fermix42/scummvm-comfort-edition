#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare complete original1516 motion/animation/position/rendering frames.

Synthetic view/planes are generated independently; no game scripts or resources
are changed. Original graphics dispatch selects its real16-color helpers, as the
platform setup does. No original routine is replaced by a stub.
"""
import argparse
from functools import lru_cache
import hashlib
import itertools
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game

SEQUENCES=((0,1,2),(0,2,1),(0,1,2,1),(0,2,1,2))


def scheduler_program(index):
    # Identical fixed inputs in the compiled fixture; expectations come from CPU.
    def when(frame,body): return bytes([0xff,1,20,frame,0xff,len(body)&255,len(body)>>8])+bytes(body)
    code=bytes([1,20,4,30,7,4,31,8]) # increment frame; read prior NPC edge notification
    if index==0: pass
    elif index==1:
        code+=when(1,[0x18,1,40,100])+when(3,[3,21,253,3,22,1,0x27,1,21,22])
    elif index==2:
        code+=when(1,[0x1d,1,40])+when(3,[0x26,1])+when(5,[0x1e,1,42])
    elif index==3:
        code+=when(1,[0x2e])+when(6,[0x2f])
    elif index==4:
        code+=when(1,[0x22,31,99,35,103])+when(4,[0x23,0x1f,1,40,100,1,45])
    elif index==5:
        code+=when(1,[0x1f,0,84,100,1,46])
    elif index==6:
        code+=when(1,[0x32,254,0,0,80,100,0])+when(4,[0x32,254,1,1,32,100,14])
    else: raise ValueError(index)
    return code+bytes(1)


def dispatch_programs(variant):
    # Inputs only; original CPU execution supplies every expected result.
    secondary = scheduler_program(1)[2:] if variant == 1 else scheduler_program(5)
    if variant != 3 and variant != 1:
        secondary = secondary[2:]
    global_code = scheduler_program(5 if variant == 5 else 2)[2:]
    return secondary, global_code


def reentry_programs(variant):
    op,resource=((64,254),(54,254),(79,253))[variant-1]
    return bytes([1,20,op,resource,3,36,99,0]),bytes([1,21,4,31,9,4,34,7,4,35,8,4,32,13,3,33,0,255,11,0,255,3,0,3,33,1,0])


def view_bytes(shape=0):
    # Four loops, three2x2 cels each; no transparency in their colored pixels.
    data=bytearray([1,1,4,0,0]+[0]*8)
    for loop in range(4):
        struct.pack_into('<H',data,5+2*loop,len(data))
        at=len(data)
        data.extend([3]+[0]*6)
        for cel in range(3):
            struct.pack_into('<H',data,at+1+2*cel,len(data)-at)
            color=5+loop+cel
            width,height=((1,1),(6,32),(49,75))[cel] if shape else (2,2)
            data.extend([width,height,0])
            for _ in range(height):
                remaining=width
                while remaining:
                    chunk=min(15,remaining);data.append((color<<4)|chunk);remaining-=chunk
                data.append(0)
    return bytes(data)


@lru_cache(maxsize=8192)
def colors(words):
    return bytes(sum(((w>>(15-2*n))&1)<<p for p,w in enumerate(words)) for n in range(8))


def fnv(data):
    h=2166136261
    for b in data: h=((h^b)*16777619)&0xffffffff
    return h


def rle(data):
    return ''.join(f'{sum(1 for _ in group):04x}{value:02x}' for value,group in itertools.groupby(data))


def logical(u,base):
    raw=bytes(u.mem_read(base,26880))
    return b''.join(colors(w) for w in struct.iter_unpack('>4H',raw))


def capture(prg,cases,static_identity=None,static_observations=None):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE,UC_HOOK_MEM_WRITE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_A6,UC_M68K_REG_PC,UC_M68K_REG_D0
    text,data=struct.unpack_from('>II',prg,2)
    image=prg[28:28+text+data]
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0,0x100000)
    draws=0
    recent=[];bindings=[];phase='helper';static_live={}
    def hook(cpu,address,size,context):
        nonlocal draws
        if case.get('reentry',0):
            recent.append(address)
            if len(recent)>80:recent.pop(0)
        if case.get('reentry',0) and ((phase=='frame' and address==0x37fc) or (phase=='boundary' and address==0x3810)):
            cpu.emu_stop();return
        if address==0x10c0 and case.get('word_count')==6:
            identity_address=cpu.reg_read(UC_M68K_REG_A6)-64
            prior=int.from_bytes(cpu.mem_read(identity_address,2),'big')
            observation=dict(case=dict(case),address=identity_address,prior=prior,seed=static_identity,writes=[],collision_reads=[])
            static_live.clear();static_live.update(address=identity_address,record=observation)
            if static_observations is not None:static_observations.append(observation)
            if static_identity is not None:cpu.mem_write(identity_address,struct.pack('>H',static_identity))
        if address==0x1da6 and static_live:
            static_live['record']['collision_reads'].append(int.from_bytes(cpu.mem_read(static_live['address'],2),'big'))
        if address==0x1190:static_live.clear()
        if address==0x4daa: draws+=1
        if address==0x3b24:
            assert case.get('reentry',0), 'Unexpected original resource load'
            sp=cpu.reg_read(UC_M68K_REG_A7)
            ret,resource,target=struct.unpack('>IHI',bytes(cpu.mem_read(sp,10)))
            bindings.append((resource,target,ret))
            assert resource in (253,254)
            pointer=0x2a000 if resource==253 else 0x29000
            cpu.mem_write(target,struct.pack('>IIBB',pointer,0,resource,0))
            cpu.reg_write(UC_M68K_REG_D0,pointer-2)
            cpu.reg_write(UC_M68K_REG_A7,sp+4);cpu.reg_write(UC_M68K_REG_PC,ret)
    def memory_write(cpu,access,address,size,value,context):
        if static_live and address < static_live['address']+2 and address+size > static_live['address']:
            static_live['record']['writes'].append(dict(pc=cpu.reg_read(UC_M68K_REG_PC),address=address,size=size,value=value))
    u.hook_add(UC_HOOK_MEM_WRITE,memory_write)
    u.hook_add(UC_HOOK_CODE,hook)
    def call(address,args=b''):
        u.reg_write(UC_M68K_REG_SR,0x2000)
        u.reg_write(UC_M68K_REG_A7,0xf0000)
        u.mem_write(0xf0000,struct.pack('>I',0xeff00)+args)
        u.emu_start(address,0xeff00,count=2000000)
        assert u.reg_read(UC_M68K_REG_PC)==0xeff00,(hex(address),case)
    results=[]
    for case in cases:
        phase='helper';recent.clear();bindings.clear();static_live.clear()
        u.mem_write(0,image)
        u.mem_write(text+data,bytes(0x9400-text-data))
        # Select original16-color save/restore/publish/blit dispatch targets.
        for vector,target in ((0x33c0,0x7404),(0x33c6,0x748c),(0x33cc,0x74d8),(0x33d2,0x758c)):
            assert bytes(u.mem_read(vector,2))==bytes.fromhex('4ef9')
            u.mem_write(vector+2,struct.pack('>I',target))
        u.mem_write(0x902c,struct.pack('>III',0x40000,0x50000,0x50000+26880))
        u.mem_write(0x842a,struct.pack('>I',0x70000))
        u.mem_write(0x8d9a,struct.pack('>168H',*(160*y for y in range(168))))
        u.mem_write(0x919a,struct.pack('>I',0x26000))
        u.mem_write(0x8706,struct.pack('>H',36))
        u.mem_write(0x8485,bytes(256))
        u.mem_write(0x8583,bytes(1));u.mem_write(0x8710,struct.pack('>H',case.get('stationary',0)))
        call(0x1bec)
        u.mem_write(0x20000,view_bytes(case.get('shape',0)))
        for n in range(3):
            ptr=0x26000+66*n
            obj=bytearray(66)
            struct.pack_into('>HHHH',obj,0,14336 if case.get('shape',0) else 4,n,80 if n==0 else 30 if n==1 else 34 if case['flags'] else 100,100)
            u.mem_write(ptr,bytes(obj))
            u.mem_write(0x8732+254*4,struct.pack('>I',0x20000))
            call(0x6cb0,struct.pack('>IH',ptr,254))
            obj=bytearray(u.mem_read(ptr,66))
            x=struct.unpack_from('>H',obj,4)[0]
            struct.pack_into('>I',obj,0x1e,struct.unpack_from('>I',obj,0x1a)[0])
            # Separate buffers contain the largest aligned49x75 backup.
            struct.pack_into('>I',obj,0x22,0x60000+n*16384)
            struct.pack_into('>HH',obj,0x26,x,100)
            struct.pack_into('>HHHHHHH',obj,0x2e,case.get('step',1),1,case['old_count'],3 if n==1 else 7,case['value'] if n else 0,0 if case['value2']<2 else case['value2']-1,4)
            flags=0 if not n and not case.get('ego',0) else 0x55|(0x20 if case['value2'] else 0)
            scene=case.get('scene',0)
            completion=248+case['notification']*2 if case.get('notification',0) else 40+n
            if scene==1: flags |= 2048
            if scene==2: flags |= 256
            if scene in (5,6): flags |= 2
            if scene==7: flags &= ~4
            if scene==8: struct.pack_into('>H',obj,0x3a,15)
            struct.pack_into('>H',obj,0x3c,flags)
            if case['value']==2: obj[0x3e:0x42]=bytes([2,completion,255,0])
            elif case['value']==3: obj[0x3e:0x42]=bytes([x+4,100,1,completion])
            else: obj[0x3e:0x42]=bytes([completion if case.get('notification',0) else 3,0,0,0])
            u.mem_write(ptr,bytes(obj))
        seq=SEQUENCES[case['resource']]
        u.mem_write(0x86fc,struct.pack('>H',len(seq)))
        u.mem_write(0x8712,struct.pack('>'+str(len(seq)+1)+'I',*(0x26000+66*n for n in seq),0))
        u.mem_write(0x90ce,bytes(2))
        u.mem_write(0x40000,bytes(26880));u.mem_write(0x50000,bytes([3 if scene==2 else 4])*26880);u.mem_write(0x70000,bytes(26880))
        if scene:
            control=(4,3,4,2,1,1,0,2,0)[scene]
            for y in range(98,103):
                for x in (32,33,78,79): u.mem_write(0x50000+y*160+x,bytes([control]))
        call(0x1376)
        u.mem_write(0x9048,struct.pack('>H',case['seed']));draws=0
        scheduler=case.get('word_count',-1)
        if scheduler>=0:
            u.mem_write(0x28000,scheduler_program(scheduler))
            u.mem_write(0x8b1a,struct.pack('>I',0x28000))
            u.mem_write(0x86fe,struct.pack('>H',1));u.mem_write(0x8bb0,bytes(4))
            u.mem_write(0x7b35,bytes([1]));u.mem_write(0x857f,bytes([1]));u.mem_write(0x8581,bytes([7]))
            dispatch=case.get('dispatch',0)
            if dispatch:
                secondary,global_code=dispatch_programs(dispatch)
                if dispatch!=5:
                    u.mem_write(0x29000,secondary)
                    u.mem_write(0x8b24,struct.pack('>I',0x29000))
                    u.mem_write(0x86fe,struct.pack('>H',2))
                if dispatch!=1:
                    u.mem_write(0x2a000,global_code)
                    u.mem_write(0x8bb0,struct.pack('>I',0x2a000))
                if dispatch in (3,4):
                    u.mem_write(0x9120,bytes([1]));u.mem_write(0x9144,bytes([1 if dispatch==3 else 0]))
        if case.get('reentry',0):
            primary,secondary=reentry_programs(case['reentry'])
            u.mem_write(0x28000,primary);u.mem_write(0x29000,secondary);u.mem_write(0x2a000,secondary)
            u.mem_write(0x8b1a,struct.pack('>IIBB',0x28000,0,255,0))
            u.mem_write(0x8485+9,bytes([case['old_step']]))
            u.mem_write(0x8485+7,bytes([2,4]))
            u.mem_write(0x910c,bytes([case['border']])+bytes(19))
        frames=[]
        for frame in range(case.get('step_count',8)):
            if scheduler>=0:
                u.reg_write(UC_M68K_REG_SR,0x2000);u.reg_write(UC_M68K_REG_A7,0xf0000)
                phase='frame'
                try:
                    u.emu_start(0x3834,0x37fc,count=2000000)
                except Exception as error:
                    raise RuntimeError((case,hex(u.reg_read(UC_M68K_REG_PC)),hex(u.reg_read(UC_M68K_REG_A7)),[hex(pc) for pc in recent],bindings)) from error
                assert u.reg_read(UC_M68K_REG_PC)==0x37fc,case
                if case.get('reentry',0):
                    # Normalize to the next original input-preparation boundary:
                    # actual2bb0 clears controllers;3802..380e clearsv11/v9.
                    phase='boundary'
                    u.emu_start(0x37fc,0x3810,count=1000)
                    phase='helper'
                    assert u.reg_read(UC_M68K_REG_PC)==0x3810
            else:
                call(0x1516)
            objects=[]
            for n in range(3):
                obj=bytes(u.mem_read(0x26000+66*n,66))
                word=lambda off:struct.unpack_from('>H',obj,off)[0]
                signed=lambda off:struct.unpack_from('>h',obj,off)[0]
                objects.append(dict(id=n,x=signed(4),y=signed(6),previous_x=signed(0x26),previous_y=signed(0x28),
                    direction=word(0x34),motion=word(0x36),cycle=word(0x38),cel=word(0x16),loop=word(0xe),
                    cycle_count=word(0x32),flags=word(0x3c)&0x3fff,priority=word(0x3a),
                    count=obj[0x3e] if (word(0x36) if scheduler>=0 else case['value'])==1 else obj[0x40] if (word(0x36) if scheduler>=0 else case['value'])==2 else 0))
                if scheduler>=0:objects[-1].update(shared_first=obj[0x3e],step_size=word(0x2e),cycle_time=word(0x30))
            visual=logical(u,0x40000);priority=bytes(u.mem_read(0x50000,26880))
            frames.append(dict(objects=objects,seed=struct.unpack('>H',u.mem_read(0x9048,2))[0],draws=draws,
                variables=bytes(u.mem_read(0x8485,64)).hex(),visual=fnv(visual),priority=fnv(priority),visual_rle=rle(visual),priority_rle=rle(priority)))
            if scheduler>=0:frames[-1].update(player_control=bool(u.mem_read(0x857f,1)[0]),input_direction=u.mem_read(0x8581,1)[0])
            if case.get('notification',0):frames[-1]['aliases']=[u.mem_read(0x8485+i,1)[0] for i in (250,252,254)]
        result=dict(trace=frames)
        if scheduler>=0:result['program']=(reentry_programs(case['reentry'])[0] if case.get('reentry',0) else scheduler_program(scheduler)).hex()
        if case.get('reentry',0):
            count=struct.unpack('>H',u.mem_read(0x86fe,2))[0]
            result.update(logics=[u.mem_read(0x8b1a+10*n+8,1)[0] for n in range(count)],
                          exclusive=u.mem_read(0x9144,1)[0] if u.mem_read(0x9120,1)[0] else -1,
                          global_=u.mem_read(0x8bb8,1)[0] if any(u.mem_read(0x8bb0,4)) else -1)
            result['global']=result.pop('global_')
        results.append(result)
    return results


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('extra','game','interpreter','artifacts'):ap.add_argument('--'+name,type=Path,required=True)
    ap.add_argument('--exe',type=Path)
    ap.add_argument('--original-only',action='store_true')
    ap.add_argument('--reuse-original',type=Path)
    ap.add_argument('--long-frames',action='store_true')
    ap.add_argument('--step-boundaries',action='store_true')
    ap.add_argument('--scheduler',action='store_true')
    ap.add_argument('--retained-block',action='store_true')
    ap.add_argument('--ego-frames',action='store_true')
    ap.add_argument('--control-scenes',action='store_true')
    ap.add_argument('--dispatch-contexts',action='store_true')
    ap.add_argument('--varying-shapes',action='store_true')
    ap.add_argument('--notification-aliases',action='store_true')
    ap.add_argument('--reentry-contexts',action='store_true')
    ap.add_argument('--static-pictures',action='store_true')
    ap.add_argument('--static-identity',type=int,choices=(0,1,65535))
    args=ap.parse_args();args.artifacts.mkdir(parents=True,exist_ok=False)
    prg=args.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    cases=[dict(kind='movement_frames',seed=seed,resource=seq,value=mode,value2=cycle,old_count=count,flags=close)
        for seed,seq,mode,cycle,count,close in itertools.product((0x1234,),range(4),range(4),range(4),(1,2),range(2))]
    if args.long_frames:
        cases=[dict(c,step_count=64) for c in cases]
    if args.step_boundaries:
        cases=[dict(c,step=step) for c in cases if c['old_count']==1 for step in (0,4,255)]
    if args.scheduler:
        cases=[dict(c,kind='movement_scheduler',word_count=program) for c in cases if c['old_count']==1 and c['resource'] in (0,2) for program in range(5)]
    if args.ego_frames:
        assert args.scheduler
        cases=[dict(c,ego=1,word_count=5) for c in cases if c['word_count']==0]
    if args.retained_block:
        assert args.scheduler
        cases=[dict(c,stationary=110) for c in cases if c['word_count']==4]
    if args.control_scenes:
        assert args.scheduler and not(args.ego_frames or args.retained_block or args.long_frames or args.step_boundaries)
        cases=[dict(kind='movement_scheduler',seed=0x1234,resource=seq,value=motion,value2=cycle,
                    old_count=1,flags=0,ego=1,word_count=0,scene=scene)
               for seq,motion,cycle,scene in itertools.product((0,2),range(4),(1,3),range(1,9))]
    if args.dispatch_contexts:
        assert args.scheduler and not(args.control_scenes or args.ego_frames or args.retained_block or args.long_frames or args.step_boundaries)
        cases=[dict(kind='movement_scheduler',seed=0x1234,resource=seq,value=motion,value2=cycle,
                    old_count=1,flags=0,ego=1,word_count=0,dispatch=dispatch)
               for seq,motion,cycle,dispatch in itertools.product((0,2),range(4),(1,3),range(1,6))]
    if args.varying_shapes:
        assert args.scheduler and not(args.control_scenes or args.dispatch_contexts or args.ego_frames or args.retained_block or args.long_frames or args.step_boundaries)
        cases=[dict(kind='movement_scheduler',seed=0x1234,resource=seq,value=motion,value2=cycle,
                    old_count=1,flags=0,ego=1,word_count=0,shape=1)
               for seq,motion,cycle in itertools.product((0,2),range(4),(1,2))]
    if args.notification_aliases:
        assert args.scheduler and not any((args.control_scenes,args.dispatch_contexts,args.varying_shapes,args.ego_frames,args.retained_block,args.long_frames,args.step_boundaries))
        cases=[dict(kind='movement_scheduler',seed=0x1234,resource=seq,value=motion,value2=cycle,old_count=1,flags=0,ego=1,word_count=3 if alias==1 else 0,notification=alias)
               for seq,motion,cycle,alias in itertools.product((0,2),range(4),(1,2),range(1,4))]
    if args.reentry_contexts:
        assert args.scheduler and not any((args.control_scenes,args.dispatch_contexts,args.varying_shapes,args.notification_aliases,args.ego_frames,args.retained_block,args.long_frames,args.step_boundaries))
        cases=[dict(kind='movement_scheduler',seed=0x1234,resource=seq,value=0,value2=1,old_count=1,flags=0,ego=1,word_count=0,
                    step_count=1,reentry=variant,old_step=words,border=controller)
               for seq,variant,words,controller in itertools.product((0,2),range(1,4),(0,2,5),(0,1))]
    if args.static_pictures:
        assert args.scheduler and not any((args.control_scenes,args.dispatch_contexts,args.varying_shapes,args.notification_aliases,args.reentry_contexts,args.ego_frames,args.retained_block,args.long_frames,args.step_boundaries))
        cases=[dict(kind='movement_scheduler',seed=0x1234,resource=seq,value=motion,value2=cycle,old_count=1,flags=1,ego=ego,word_count=6)
               for seq,motion,cycle,ego in itertools.product(range(4),(0,1),(0,3),(0,1))]
    assert args.static_identity is None or args.static_pictures
    static_observations=[]
    frame_count=sum(c.get('step_count',8) for c in cases)
    if args.reuse_original:
        saved=json.loads(args.reuse_original.read_text())
        assert saved.get('static_identity')==args.static_identity
        static_observations=saved.get('static_identity_observations',[])
        assert saved['original_interpreter_sha256']==IDENTITY and saved['cases']==cases and saved['trace_schema']==(4 if args.scheduler else 2)
        assert saved['synthetic_view_sha256']==hashlib.sha256(view_bytes(1 if args.varying_shapes else 0)).hexdigest()
        assert not any((args.reuse_original.parent/n).exists() for n in ('INVALID.txt','INCOMPLETE.txt'))
        expected=saved['results']
        if args.scheduler:
            assert all(saved['scheduler_program_sha256'][i]==hashlib.sha256(scheduler_program(i)).hexdigest() for i in {c['word_count'] for c in cases})
            for case,result in zip(cases,expected):result.setdefault('program',scheduler_program(case['word_count']).hex())
    else:
        expected=capture(prg,cases,args.static_identity,static_observations)
    provenance=dict(trace_schema=4 if args.scheduler else 2,original_interpreter_sha256=IDENTITY,stubbed_helpers=[],original_frame='3834..3990 script scheduler through1516 and actual16-color graphics' if args.scheduler else '1516 through3ec0/12f6/1376 and actual16-color graphics helpers',synthetic_view_sha256=hashlib.sha256(view_bytes(1 if args.varying_shapes else 0)).hexdigest(),scheduler_program_sha256=[hashlib.sha256(scheduler_program(i)).hexdigest() for i in range(7)] if args.scheduler else None)
    if args.static_pictures:
        provenance['static_identity']=args.static_identity
        provenance['static_identity_observations']=static_observations
    if args.reentry_contexts:
        provenance['stubbed_helpers']=['3b24 binds only fixed synthetic logic253/254; resource I/O/decoding excluded']
        provenance['reentry_program_sha256']=[hashlib.sha256(p).hexdigest() for i in range(1,4) for p in reentry_programs(i)]
        provenance['boundary_normalization']='Actual original37fc..3810 next-input preparation after each complete frame; callee copies capture state before that reset'
    (args.artifacts/'original.json').write_text(json.dumps(dict(cases=cases,results=expected,**provenance),indent=2)+'\n')
    if args.original_only: print(json.dumps(dict(original_cases=len(cases),frames=frame_count)));return
    assert args.exe
    c=Client(args.exe.resolve(),args.artifacts/'run',args.extra.resolve());actual=[]
    try:
        c.launch(args.game.resolve(),'atari','kq2','agi');enter_game(c)
        for start in range(0,len(cases),8):actual.extend(c.command('agi_fixtures',cases=cases[start:start+8])['results'])
        c.close()
    except BaseException:c.abort();raise
    assert len(actual)==len(expected)==len(cases)
    comparisons=[dict(input=case,original=want,ce={k:got[k] for k in want},equal=all(got[k]==v for k,v in want.items())) for case,want,got in zip(cases,expected,actual)]
    failures=[x for x in comparisons if not x['equal']]
    report=dict(result='MISMATCH' if failures else 'PASS',cases=len(cases),frames=frame_count,mismatches=len(failures),first_divergence=failures[0] if failures else None,**provenance,ce_executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),comparisons=comparisons,limitations=['Fixed synthetic4-loop3-cel2x2 views; one persistent synthetic logic/six fixed programs; input/timer wait/room/save excluded'] if args.scheduler else ['Fixed synthetic4-loop3-cel2x2 views; no script scheduler/input/room/save integration in this suite'])
    if args.static_pictures:
        report['limitations']=['32 real-VM full-frame static-picture/actor contexts; frame1 auto addition and frame4 fixed14 addition,active/inactive ego,normal/wander and forward/reverse cycles,all4 registration sequences','No original helper stubs; fixed2x2 synthetic views; static composition overlaps live sprites and affects their subsequent movement/control sampling; save/input/timer excluded']
    if args.control_scenes:
        report['limitations']=['Fixed2x2 views; eight terrain/priority scenes, one persistent program, active ego and normal/aliased registration',
                               'Land/water,trigger,conditional/black barriers,ignore-blocks,automatic priority and priority15; input/timer/room/save excluded']
    if args.dispatch_contexts:
        report['limitations']=['Fixed2x2 views; up to two persistent scripts plus a global script; exclusive selection0/1',
                               'Five fixed scheduling contexts and normal/aliased registration; input/timer/room/save excluded']
    if args.varying_shapes:
        report['limitations']=['Synthetic cel sequence1x1,6x32,49x75; original16KiB object reservations and separate buffers',
                               'Normal/end cycles, four motion modes, normal/aliased registration; one persistent script',
                               'Actual view decoding/cel pixels separately qualified by the946-cel corpus; input/room/save excluded']
    if args.notification_aliases:
        report['limitations']=['Fixed2x2 views; motion/animation completion targets250/252/254; normal/end cycles,four motion modes,normal/aliased registration',
                               'Actual original scheduler,notification writes and graphics without helper stubs; sound completion and save snapshots are separate']
    if args.reentry_contexts:
        report['limitations']=['Three fixed call/persistent/global loading contexts; one complete frame; selected v9/controller/border inputs',
                               'Original3b24 resource binding stubbed to fixed synthetic code, native resources preloaded; full resource loading remains unqualified',
                               provenance['boundary_normalization']]
    (args.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({k:v for k,v in report.items() if k not in ('comparisons','first_divergence')}))
    if failures: print(json.dumps(failures[0])[:2500]);raise SystemExit(1)

if __name__=='__main__': main()
