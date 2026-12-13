// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "macventure/amiga_menu_sound.h"

class AmigaMenuSoundTestSuite : public CxxTest::TestSuite {
public:
	void testTitlePredicatesAndExactWindows() {
		using namespace MacVenture;
		const AmigaMenuSoundPolicy policies[] = {kDejaVu2MenuSound, kShadowgateMenuSound};
		for (AmigaMenuSoundPolicy policy : policies) {
			AmigaMenuSoundCounter counter;
			TS_ASSERT_EQUALS(counter.counter(), -1);
			for (int action = 0; action < 100; ++action) {
				const int first = policy == kDejaVu2MenuSound ? 15 : 16;
				const int last = policy == kDejaVu2MenuSound ? 34 : 38;
				const int cue = action >= first && action <= last ? action - 15 : -1;
				TS_ASSERT_EQUALS(counter.select(policy, 0, 1), cue);
				TS_ASSERT_EQUALS(counter.counter(), action);
				TS_ASSERT_EQUALS(counter.select(policy, 1, 1), -1);
				TS_ASSERT_EQUALS(counter.counter(), action);
			}
		}
	}

	void testNonMenuResetAndUnrelatedItems() {
		using namespace MacVenture;
		AmigaMenuSoundCounter counter;
		TS_ASSERT_EQUALS(counter.select(kNoAmigaMenuSound, 0, 1), -1);
		TS_ASSERT_EQUALS(counter.select(kDejaVu2MenuSound, 0, 0), -1);
		TS_ASSERT_EQUALS(counter.select(kDejaVu2MenuSound, 0, 2), -1);
		TS_ASSERT_EQUALS(counter.counter(), -1);
		for (int action = 0; action < 100; ++action) {
			counter.nonMenuEvent();
			TS_ASSERT_EQUALS(counter.counter(), 0);
			TS_ASSERT_EQUALS(counter.select(kDejaVu2MenuSound, 0, 1), -1);
			TS_ASSERT_EQUALS(counter.counter(), 1);
		}
	}

	void testShadowgateAcceptsEveryItemInMenuZero() {
		using namespace MacVenture;
		AmigaMenuSoundCounter counter;
		for (int action = 0; action < 40; ++action) {
			const int cue = action >= 16 && action <= 38 ? action - 15 : -1;
			TS_ASSERT_EQUALS(counter.select(kShadowgateMenuSound, 0, action % 3), cue);
			TS_ASSERT_EQUALS(counter.counter(), action);
		}
	}
};
