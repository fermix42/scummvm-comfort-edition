// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "engines/macventure/amiga_calendar.h"

class MacVentureAmigaCalendarTestSuite : public CxxTest::TestSuite {
	TimeDate date(int year, int month, int day) {
		TimeDate value = {};
		value.tm_year = year - 1900;
		value.tm_mon = month - 1;
		value.tm_mday = day;
		value.tm_hour = 12;
		return value;
	}

public:
	void testVersionSpecificFinalDayAndRawFieldBases() {
		const TimeDate days[] = {date(2023, 1, 31), date(2023, 2, 28), date(2024, 2, 29), date(2023, 12, 31)};
		for (const auto &input : days) {
			const TimeDate later = MacVenture::amigaCalendarWords(input, false);
			TS_ASSERT_EQUALS(later.tm_year, input.tm_year);
			TS_ASSERT_EQUALS(later.tm_mon, input.tm_mon);
			TS_ASSERT_EQUALS(later.tm_mday, input.tm_mday);
			const TimeDate earlier = MacVenture::amigaCalendarWords(input, true);
			TS_ASSERT_EQUALS(earlier.tm_year, input.tm_year);
			TS_ASSERT_EQUALS(earlier.tm_mon, input.tm_mon + 1);
			TS_ASSERT_EQUALS(earlier.tm_mday, 0);
		}
	}
	void testEpochWeekdaysLeapCycleAndSafeOutsideDomain() {
		TimeDate input = date(1978, 1, 1);
		TS_ASSERT_EQUALS(MacVenture::amigaCalendarWords(input, false).tm_wday, 0);
		input = date(2024, 1, 1);
		TS_ASSERT_EQUALS(MacVenture::amigaCalendarWords(input, false).tm_wday, 1);
		input = date(2100, 3, 1);
		const TimeDate legacyLeap = MacVenture::amigaCalendarWords(input, false);
		TS_ASSERT_EQUALS(legacyLeap.tm_year, 200);
		TS_ASSERT_EQUALS(legacyLeap.tm_mon, 1);
		TS_ASSERT_EQUALS(legacyLeap.tm_mday, 29);
		input = date(1977, 12, 31);
		const TimeDate safe = MacVenture::amigaCalendarWords(input, true);
		TS_ASSERT_EQUALS(safe.tm_year, input.tm_year);
		TS_ASSERT_EQUALS(safe.tm_mon, input.tm_mon);
		TS_ASSERT_EQUALS(safe.tm_mday, input.tm_mday);
	}
};
