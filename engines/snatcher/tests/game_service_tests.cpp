/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../game_service.h"
#include "../original_input.h"
#include <cstdlib>
#include <algorithm>
#include <iostream>
using namespace Snatcher;
static unsigned checks = 0;
#define CHECK(c)                                                                 \
	do {                                                                         \
		++checks;                                                                \
		if (!(c)) {                                                              \
			std::cerr << "FAIL game service " << __LINE__ << ": " << #c << "\n"; \
			std::exit(1);                                                        \
		}                                                                        \
	} while (0)
static GameServiceState ready(unsigned counter = 0) {
	GameServiceState s;
	s.availability = kGameStorageReady;
	s.counterKnown = true;
	s.saveCounter = uint8_t(counter);
	for (auto &slot : s.slots)
		slot.known = true;
	return s;
}
static GameSaveRecord record() {
	GameSaveRecord r;
	r.contextKnown = true;
	r.disc.assign(64, 'a');
	r.scenarioStamps.assign(39, 123);
	r.packed.assign(352, 0);
	r.resource = 67;
	r.resumeEntry = 66;
	r.controllerMapping = 5;
	r.sourcePolicy40 = true;
	r.counter = 9;
	r.elapsed.hours = 1;
	r.elapsed.minutes = 33;
	r.elapsed.seconds = 31;
	r.elapsed.frames = 34;
	r.cursorHistory = {66, 7, 102};
	r.bookmark.known = true;
	r.bookmark.presentation = 0;
	r.bookmark.pcm = 11;
	r.bookmark.music = 114;
	r.bookmark.actors[1] = 0x80;
	r.bookmark.actors[2] = 0xc0;
	r.bookmark.actors[3] = 0xbf;
	return r;
}
int main() {
	std::string error;
	uint16_t value = 999;
	GameServiceState unknown;
	CHECK(validateGameServiceState(unknown, error));
	CHECK(!readGameStorageQuery(unknown, kGameStorageStatus, value, error) && value == 999);
	CHECK(!readGameStorageQuery(unknown, kGameLastWriteResult, value, error) && value == 999);
	CHECK(!readGameStorageQuery(unknown, kGameSlot1, value, error) && value == 999);
	GameSaveTransaction t;
	CHECK(!beginGameSaveWrite(unknown, 1, t, error));
	std::vector<uint8_t> bytes;
	CHECK(encodeGameServiceState(unknown, bytes, error));
	GameServiceState decoded = ready();
	CHECK(decodeGameServiceState(bytes, decoded, error) && !decoded.counterKnown && !decoded.resultKnown && decoded.availability == kGameStorageUnknown && !decoded.slots[0].known);
	for (unsigned slot = 1; slot <= 4; ++slot)
		for (unsigned counter : {0u, 8u, 9u, 98u, 99u}) {
			auto s = ready(counter);
			CHECK(beginGameSaveWrite(s, slot, t, error) && s.pending && s.saveCounter == counter);
			CHECK(!encodeGameServiceState(s, bytes, error));
			GameServiceState preview;
			CHECK(previewCommittedGameSave(s, t, preview, error) && preview.saveCounter == std::min(99u, counter + 1) && preview.resultKnown && preview.lastWriteResult == 0 && preview.slots[slot - 1].occupied && !preview.pending);
			CHECK(s.pending && s.saveCounter == counter && !s.resultKnown && !s.slots[slot - 1].occupied);
			CHECK(finishGameSaveWrite(s, t, kGameSaveCommitted, error));
			CHECK(!finishGameSaveWrite(s, t, kGameSaveCommitted, error));
			CHECK(readGameStorageQuery(s, GameStorageQuery(kGameSlot1 + slot - 1), value, error) && value == 1);
			CHECK(encodeGameServiceState(s, bytes, error));
			CHECK(decodeGameServiceState(bytes, decoded, error) && decoded.saveCounter == s.saveCounter && decoded.lastWriteResult == 0 && decoded.slots[slot - 1].occupied);
		}
	for (GameSaveOutcome outcome : {kGameSaveNoCapacity, kGameSaveIOFailure}) {
		auto s = ready(9);
		CHECK(beginGameSaveWrite(s, 2, t, error));
		CHECK(finishGameSaveWrite(s, t, outcome, error) && s.saveCounter == 9 && !s.slots[1].occupied && s.resultKnown && s.lastWriteResult == (outcome == kGameSaveNoCapacity ? 1 : 255));
		CHECK(readGameStorageQuery(s, kGameLastWriteResult, value, error) && value == s.lastWriteResult);
	}
	auto s = ready();
	CHECK(beginGameSaveWrite(s, 1, t, error));
	auto old = t;
	CHECK(abortGameSaveWrite(s, t, error) && !s.pending && !s.resultKnown && !s.saveCounter);
	CHECK(beginGameSaveWrite(s, 1, t, error) && t.serial != old.serial);
	CHECK(!finishGameSaveWrite(s, old, kGameSaveCommitted, error) && s.pending);
	CHECK(finishGameSaveWrite(s, t, kGameSaveIOFailure, error));
	s = ready();
	s.slots[2].occupied = true;
	CHECK(beginGameSaveWrite(s, 3, t, error) && t.existing);
	CHECK(abortGameSaveWrite(s, t, error));
	s = ready();
	s.counterKnown = false;
	CHECK(!beginGameSaveWrite(s, 1, t, error));
	s = ready();
	s.availability = kGameStorageUnavailable;
	CHECK(readGameStorageQuery(s, kGameStorageStatus, value, error) && value == 0);
	CHECK(!beginGameSaveWrite(s, 1, t, error));
	s = ready();
	s.slots[0].known = false;
	CHECK(!beginGameSaveWrite(s, 1, t, error));
	s = ready();
	CHECK(!beginGameSaveWrite(s, 0, t, error) && !beginGameSaveWrite(s, 5, t, error));
	GameSaveResume resume;
	CHECK(resolveGameSaveResume(67, 5386, {66, 777}, resume, error) && resume.entry == 66 && resume.resource == 67);
	CHECK(resolveGameSaveResume(67, 66, {}, resume, error) && resume.entry == 66);
	CHECK(!resolveGameSaveResume(67, 65536, {}, resume, error) && resume.entry == 66);
	GameSaveRecord r = record(), loaded;
	CHECK(validateGameSaveRecord(r, error));
	CHECK(encodeGameSaveRecord(r, bytes, error));
	CHECK(decodeGameSaveRecord(bytes, r.disc, r.scenarioStamps, loaded, error) && loaded.resumeEntry == 66 && loaded.resource == 67 && loaded.counter == 9 && loaded.cursorHistory == r.cursorHistory && loaded.bookmark.actors == r.bookmark.actors && loaded.packed == r.packed && loaded.sourcePolicy40 && !loaded.sourcePolicy80);
	for (unsigned anchor = 0; anchor < 256; ++anchor) {
		StartupSettings input = originalInputSettings(r);
		input.compatibility.anchorX = uint8_t(anchor);
		input.compatibility.anchorY = uint8_t(255 - anchor);
		input.compatibility.deviceFlag = (anchor & 1) != 0;
		GameSaveRecord typed = r;
		captureOriginalInputSettings(input, typed);
		CHECK(encodeGameSaveRecord(typed, bytes, error) && decodeGameSaveRecord(bytes, r.disc, r.scenarioStamps, loaded, error));
		StartupSettings restored = originalInputSettings(loaded);
		CHECK(restored.compatibility.anchorX == anchor && restored.compatibility.anchorY == 255 - anchor && restored.compatibility.deviceFlag == input.compatibility.deviceFlag && restored.controlMapping == 5);
		CHECK(originalInputResumeSupported(restored, error));
		restored.compatibility.deviceFlag = false;
		CHECK(originalInputResumeSupported(restored, error));
		CHECK(!neutralLegacyInputHeader(restored.compatibility));
	}
	StartupSettings neutral;
	CHECK(neutralLegacyInputHeader(neutral.compatibility));
	neutral.compatibility.anchorX = 1;
	CHECK(!neutralLegacyInputHeader(neutral.compatibility));
	neutral.compatibility.anchorX = 0;
	neutral.compatibility.anchorY = 1;
	CHECK(!neutralLegacyInputHeader(neutral.compatibility));
	neutral.compatibility.anchorY = 0;
	neutral.compatibility.deviceFlag = true;
	CHECK(!neutralLegacyInputHeader(neutral.compatibility));
	CHECK(encodeGameSaveRecord(r, bytes, error));
	auto legacyRecord = bytes;
	legacyRecord[3] = '1';
	loaded.counter = 22;
	CHECK(!decodeGameSaveRecord(legacyRecord, r.disc, r.scenarioStamps, loaded, error) && loaded.counter == 22 && error.find("Legacy SGR1") != std::string::npos);
	auto corrupt = bytes;
	corrupt.back() ^= 1;
	loaded.counter = 22;
	CHECK(!decodeGameSaveRecord(corrupt, r.disc, r.scenarioStamps, loaded, error) && loaded.counter == 22);
	CHECK(!decodeGameSaveRecord(bytes, std::string(64, 'b'), r.scenarioStamps, loaded, error) && loaded.counter == 22);
	auto stamps = r.scenarioStamps;
	stamps[0]++;
	CHECK(!decodeGameSaveRecord(bytes, r.disc, stamps, loaded, error));
	r.contextKnown = false;
	CHECK(!encodeGameSaveRecord(r, bytes, error));
	r = record();
	r.bookmark.known = false;
	CHECK(!validateGameSaveRecord(r, error));
	r = record();
	r.controllerMapping = 6;
	CHECK(!validateGameSaveRecord(r, error));
	r = record();
	r.bookmark.actors[0] = 0x7f;
	CHECK(!validateGameSaveRecord(r, error));
	r = record();
	r.elapsed.frames = 60;
	CHECK(!validateGameSaveRecord(r, error));
	r = record();
	r.cursorHistory.push_back(4);
	CHECK(!validateGameSaveRecord(r, error));
	r = record();
	r.packed.pop_back();
	CHECK(!validateGameSaveRecord(r, error));
	r = record();
	r.scenarioStamps.pop_back();
	CHECK(!validateGameSaveRecord(r, error));
	// Deferred-feature saves remain readable; optional history is ignored.
	auto reseal = [](std::vector<uint8_t> &b) {size_t n=b.size()-10;b[4]=uint8_t(n>>8);b[5]=uint8_t(n);uint32_t crc=0xffffffff;for(size_t i=10;i<b.size();++i){crc^=b[i];for(unsigned bit=0;bit<8;++bit)crc=(crc&1)?(crc>>1)^0xedb88320:crc>>1;}crc=~crc;for(unsigned i=0;i<4;++i)b[6+i]=uint8_t(crc>>(24-i*8)); };
	r = record();
	CHECK(encodeGameSaveRecord(r, bytes, error));
	auto attachments = bytes;
	const uint8_t metadata[] = {'S', 'N', 'C', 'E', 0, 1, 0, 0, 0, 1, 0, 1, 0, 0, 0, 3, 1, 2, 3, 0, 2, 0, 1, 0, 0, 0, 4, 'S', 'N', 'T', 'P'};
	attachments.insert(attachments.end(), metadata, metadata + sizeof(metadata));
	reseal(attachments);
	CHECK(decodeGameSaveRecord(attachments, r.disc, r.scenarioStamps, loaded, error) && loaded.packed == r.packed && loaded.thumbnail == std::vector<uint8_t>({1, 2, 3}));
	CHECK(encodeGameSaveRecord(loaded, bytes, error));
	CHECK(std::search(bytes.begin(), bytes.end(), metadata, metadata + 4) == bytes.end());
	auto damaged = attachments;
	damaged[damaged.size() - 5] = 255;
	reseal(damaged);
	CHECK(decodeGameSaveRecord(damaged, r.disc, r.scenarioStamps, loaded, error) && loaded.packed == r.packed && loaded.thumbnail.empty());
	std::cout << "game service contracts passed: " << checks << " checks\n";
}
