# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the SDL civil-clock service with an injected wall-clock sample.

Uses actual chrono/CRT conversion, changes only the child process timezone, and
never changes the host clock. This is a source-function test, not reference timing.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

from test_macventure_amiga_contracts import extract_function


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    source = repo / 'backends/platform/sdl/sdl.cpp'
    function = extract_function(source, 'void OSystem_SDL::getTimeAndDateRounded(')
    harness = r'''
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <cstdio>
using uint32 = unsigned;
struct TimeDate { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday; };
std::chrono::system_clock::time_point sample;
struct OSystem_SDL { void getTimeAndDateRounded(TimeDate &, bool = false) const; };
PRODUCTION_FUNCTION
int main() {
#ifdef _WIN32
    _putenv_s("TZ", "UTC0"); _tzset();
#else
    setenv("TZ", "UTC0", 1); tzset();
#endif
    const int dates[][6] = {
        {2024, 1, 15, 12, 34, 10}, {2024, 1, 15, 12, 34, 59},
        {2024, 1, 15, 12, 59, 59}, {2024, 1, 15, 23, 59, 59},
        {2024, 1, 31, 23, 59, 59}, {2024, 2, 28, 23, 59, 59},
        {2024, 2, 29, 23, 59, 59}, {2023, 12, 31, 23, 59, 59}
    };
    const int fractions[] = {0, 1, 499999, 500000, 999999};
    OSystem_SDL backend;
    for (const auto &date : dates) {
        std::tm civil = {};
        civil.tm_year = date[0] - 1900; civil.tm_mon = date[1] - 1;
        civil.tm_mday = date[2]; civil.tm_hour = date[3];
        civil.tm_min = date[4]; civil.tm_sec = date[5]; civil.tm_isdst = -1;
        const std::time_t base = std::mktime(&civil);
        assert(base != std::time_t(-1));
        for (int fraction : fractions) {
            sample = std::chrono::system_clock::from_time_t(base) + std::chrono::microseconds(fraction);
            const std::time_t expectedTime = base + (fraction >= 500000 ? 1 : 0);
            const std::tm expected = *std::localtime(&expectedTime);
            TimeDate actual; backend.getTimeAndDateRounded(actual);
            assert(actual.tm_sec == expected.tm_sec && actual.tm_min == expected.tm_min);
            assert(actual.tm_hour == expected.tm_hour && actual.tm_mday == expected.tm_mday);
            assert(actual.tm_mon == expected.tm_mon && actual.tm_year == expected.tm_year);
            assert(actual.tm_wday == expected.tm_wday);
        }
    }
    puts("PASS: 40 civil-clock samples, half-second and calendar rollovers; real chrono/CRT");
}
'''.replace('PRODUCTION_FUNCTION', function.replace('std::chrono::system_clock::now()', 'sample'))
    (out / 'probe.cpp').write_text(harness)
    (out / 'CMakeLists.txt').write_text(
        'cmake_minimum_required(VERSION 3.16)\nproject(sdl_civil_clock LANGUAGES CXX)\n'
        'add_executable(probe probe.cpp)\ntarget_compile_features(probe PRIVATE cxx_std_11)\n')
    cmake = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe')
    subprocess.run([str(cmake), '-S', str(out), '-B', str(out / 'build'), '-G', 'Visual Studio 17 2022', '-A', 'x64'], check=True)
    subprocess.run([str(cmake), '--build', str(out / 'build'), '--config', 'Release'], check=True)
    result = subprocess.run([str(out / 'build/Release/probe.exe')], capture_output=True, text=True, check=True)
    (out / 'receipt.json').write_text(json.dumps({
        'result': 'PASS', 'cases': 40, 'stdout': result.stdout,
        'function_sha256': hashlib.sha256(function.encode()).hexdigest(),
        'limits': 'Compiled actual SDL method; only wall-clock acquisition injected. No host clock changes or original timing qualification.'
    }, indent=2) + '\n')
    print(result.stdout)


if __name__ == '__main__':
    main()
