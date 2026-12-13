/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_MENU_RESOURCES_H
#define MACVENTURE_MENU_RESOURCES_H

#include "common/array.h"
#include "common/endian.h"
#include "common/str.h"
#include "common/ustr.h"

namespace MacVenture {

struct MenuResourceEntry {
	Common::U32String title;
	byte icon;
	byte shortcut;
	byte mark;
	byte style;
};

struct MenuResource {
	uint16 id;
	uint32 enabledMask;
	Common::U32String title;
	Common::Array<MenuResourceEntry> entries;
};

inline bool readMenuResourceString(const Common::Array<byte> &data, uint &offset, Common::U32String &text) {
	if (offset >= data.size())
		return false;
	const uint length = data[offset++];
	if (length > data.size() - offset)
		return false;
	text = Common::U32String(reinterpret_cast<const char *>(data.data() + offset), length, Common::kMacRoman);
	offset += length;
	return true;
}

/** Decode a bounded MENU resource, preserving the previous output on failure. */
inline bool decodeMenuResource(const Common::Array<byte> &data, MenuResource &output) {
	if (data.size() < 16 || data.size() > 65536)
		return false;
	MenuResource decoded;
	decoded.id = READ_BE_UINT16(data.data());
	decoded.enabledMask = READ_BE_UINT32(data.data() + 10);
	uint offset = 14;
	if (!readMenuResourceString(data, offset, decoded.title) || decoded.title.empty())
		return false;
	for (;;) {
		MenuResourceEntry entry;
		if (!readMenuResourceString(data, offset, entry.title))
			return false;
		if (entry.title.empty()) {
			output = decoded;
			return true;
		}
		if (decoded.entries.size() >= 64 || data.size() - offset < 4)
			return false;
		entry.icon = data[offset++];
		entry.shortcut = data[offset++];
		entry.mark = data[offset++];
		entry.style = data[offset++];
		decoded.entries.push_back(entry);
	}
}

} // namespace MacVenture

#endif
