"""Regression for the MacVenture container exporter's one-byte length code."""
import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest

repo = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('macventure_export', repo / 'devtools/macventure_export_all.py')
exporter = importlib.util.module_from_spec(spec)
spec.loader.exec_module(exporter)

class ContainerExportTest(unittest.TestCase):
    def test_one_byte_item(self):
        table = struct.pack('>H', 1) + struct.pack('>15H', *([65535] * 15))
        table += bytes([0x10] + [0] * 15)
        table += (54 * 8).to_bytes(3, 'big') + bytes(3) + bytes(40)
        with tempfile.TemporaryDirectory(prefix='macventure-export-') as temp:
            path = Path(temp) / 'filter'
            path.write_bytes(struct.pack('>I', 0x80000005) + b'\x91' + table)
            item = exporter.parse_container(path)['items'][0]
        self.assertEqual(item['size'], 1)
        self.assertEqual(item['data'], b'\x91')

if __name__ == '__main__':
    unittest.main()
