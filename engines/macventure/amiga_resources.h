// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_RESOURCES_H
#define MACVENTURE_AMIGA_RESOURCES_H

#include "common/array.h"
#include "common/path.h"
#include "common/rect.h"
#include "common/str.h"
#include "common/stream.h"

namespace MacVenture {
class GlobalSettings;

/** Resource-only Amiga configuration. Never loads or executes the interpreter. */
class AmigaResources {
public:
	bool load();
	/** Parse bounded original whitespace-delimited configuration data. */
	bool load(Common::SeekableReadStream &stream);
	void apply(GlobalSettings &settings) const;
	Common::Path path(uint index) const;
	const Common::Array<byte> &palette() const { return _palette; }
	const Common::Array<Common::Rect> &windows() const { return _windows; }
	const Common::String &title() const { return _title; }
	const Common::String &failure() const { return _failure; }

private:
	bool fail(const char *message);
	Common::String _title, _failure;
	Common::Array<Common::Path> _paths;
	Common::Array<byte> _palette;
	Common::Array<uint16> _counts, _indices, _masks, _shifts, _arguments, _commands;
	Common::Array<Common::Rect> _windows;
};
} // namespace MacVenture

#endif
