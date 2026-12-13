// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_CALENDAR_H
#define MACVENTURE_AMIGA_CALENDAR_H

#include "common/system.h"
#include "common/util.h"

namespace MacVenture {
/** Convert rounded local civil time within the unsigned Amiga epoch domain. */
inline TimeDate amigaCalendarWords(const TimeDate &civil, bool strictMonthEnd) {
	TimeDate result = civil;
	const int64 seconds = Common::DateTime::dateTimeToInt64(civil) - 252460800;
	// Out-of-domain host dates retain safe civil fields, without epoch wrapping.
	if (seconds < 0 || seconds > 0xffffffff)
		return result;
	uint32 days = uint32(seconds / 86400);
	result.tm_wday = days % 7;
	result.tm_year = 78 + (days / 1461) * 4;
	days %= 1461;
	for (;;) {
		const uint length = result.tm_year % 4 == 0 ? 366 : 365;
		if (days < length)
			break;
		days -= length;
		++result.tm_year;
	}
	result.tm_mday = days + 1;
	result.tm_mon = 0;
	static const uint lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	while (result.tm_mon < 12) {
		const uint length = lengths[result.tm_mon] + (result.tm_mon == 1 && result.tm_year % 4 == 0 ? 1 : 0);
		if (strictMonthEnd ? uint(result.tm_mday) < length : uint(result.tm_mday) <= length)
			break;
		result.tm_mday -= length;
		++result.tm_mon;
	}
	return result;
}
} // namespace MacVenture
#endif
