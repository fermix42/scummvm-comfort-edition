#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Observe authored parser acceptance/rejection/recovery through original IKBD.

Same protected-game arguments as original_restart.py, with --skip-intro.
No memory writes or replaced original routines, scripts or resources.
"""
from agi_atarist_original_restart import main


def console_response(console):
    prefix = 'I don\'t understand "'
    if prefix in console:
        # Console wrapping may split an unknown token; incremental prompt echo
        # can also wrap onto a line without its underscore cursor.
        message = console[console.rfind(prefix):].split('".',1)[0]+'".'
        return message.replace('\r','').replace('\n','')
    return ' '.join(line.strip() for line in console.splitlines() if line.strip() and not line.rstrip().endswith('_'))


def capture(args,client,report,snapshot,disks):
    phases=[]
    log=client.root/'stderr.log'
    for command in ('look tree','look tree xyzzy','look tree!','look tree','','x'*45,'look tree'):
        before=snapshot();start=len(log.read_text(errors='replace'))
        if len(command)>38:
            assert set(command)=={'x'}
            for char in command:client.key(45,frames=6)
            client.key(28,frames=6)
        elif command.endswith('!'):
            client.type_text(command[:-1]);client.command('keydown 42');client.key(2);client.command('keyup 42');client.key(28)
        else:
            client.type_text(command+'\n')
        client.step(120);disks()
        current=snapshot()
        # A real original text acknowledgement is an input boundary, not a
        # parser substitution. Record it if this response holds the VM.
        acknowledged=False
        if current['variables'][9] or current['variables'][11]:
            client.key(57);client.step(120);disks();current=snapshot();acknowledged=True
        assert current['room']==1 and current['ego']['direction']==0,current
        assert current['variables'][9]==current['variables'][11]==0,current
        console=log.read_text(errors='replace')[start:]
        assert len(console)>len(command),console
        response=console_response(console)
        phases.append(dict(command=command,before=before,settled=current,console=console,response=response,acknowledged=acknowledged))
    report.update(result='PASS',parser_phases=phases,limitations=['Actual original IKBD/input service/parser/authored scripts/console execute without helper stubs','Settled state and response text only; not instruction-by-instruction keyboard/display cadence','Protected original source disks unchanged; alternate command-window editing remains WP6'])


if __name__=='__main__':main(lifecycle=capture)
