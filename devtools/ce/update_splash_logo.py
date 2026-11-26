#!/usr/bin/env python3
"""Embed the existing launcher bitmap in the startup splash without changing its artwork."""
from pathlib import Path
import struct

root = Path(__file__).resolve().parents[2]
source = root / 'gui/themes/common/comfort-logo.bmp'
header = root / 'engines/logo_data.h'
data = source.read_bytes()
assert data[:2] == b'BM'
assert struct.unpack_from('<ii', data, 18) == (240, 80)
prefix = header.read_text(encoding='utf-8').split('\n// ', 1)[0]
lines = [', '.join('0x%02x' % b for b in data[i:i + 16]) for i in range(0, len(data), 16)]
header.write_text(prefix + '\n// Embedded Comfort Edition launcher bitmap.\n'
                  '// Source: gui/themes/common/comfort-logo.bmp\n'
                  '// Regenerate: python devtools/ce/update_splash_logo.py\n\n'
                  'static const byte logo_data[] = {\n\t' + ',\n\t'.join(lines) + '\n};\n', encoding='utf-8')
print('Embedded %d bytes from %s' % (len(data), source.relative_to(root)))
