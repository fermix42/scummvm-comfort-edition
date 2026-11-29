// SPDX-License-Identifier: GPL-3.0-or-later
// Register/tick contracts captured from Sierra KQ2 ST 1.0 on a 68000 CPU.
// Synthetic input only; no Sierra code or game music is included.
#include <cxxtest/TestSuite.h>
#include "engines/agi/sound_atari_driver.h"
class AtariSoundTestSuite : public CxxTest::TestSuite {
class Driver : public Agi::AtariSTSoundDriver { void writeRegister(byte, byte) override {} };
public:
void test_tones() {
Driver d;
const byte data[] = {2,129,18,144,167,63,182,203,64,217,0,159,191,223,0};
d.start(data, sizeof(data));
int completion = 0;
for (int tick = 1; tick < 1000 && d._state; ++tick) {
if (d.tick(true)) completion = tick;
}
TS_ASSERT_EQUALS(completion, 4);
TS_ASSERT_EQUALS(d._ticks, 5);
TS_ASSERT_EQUALS(d._writes, 17);
TS_ASSERT_EQUALS(d._hash, 401434088U);
}
void test_tones_muted() {
Driver d;
const byte data[] = {2,129,18,144,167,63,182,203,64,217,0,159,191,223,0};
d.start(data, sizeof(data));
int completion = 0;
for (int tick = 1; tick < 1000 && d._state; ++tick) {
if (d.tick(false)) completion = tick;
}
TS_ASSERT_EQUALS(completion, 4);
TS_ASSERT_EQUALS(d._ticks, 5);
TS_ASSERT_EQUALS(d._writes, 3);
TS_ASSERT_EQUALS(d._hash, 2941133414U);
}
void test_noise() {
Driver d;
const byte data[] = {1,224,240,0,225,243,0,226,248,0,227,255,0,228,0,231,0};
d.start(data, sizeof(data));
int completion = 0;
for (int tick = 1; tick < 1000 && d._state; ++tick) {
if (d.tick(true)) completion = tick;
}
TS_ASSERT_EQUALS(completion, 7);
TS_ASSERT_EQUALS(d._ticks, 8);
TS_ASSERT_EQUALS(d._writes, 25);
TS_ASSERT_EQUALS(d._hash, 4239356050U);
}
void test_noise_muted() {
Driver d;
const byte data[] = {1,224,240,0,225,243,0,226,248,0,227,255,0,228,0,231,0};
d.start(data, sizeof(data));
int completion = 0;
for (int tick = 1; tick < 1000 && d._state; ++tick) {
if (d.tick(false)) completion = tick;
}
TS_ASSERT_EQUALS(completion, 7);
TS_ASSERT_EQUALS(d._ticks, 8);
TS_ASSERT_EQUALS(d._writes, 3);
TS_ASSERT_EQUALS(d._hash, 2941133414U);
}
void test_zero_delay() {
Driver d;
const byte data[] = {0,128,1,144,0,0,159,0};
d.start(data, sizeof(data));
int completion = 0;
for (int tick = 1; tick < 1000 && d._state; ++tick) {
if (d.tick(true)) completion = tick;
}
TS_ASSERT_EQUALS(completion, 4);
TS_ASSERT_EQUALS(d._ticks, 5);
TS_ASSERT_EQUALS(d._writes, 9);
TS_ASSERT_EQUALS(d._hash, 1141549588U);
}
void test_zero_delay_muted() {
Driver d;
const byte data[] = {0,128,1,144,0,0,159,0};
d.start(data, sizeof(data));
int completion = 0;
for (int tick = 1; tick < 1000 && d._state; ++tick) {
if (d.tick(false)) completion = tick;
}
TS_ASSERT_EQUALS(completion, 4);
TS_ASSERT_EQUALS(d._ticks, 5);
TS_ASSERT_EQUALS(d._writes, 3);
TS_ASSERT_EQUALS(d._hash, 2941133414U);
}
void test_signed_delay() {
Driver d;
const byte data[] = {255,128,127,144,0,159,0};
d.start(data, sizeof(data));
int completion = 0;
for (int tick = 1; tick < 1000 && d._state; ++tick) {
if (d.tick(true)) completion = tick;
}
TS_ASSERT_EQUALS(completion, 3);
TS_ASSERT_EQUALS(d._ticks, 4);
TS_ASSERT_EQUALS(d._writes, 9);
TS_ASSERT_EQUALS(d._hash, 555880572U);
}
void test_signed_delay_muted() {
Driver d;
const byte data[] = {255,128,127,144,0,159,0};
d.start(data, sizeof(data));
int completion = 0;
for (int tick = 1; tick < 1000 && d._state; ++tick) {
if (d.tick(false)) completion = tick;
}
TS_ASSERT_EQUALS(completion, 3);
TS_ASSERT_EQUALS(d._ticks, 4);
TS_ASSERT_EQUALS(d._writes, 3);
TS_ASSERT_EQUALS(d._hash, 2941133414U);
}
void test_empty() {
Driver d;
const byte data[] = {1};
d.start(data, sizeof(data));
int completion = 0;
for (int tick = 1; tick < 1000 && d._state; ++tick) {
if (d.tick(true)) completion = tick;
}
TS_ASSERT_EQUALS(completion, 1);
TS_ASSERT_EQUALS(d._ticks, 2);
TS_ASSERT_EQUALS(d._writes, 3);
TS_ASSERT_EQUALS(d._hash, 2941133414U);
}
void test_empty_muted() {
Driver d;
const byte data[] = {1};
d.start(data, sizeof(data));
int completion = 0;
for (int tick = 1; tick < 1000 && d._state; ++tick) {
if (d.tick(false)) completion = tick;
}
TS_ASSERT_EQUALS(completion, 1);
TS_ASSERT_EQUALS(d._ticks, 2);
TS_ASSERT_EQUALS(d._writes, 3);
TS_ASSERT_EQUALS(d._hash, 2941133414U);
}
void test_allCommandBytes() {
Driver d;
Common::Array<byte> data;
data.push_back(3);
for (int value = 1; value <= 255; ++value) {
 data.push_back(value);
 if (value % 7 == 0) data.push_back(0);
}
data.push_back(0);
d.start(&data[0], data.size());
int completion = 0;
for (int tick = 1; tick < 1000 && d._state; ++tick)
 if (d.tick(true)) completion = tick;
TS_ASSERT_EQUALS(completion, 110);
TS_ASSERT_EQUALS(d._ticks, 111);
TS_ASSERT_EQUALS(d._writes, 136);
TS_ASSERT_EQUALS(d._hash, 3922551837U);
 }
void test_stopDefersSilence() {
 Driver d;
 const byte data[] = {3, 0x81, 0x10, 0x90, 0, 0x9f, 0};
 d.start(data, sizeof(data));
 TS_ASSERT(!d.tick(true));
 const uint32 writes = d._writes;
 d.requestStop();
 TS_ASSERT_EQUALS(d._writes, writes);
 TS_ASSERT(!d.tick(true));
 TS_ASSERT_EQUALS(d._writes, writes + 3);
 TS_ASSERT_EQUALS(d._state, 0);
 TS_ASSERT_EQUALS(d._regs[8], 0);
 TS_ASSERT_EQUALS(d._regs[9], 0);
 TS_ASSERT_EQUALS(d._regs[10], 0);
}
};
