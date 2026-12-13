#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the production repeated-sample decoder with bounded test streams.

Synthetic inputs test relative addressing, gain application and rejected bounds.
This is a production-function contract, not original-interpreter equivalence.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--cmake', type=Path, required=True)
    parser.add_argument('--generator')
    parser.add_argument('--arch')
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    source = Path(__file__).resolve().parents[2] / 'engines/macventure/sound.cpp'
    text = source.read_text(encoding='utf-8')
    start = text.index('void SoundAsset::decode12(')
    function = text[start:text.index('\nvoid SoundAsset::decode18(', start)]
    support = r'''
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <vector>
using byte = uint8_t;
using uint = unsigned int;
using uint16 = uint16_t;
using uint32 = uint32_t;
using uint64 = uint64_t;
using int16 = int16_t;
using int32 = int32_t;
using int64 = int64_t;
void warning(const char *, ...) {}
namespace Common {
template<typename T> using Array = std::vector<T>;
class SeekableReadStream {
public:
    std::vector<byte> data;
    int64 position = 0;
    explicit SeekableReadStream(std::vector<byte> bytes) : data(bytes) {}
    int64 size() const { return data.size(); }
    int64 pos() const { return position; }
    bool seek(int64 offset, int origin) {
        if (origin != SEEK_SET || offset < 0 || offset > size())
            throw std::runtime_error("invalid test-stream seek");
        position = offset;
        return true;
    }
    byte readByte() {
        if (position >= size())
            throw std::runtime_error("test-stream overread");
        return data[position++];
    }
    uint16 readUint16BE() { const uint16 high = readByte(); return (high << 8) | readByte(); }
    int16 readSint16BE() { return int16(readUint16BE()); }
    uint32 readUint32BE() { const uint32 high = readUint16BE(); return (high << 16) | readUint16BE(); }
};
}
class SoundAsset {
public:
    Common::Array<byte> _data;
    uint32 _length = 0;
    uint32 _frequency = 1;
    void decode12(Common::SeekableReadStream *stream);
};
'''
    cases = r'''
void require(bool result) {
    if (!result)
        throw std::runtime_error("sampled-sound contract failed");
}
void word(std::vector<byte> &data, unsigned offset, uint16 value) {
    data.at(offset) = value >> 8;
    data.at(offset + 1) = value & 255;
}
void longword(std::vector<byte> &data, unsigned offset, uint32 value) {
    word(data, offset, value >> 16);
    word(data, offset + 2, value & 65535);
}
std::vector<byte> fixture(unsigned table) {
    std::vector<byte> data(0x140);
    word(data, 0xc, 2);
    word(data, 0x34, 0x120 - 0x34);
    longword(data, 0x120, 10);
    longword(data, 0x126, 65536);
    word(data, 0xe2, uint16(int(table) - 0xe2));
    word(data, table, 256);
    word(data, table + 2, 128);
    data[0x12a] = 128;
    data[0x12b] = 160;
    data[0x12c] = 96;
    data[0x12d] = 64;
    return data;
}
int main() {
    try {
        unsigned count = 0;
        for (unsigned table : {0xf0U, 0xc0U}) {
            Common::SeekableReadStream stream(fixture(table));
            SoundAsset asset;
            asset.decode12(&stream);
            require(asset._data == std::vector<byte>({128, 160, 96, 64, 128, 144, 112, 96}));
            require(asset._frequency == 22100);
            ++count;
        }
        for (unsigned fault = 0; fault < 6; ++fault) {
            std::vector<byte> data = fixture(0xf0);
            switch (fault) {
            case 0: word(data, 0x34, uint16(-0x40)); break;
            case 1: word(data, 0xe2, 0x7fff); break;
            case 2: longword(data, 0x120, 5); break;
            case 3: longword(data, 0x120, 1000); break;
            case 4:
                data.resize(0x120 + 10 + 2048);
                longword(data, 0x120, 2054);
                word(data, 0xc, 65535);
                break;
            case 5: data.resize(0xe3); break;
            }
            Common::SeekableReadStream stream(data);
            SoundAsset asset;
            asset.decode12(&stream);
            require(asset._data.empty());
            ++count;
        }
        std::printf("PASS %u sampled-sound contracts\n", count);
    } catch (const std::exception &error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
'''
    (out / 'probe.cpp').write_text(support + function + cases, encoding='utf-8')
    (out / 'CMakeLists.txt').write_text(
        'cmake_minimum_required(VERSION 3.16)\n'
        'project(macventure_sampled_sound LANGUAGES CXX)\n'
        'add_executable(probe probe.cpp)\n'
        'target_compile_features(probe PRIVATE cxx_std_11)\n'
        'set_target_properties(probe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin" '
        'RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin")\n', encoding='utf-8')
    cmake = args.cmake.resolve(strict=True)
    configure = [str(cmake), '-S', str(out), '-B', str(out / 'build')]
    if args.generator:
        configure += ['-G', args.generator]
    if args.arch:
        configure += ['-A', args.arch]
    subprocess.run(configure, check=True)
    subprocess.run([str(cmake), '--build', str(out / 'build'), '--config', 'Release'], check=True)
    binary = out / 'build/bin' / ('probe.exe' if sys.platform == 'win32' else 'probe')
    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=10, check=True)
    receipt = {'result': 'PASS', 'contracts': 8, 'source_sha256': hashlib.sha256(source.read_bytes()).hexdigest(),
               'scope': 'Compiled production decoder method with bounded recording dependencies and synthetic inputs',
               'output': result.stdout.strip()}
    (out / 'receipt.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    main()
