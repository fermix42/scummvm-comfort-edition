#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read-only Macintosh SCI audit. Emits metadata, never game bytes, into --output.

The optional reference probe executes a pinned original 68000 leaf routine;
it is not a Macintosh OS or whole-game emulation/qualification.
"""
import argparse
import collections
import hashlib
import json
import pathlib
import re
import struct
import subprocess
import sys


def sha(data):
    return hashlib.sha256(data).hexdigest()


def resource_fork(path):
    data = path.read_bytes()
    if data[0] == 0 and 0 < data[1] <= 63 and data[65:69] == b'APPL':
        data_size, resource_size = struct.unpack_from('>II', data, 83)
        off = 128 + (data_size + 127) // 128 * 128
        data = data[off:off + resource_size]
    if data[:4] == bytes.fromhex('00051607'):
        for i in range(struct.unpack_from('>H', data, 24)[0]):
            kind, off, size = struct.unpack_from('>III', data, 26 + i * 12)
            if kind == 2:
                data = data[off:off + size]
                break
        else:
            raise ValueError('AppleDouble resource fork absent')
    data_off, map_off, _, _ = struct.unpack_from('>4I', data)
    types_off = struct.unpack_from('>H', data, map_off + 24)[0] + map_off
    result = {}
    for i in range(struct.unpack_from('>H', data, types_off)[0] + 1):
        pos = types_off + 2 + 8 * i
        kind = data[pos:pos + 4].decode('mac_roman')
        count, refs = struct.unpack_from('>HH', data, pos + 4)
        for j in range(count + 1):
            ref = types_off + refs + j * 12
            rid = struct.unpack_from('>h', data, ref)[0]
            off = data_off + int.from_bytes(data[ref + 5:ref + 8], 'big')
            size = struct.unpack_from('>I', data, off)[0]
            result[kind, rid] = data[off + 4:off + 4 + size]
    return result


def lzw0(data, size):
    # SCI0 uses LSB-first, late change, and output-offset dictionary entries.
    out = bytearray()
    table = {}
    bits, width, next_code, limit = 0, 9, 258, 512
    while len(out) < size:
        pos, shift = divmod(bits, 8)
        if bits + width > len(data) * 8:
            raise ValueError('truncated LZW')
        code = (int.from_bytes(data[pos:pos + 3], 'little') >> shift) & ((1 << width) - 1)
        bits += width
        if code == 257:
            break
        if code == 256:
            table.clear()
            width, next_code, limit = 9, 258, 512
            continue
        start = len(out)
        if code < 256:
            out.append(code)
        else:
            offset, length = table[code]
            for i in range(length):
                if len(out) == size:
                    break
                out.append(out[offset + i])
        if next_code < 4096:
            if next_code == limit and width < 12:
                width += 1
                limit = 1 << width
            table[next_code] = (start, len(out) - start + 1)
            next_code += 1
    if len(out) != size:
        raise ValueError(f'LZW size {len(out)} != {size}')
    return bytes(out)


def read_game(game):
    files = {p.name.lower(): p for p in game.iterdir() if p.is_file()}
    table = files['resource.map'].read_bytes()
    volumes = {}
    resources, rows = {}, []
    for pos in range(0, len(table), 6):
        rid, address = struct.unpack_from('<HI', table, pos)
        if address == 0xffffffff:
            break
        volume, offset = address >> 26, address & 0x3ffffff
        if volume not in volumes:
            volumes[volume] = files[f'resource.{volume:03d}'].read_bytes()
        data = volumes[volume]
        header_id, packed, unpacked, method = struct.unpack_from('<4H', data, offset)
        if header_id != rid:
            raise ValueError('map/header identity mismatch')
        body = data[offset + 8:offset + 8 + packed - 4]
        key = (rid >> 11, rid & 2047)
        row = dict(type=key[0], number=key[1], volume=volume, offset=offset,
                   packed=packed - 4, unpacked=unpacked, method=method)
        if method in (0, 1, 2):
            payload = body if method == 0 else lzw0(body, unpacked) if method == 1 else huffman(body, unpacked)
            if len(payload) != unpacked:
                raise ValueError('resource size mismatch')
            row['decoded_sha256'] = sha(payload)
            if key in resources and resources[key] != payload:
                row['duplicate_differs'] = True
            resources.setdefault(key, payload)
        rows.append(row)
    return resources, rows


def huffman(data, size):
    count, terminator = data[0], data[1] | 0x100
    nodes = data[2:2 + count * 2]
    bits, out = (2 + count * 2) * 8, bytearray()
    def read(n):
        nonlocal bits
        value = 0
        for _ in range(n):
            value = (value << 1) | ((data[bits // 8] >> (7 - bits % 8)) & 1)
            bits += 1
        return value
    while len(out) < size:
        node = 0
        while nodes[node + 1]:
            right = read(1)
            step = nodes[node + 1] & 15 if right else nodes[node + 1] >> 4
            if right and step == 0:
                value = read(8) | 0x100
                break
            node += step * 2
        else:
            value = nodes[node]
        if value == terminator:
            break
        out.append(value & 255)
    if len(out) != size:
        raise ValueError('Huffman size mismatch')
    return bytes(out)


def script_calls(repo, resources):
    text = (repo / 'engines/sci/engine/kernel_tables.h').read_text()
    formats = re.findall(r'\{(Script_[^}]+)\}', text.split('g_base_opcode_formats[128][4] = {', 1)[1])
    assert len(formats) == 128
    calls, errors, blocks = [], [], 0
    for (kind, number), data in resources.items():
        if kind != 2:
            continue
        pos = 0
        while pos + 4 <= len(data):
            block, size = struct.unpack_from('<HH', data, pos)
            if block == 0:
                break
            if size < 4 or pos + size > len(data):
                errors.append(dict(script=number, offset=pos, error='invalid block bounds'))
                break
            if block == 2:
                blocks += 1
                cursor = pos + 4
                while cursor < pos + size:
                    start = cursor
                    ext = data[cursor]
                    cursor += 1
                    opcode, params = ext >> 1, []
                    for form in formats[opcode].split(','):
                        form = form.strip()
                        if form in ('Script_None', 'Script_End'):
                            continue
                        if form == 'Script_Invalid':
                            errors.append(dict(script=number, offset=start, error='invalid opcode or code padding'))
                            cursor = pos + size
                            break
                        width = 1 if form.endswith('Byte') or (ext & 1 and not form.endswith('Word')) else 2
                        params.append(int.from_bytes(data[cursor:cursor + width], 'little'))
                        cursor += width
                    if opcode == 0x21:
                        calls.append(dict(script=number, offset=start, kernel=params[0], frame_bytes=params[1]))
                    if ext == 0x7d:
                        cursor = data.index(0, cursor) + 1
                    if cursor > pos + size:
                        errors.append(dict(script=number, offset=start, error='code-block overrun'))
            pos += size
    voc900 = resources.get((6, 900), b'')
    def sci1_vocab(data):
        if len(data) < 0x1fe:
            return False
        off = 0x1fe
        while off < len(data):
            off += 1
            while True:
                if off >= len(data):
                    return False
                value = data[off]
                off += 1
                if value == 0:
                    break
            off += 3
        return off == len(data)
    default_names = re.findall(r'"([^"]+)"', text.split('s_defaultKernelNames[] = {', 1)[1].split('};', 1)[0])
    sci0_names = default_names[:]
    sci0_names[0x29:0x29] = ['FOpen', 'FPuts', 'FGets', 'FClose']
    sci0_names[0x55] = 'DoAvoider'
    conflicts = [dict(kernel=k, sci0_name=sci0_names[k], sci01_name=default_names[k],
                      call_sites=sum(c['kernel'] == k for c in calls))
                 for k in range(0x72) if sci0_names[k] != default_names[k]]
    return dict(code_blocks=blocks, calls=calls, decode_limits=errors,
                vocab999_present=(6, 999) in resources,
                hasSci1Voc900=sci1_vocab(voc900),
                sci0_vs_sci01_dispatch=conflicts,
                kernel_counts=dict(collections.Counter(f'{x["kernel"]:02x}' for x in calls)))


def original_dispatch(fork, probe):
    resources = resource_fork(fork)
    code1 = resources['CODE', 1]
    profiles = {
        '782ffd8ecffd784e2794058fb609c24f2091796a3ce5c4590f6ff52917190333': (0x3818, 0x36b0, 0xcd4, 0x809a),
        '27207ade1e8badb7ea68151d527a38bfbc14a97464615f3bf5e05a1b229b6a87': (0x381c, 0x36b4, 0xcd8, 0x809a),
        'd6cec856a60eb71be617a64cc21fd8d4210328c3ab41a4828c16d4f57bcd20b2': (0x3818, 0x36b0, 0xcd4, 0x8092),
    }
    if sha(code1) not in profiles:
        raise ValueError('Unrecognized original CODE1: offset tables must not be reused')
    expected_below, display_mode, accumulator, graph_entry = profiles[sha(code1)]
    code0, data = resources['CODE', 0], resources['CODE', 256]
    above, below, jump_size, jump_offset = struct.unpack_from('>4I', code0)
    assert below == expected_below and jump_offset == 0x20
    # Original VM CODE1:b8a indexes A5-0xb90. CODE256 is the A5 data image;
    # CODE257 relocations distinguish CODE1-relative pointers from A5 jumps.
    reloc = resources['CODE', 257]
    count = struct.unpack_from('>I', reloc)[0]
    a5_relocations = set(struct.unpack_from(f'>{count + 1}i', reloc, 4))
    table = []
    for kernel in range(0x72):
        data_offset = below - 0xb90 + kernel * 4
        target = struct.unpack_from('>I', data, data_offset)[0]
        relative = data_offset - below
        if relative in a5_relocations:
            jump = 16 + target - 2 - jump_offset
            offset, ins, segment, trap = struct.unpack_from('>4H', code0, jump)
            assert ins == 0x3f3c and trap == 0xa9f0
            offset += 4
        else:
            segment, offset = 1, target + 4
        table.append(dict(kernel=kernel, segment=segment, offset=offset,
                          pointer=target, relocation='A5' if relative in a5_relocations else 'CODE1'))
    assert table[0x70]['segment'] == 1 and table[0x70]['offset'] == graph_entry
    result = dict(code1_sha256=sha(code1), resources=[dict(type=k[0], id=k[1], size=len(v), sha256=sha(v)) for k,v in resources.items()],
                  kernel_table=table, graph2=[])
    if probe:
        from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN
        from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_A5, UC_M68K_REG_A7, UC_M68K_REG_PC
        for mode in (0, 1, 2, 65535):
            u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
            u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
            u.mem_map(0x1000, 0xff000)
            base, a5, sp, args, end = 0x10000, 0x50000, 0x9ff00, 0x60000, 0x80000
            u.mem_write(base, code1)
            u.reg_write(UC_M68K_REG_A5, a5)
            u.reg_write(UC_M68K_REG_A7, sp)
            u.mem_write(sp, struct.pack('>II', end, args))
            u.mem_write(args - 2, struct.pack('>HH', 2, 1))
            u.mem_write(a5 - display_mode, struct.pack('>H', mode))
            u.mem_write(a5 - accumulator, b'\x12\x34')
            before = bytes(u.mem_read(0x1000, 0xff000))
            u.emu_start(base + graph_entry, end, count=1000)
            after = bytes(u.mem_read(0x1000, 0xff000))
            changed = [p + 0x1000 for p, (a, b) in enumerate(zip(before, after)) if a != b]
            acc = struct.unpack('>H', u.mem_read(a5 - accumulator, 2))[0]
            assert acc == (16 if mode == 0 else 2)
            assert u.reg_read(UC_M68K_REG_PC) == end
            assert u.reg_read(UC_M68K_REG_A7) == sp + 4
            assert all(sp - 16 <= p < sp or a5 - accumulator <= p < a5 - accumulator + 2 for p in changed)
            result['graph2'].append(dict(mode_word=mode, result=acc, changed_addresses=changed,
                                          returned=True, instructions_limit=1000))
    return result


def source_inventory(repo):
    text = (repo / 'engines/sci/detection_tables.h').read_text()
    matches = list(re.finditer(r'\{\s*"([^"]+)",\s*"([^"]*)",\s*\{', text))
    variants = []
    for i, match in enumerate(matches):
        end = matches[i + 1].start() if i + 1 < len(matches) else len(text)
        block = text[match.start():end]
        platform = re.search(r'Common::kPlatformMacintosh,\s*(.*?),\s*(GUIO[^\n]*)', block)
        if platform:
            context = text[max(0, match.start() - 450):match.start()].splitlines()
            comments = []
            for line in reversed(context):
                if line.strip().startswith('//'):
                    comments.insert(0, line.strip()[2:].strip())
                elif line.strip():
                    break
            variants.append(dict(game=match[1], extra=match[2], line=text.count('\n', 0, match.start())+1,
                                 flags=platform[1], gui=platform[2], comments=comments))
    findings = []
    for path in sorted((repo / 'engines/sci').rglob('*')):
        if path.suffix not in ('.cpp', '.h'):
            continue
        lines = path.read_text(errors='replace').splitlines()
        for i, line in enumerate(lines):
            if re.search(r'TODO|FIXME|unimplemented|not implemented|unsupported|\berror\s*\(|MAP_DUMMY|MAP_STUB|kStub', line, re.I):
                context = '\n'.join(lines[max(0,i-4):i+5])
                findings.append(dict(path=path.relative_to(repo).as_posix(), line=i+1, text=line.strip(),
                                     mac_context=bool(re.search(r'\bMac\b|Macintosh|480x300', context)), context=context))
    return dict(mac_variants=variants, source_candidates=findings)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--repo', type=pathlib.Path, default=pathlib.Path(__file__).resolve().parents[2])
    parser.add_argument('--game', type=pathlib.Path)
    parser.add_argument('--original', type=pathlib.Path)
    parser.add_argument('--probe-original', action='store_true')
    parser.add_argument('--python-deps', type=pathlib.Path)
    parser.add_argument('--output', type=pathlib.Path, required=True)
    args = parser.parse_args()
    if args.python_deps:
        sys.path.insert(0, str(args.python_deps))
    result = source_inventory(args.repo)
    result['baseline'] = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=args.repo, text=True).strip()
    if args.game:
        resources, rows = read_game(args.game)
        result['game_resources'] = rows
        result['scripts'] = script_calls(args.repo, resources)
    if args.original:
        result['original'] = original_dispatch(args.original, args.probe_original)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(dict(output=str(args.output), mac_variants=len(result['mac_variants']),
                          source_candidates=len(result['source_candidates']),
                          script_calls=len(result.get('scripts', {}).get('calls', [])),
                          original_probes=len(result.get('original', {}).get('graph2', [])))))


if __name__ == '__main__':
    main()
