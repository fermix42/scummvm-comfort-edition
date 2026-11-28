#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic malformed-container tests; contains no original game data."""
import struct
import unittest

from extract_kq2_atarist import decode_stx, resource, DISK_SIZE, TRACK_SIZE


def fixture():
    header = bytearray(16)
    header[:4] = b'RSY\0'
    struct.pack_into('<H', header, 4, 3)
    header[10] = 80
    parts = [header]
    for number in range(80):
        missing = number == 79
        payload = b'' if missing else bytes([number]) * TRACK_SIZE
        parts.append(struct.pack('<IIHHHBB', 16 + len(payload), 0,
                                 0 if missing else 9, int(missing), 0, number, 0))
        parts.append(payload)
    return b''.join(parts)


class ExtractorTests(unittest.TestCase):
    def test_preserves_each_sector_and_reports_missing_final_track(self):
        raw, empty = decode_stx(fixture())
        self.assertEqual(len(raw), DISK_SIZE)
        self.assertEqual(empty, [79])
        for number in range(79):
            self.assertEqual(raw[number * TRACK_SIZE:(number + 1) * TRACK_SIZE],
                             bytes([number]) * TRACK_SIZE)
        self.assertEqual(raw[-TRACK_SIZE:], bytes(TRACK_SIZE))

    def test_rejects_truncation_trailing_data_and_wrong_version(self):
        original = fixture()
        for bad in (original[:15], original[:-1], original + b'X',
                    original[:4] + b'\x04\0' + original[6:]):
            with self.subTest(length=len(bad)), self.assertRaises(ValueError):
                decode_stx(bad)

    def test_rejects_fuzzy_descriptor_and_duplicate_tracks(self):
        for offset, value in ((20, 1), (26, 1), (30, 80),
                              (16 + 16 + TRACK_SIZE + 14, 0)):
            bad = bytearray(fixture())
            bad[offset] = value
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                decode_stx(bad)

    def test_resource_must_not_cross_missing_track(self):
        raw = bytearray(DISK_SIZE)
        pos = DISK_SIZE - TRACK_SIZE - 6
        raw[pos:pos + 5] = b'\x12\x34\x01\x02\0'
        with self.assertRaises(ValueError):
            resource(raw, pos, padded=True)
        self.assertEqual(resource(raw, pos), b'\0\0')
        with self.assertRaises(ValueError):
            resource(raw, -1)


if __name__ == '__main__':
    unittest.main()
