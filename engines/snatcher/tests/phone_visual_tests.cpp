/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../phone_visual.h"
#include <cstdlib>
#include <iostream>
using namespace Snatcher;
static unsigned checks = 0;
#define CHECK(c)                                                               \
	do {                                                                       \
		++checks;                                                              \
		if (!(c)) {                                                            \
			std::cerr << "FAIL phone view " << __LINE__ << ": " << #c << "\n"; \
			std::exit(1);                                                      \
		}                                                                      \
	} while (0)
static bool step(PhoneVisualState &s, PhoneFramePublication &f, std::string &e) { return beginPhonePublication(s, f, e) && tickPhoneVisual(s, e); }
int main() {
	std::string error;
	PhoneVisualState s;
	PhoneFramePublication f;
	std::vector<PhoneVisualBand> bands;
	CHECK(requestPhoneVisual(s, 0x17, error) == kPhoneVisualAccepted);
	CHECK(step(s, f, error) && s.baseOffset == 48 && s.basePhase == 1 && s.tag == 0 && phoneVisualBusy(s));
	CHECK(phoneVisualBands(f, s, 224, bands, error) && bands.empty());
	for (int value = 56; value <= 96; value += 8) {
		CHECK(step(s, f, error) && s.baseOffset == value);
		CHECK(s.publishedPlaneBY == (value == 56 ? 0 : value - 8));
	}
	CHECK(!phoneVisualBusy(s) && s.basePhase == 2 && s.tag == 0x11);
	CHECK(phoneVisualBands(f, s, 224, bands, error) && bands.size() == 3 && bands[0].begin == 0 && bands[0].end == 80 && bands[0].planeAY == 0 && bands[0].planeBY == 88 && bands[1].begin == 80 && bands[1].end == 144 && bands[1].planeBY == -96 && bands[2].begin == 144 && bands[2].end == 224 && bands[2].planeBY == 88);
	CHECK(step(s, f, error) && f.upperBY == 96 && s.publishedPlaneBY == 96);
	CHECK(requestPhoneVisual(s, 0xf, error) == kPhoneVisualAccepted && s.temporaryDialogue && s.mode == 0x17 && s.baseOffset == 96);
	CHECK(beginPhonePublication(s, f, error));
	CHECK(requestPhoneVisual(s, 0xfe, error) == kPhoneVisualStartOrdinaryDialogue && !s.mode && !s.tag && !s.temporaryDialogue && s.publishedPlaneBY == 0);
	CHECK(phoneVisualBands(f, s, 224, bands, error) && bands.size() == 3 && bands[0].planeBY == 96 && bands[1].planeBY == 0 && bands[2].planeBY == 0);
	const unsigned modes[] = {0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d};
	for (unsigned mode : modes) {
		s = PhoneVisualState();
		f = PhoneFramePublication();
		CHECK(requestPhoneVisual(s, mode, error) == kPhoneVisualAccepted);
		CHECK(step(s, f, error));
		CHECK(s.tag == mode - 6);
		int initial = mode == 0x18 || mode == 0x1b ? -64 : 96;
		CHECK(s.offset == initial && s.publishedPlaneBY == 0);
		CHECK(phoneVisualBands(f, s, 224, bands, error) && bands.empty());
		if (mode == 0x19 || mode == 0x1c || mode == 0x1b) {
			CHECK(!phoneVisualBusy(s));
			CHECK(requestPhoneVisual(s, mode, error) == kPhoneVisualAccepted && s.phase == 1);
			CHECK(step(s, f, error) && s.offset == initial && f.upperBY == initial);
			CHECK(phoneVisualBands(f, s, 224, bands, error) && bands.size() == 2 && bands[0].end == (mode >= 0x1c ? 73u : 80u) && bands[1].planeBY == -initial);
			CHECK(step(s, f, error) && s.mode == mode && s.offset == initial);
			CHECK(beginPhonePublication(s, f, error));
			CHECK(requestPhoneVisual(s, 0xfe, error) == kPhoneVisualAccepted && !s.mode && s.publishedPlaneBY == initial);
			CHECK(phoneVisualBands(f, s, 224, bands, error) && bands[0].planeBY == initial && bands[1].planeBY == 0);
		} else if (mode == 0x18) {
			for (int value = -56; value <= 0; value += 8) {
				CHECK(step(s, f, error) && s.offset == value);
				CHECK(f.upperBY == value - 8 && s.publishedPlaneBY == value - 8);
				CHECK(phoneVisualBands(f, s, 224, bands, error) && bands.size() == 2 && bands[0].planeBY == value - 8 && bands[1].planeBY == -value);
			}
			CHECK(s.phase == 2 && s.mode == mode);
			CHECK(step(s, f, error) && !s.mode && s.publishedPlaneBY == 0 && f.upperBY == 0);
		} else {
			for (int value = 88; value >= 48; value -= 8) {
				CHECK(step(s, f, error) && s.offset == value && s.phase == 1);
				CHECK(f.upperBY == value + 8 && s.publishedPlaneBY == value + 8);
				CHECK(phoneVisualBands(f, s, 224, bands, error) && bands.size() == 2 && bands[0].planeBY == value + 8 && bands[1].planeBY == -value);
			}
			CHECK(step(s, f, error) && s.offset == 48 && s.phase == 2 && f.upperBY == 48);
			CHECK(step(s, f, error) && !s.mode && s.publishedPlaneBY == 0 && !s.temporaryDialogue && f.upperBY == 48);
			CHECK(phoneVisualBands(f, s, 224, bands, error) && bands.size() == 2 && bands[0].planeBY == 48 && bands[1].planeBY == 0);
		}
		CHECK(beginPhonePublication(s, f, error) && f.program == PhoneFramePublication::kDelegate);
		CHECK(phoneVisualBands(f, s, 224, bands, error) && bands.empty());
	}
	s = PhoneVisualState();
	CHECK(requestPhoneVisual(s, 0x19, error) == kPhoneVisualAccepted && step(s, f, error) && step(s, f, error));
	CHECK(beginPhonePublication(s, f, error));
	CHECK(requestPhoneVisual(s, 0x17, error) == kPhoneVisualAccepted && s.tag == 0x13 && s.publishedPlaneBY == 96);
	CHECK(tickPhoneVisual(s, error) && s.tag == 0x13 && s.baseOffset == 48 && s.publishedPlaneBY == 96);
	CHECK(step(s, f, error) && s.tag == 0x11 && s.baseOffset == 56 && s.publishedPlaneBY == 0);
	CHECK(step(s, f, error) && s.baseOffset == 64 && s.publishedPlaneBY == 56);
	CHECK(requestPhoneVisual(s, 0xfe, error) == kPhoneVisualAccepted && !s.mode && s.publishedPlaneBY == 0);
	// A replacement after physical publication reads the new computed fields,
	// while the already scheduled program and top remain from the prior owner.
	s = PhoneVisualState();
	CHECK(requestPhoneVisual(s, 0x17, error) == kPhoneVisualAccepted);
	for (unsigned i = 0; i < 8; ++i)
		CHECK(step(s, f, error));
	CHECK(beginPhonePublication(s, f, error) && requestPhoneVisual(s, 0x19, error) == kPhoneVisualAccepted && tickPhoneVisual(s, error));
	CHECK(phoneVisualBands(f, s, 224, bands, error) && bands.size() == 3 && bands[0].planeBY == 96 && bands[1].planeBY == 0 && bands[2].planeBY == 96);
	CHECK(step(s, f, error) && phoneVisualBands(f, s, 224, bands, error) && bands.size() == 2 && bands[1].planeBY == -96);
	s.phase = 3;
	CHECK(!tickPhoneVisual(s, error));
	CHECK(requestPhoneVisual(s, 0x17, error) == kPhoneVisualInvalid);
	s = PhoneVisualState();
	CHECK(requestPhoneVisual(s, 0xf, error) == kPhoneVisualDelegate);
	CHECK(requestPhoneVisual(s, 0xfe, error) == kPhoneVisualDelegate);
	CHECK(requestPhoneVisual(s, 0x16, error) == kPhoneVisualDelegate);
	CHECK(requestPhoneVisual(s, 256, error) == kPhoneVisualInvalid);
	CHECK(!phoneVisualBands(f, s, 0, bands, error));
	s.offset = 5;
	CHECK(!validatePhoneVisualState(s, error));
	s = PhoneVisualState();
	s.publishedPlaneBY = 95;
	CHECK(!validatePhoneVisualState(s, error));
	s = PhoneVisualState();
	s.baseOffset = 8;
	CHECK(!validatePhoneVisualState(s, error));
	s = PhoneVisualState();
	s.mode = 0x19;
	s.phase = 1;
	s.tag = 0x13;
	s.offset = 96;
	s.publishedPlaneBY = 88;
	CHECK(validatePhoneVisualState(s, error));
	s.offset = 88;
	CHECK(!validatePhoneVisualState(s, error));
	s = PhoneVisualState();
	s.mode = 0x17;
	s.basePhase = 2;
	s.baseOffset = 96;
	s.publishedPlaneBY = 88;
	s.tag = 0x11;
	CHECK(validatePhoneVisualState(s, error));
	s.phase = 1;
	CHECK(!validatePhoneVisualState(s, error));
	s.phase = 0;
	CHECK(beginPhonePublication(s, f, error) && phoneVisualBands(f, s, 50, bands, error) && bands.size() == 1 && bands[0].end == 50);
	f = PhoneFramePublication();
	CHECK(validatePhoneFramePublication(f, error));
	f.tag = 0x17;
	CHECK(!validatePhoneFramePublication(f, error));
	f.known = true;
	f.program = PhoneFramePublication::kSplit73;
	f.upperBY = 96;
	CHECK(validatePhoneFramePublication(f, error));
	f.program = PhoneFramePublication::kSplit80;
	CHECK(!validatePhoneFramePublication(f, error));
	f.program = PhoneFramePublication::kSplit73;
	f.upperBY = 95;
	CHECK(!validatePhoneFramePublication(f, error));
	std::cout << "phone visual contracts passed: " << checks << " checks\n";
}
