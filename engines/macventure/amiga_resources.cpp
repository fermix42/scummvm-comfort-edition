// SPDX-License-Identifier: GPL-3.0-or-later
#include "macventure/amiga_resources.h"

#include "common/file.h"
#include "common/tokenizer.h"
#include "macventure/macventure.h"

namespace MacVenture {

static bool readAmigaNumber(const Common::Array<Common::String> &tokens, uint &cursor, uint base, uint16 &result) {
	if (cursor >= tokens.size())
		return false;
	const Common::String &token = tokens[cursor++];
	if (token.empty())
		return false;
	uint32 value = 0;
	for (uint i = 0; i < token.size(); ++i) {
		const char c = token[i];
		const uint digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
														: c >= 'A' && c <= 'F'   ? c - 'A' + 10
																				 : 16;
		if (digit >= base || value > (65535 - digit) / base)
			return false;
		value = value * base + digit;
	}
	result = value;
	return true;
}

bool AmigaResources::fail(const char *message) {
	_failure = message;
	return false;
}

bool AmigaResources::load() {
	Common::File file;
	if (!file.open("resources"))
		return fail("Missing Amiga resources configuration");
	return load(file);
}

bool AmigaResources::load(Common::SeekableReadStream &stream) {
	if (stream.size() < 1 || stream.size() > 16384)
		return fail("Empty or oversized Amiga resources configuration");
	Common::String text;
	while (!stream.eos() && !stream.err()) {
		text += stream.readLine();
		text += ' ';
	}
	if (stream.err())
		return fail("Unable to read Amiga resources configuration");
	Common::Array<Common::String> tokens;
	Common::StringTokenizer tokenizer(text);
	while (!tokenizer.empty())
		tokens.push_back(tokenizer.nextToken());
	if (tokens.empty())
		return fail("Truncated Amiga resources configuration");
	uint cursor = 0;
	_title = tokens[cursor++];
	const bool later = _title == "DejaVuII" || _title == "Shadowgate" || _title == "Uninvited";
	if (!later && _title != "DejaVu")
		return fail("Unsupported Amiga resources title");
	uint16 value = 0;
	if (later && (!readAmigaNumber(tokens, cursor, 10, value) || !value))
		return fail("Invalid Amiga save buffer size");
	_palette.clear();
	for (uint component = 0; component < 48; ++component) {
		if (!readAmigaNumber(tokens, cursor, 10, value) || value > 15)
			return fail("Invalid Amiga color component");
		_palette.push_back(value * 17);
	}
	_paths.clear();
	for (uint i = 0; i < 12; ++i) {
		if (cursor >= tokens.size())
			return fail("Truncated Amiga resource path list");
		Common::String filename = tokens[cursor++];
		const uint colon = filename.find(':');
		if (colon == Common::String::npos)
			return fail("Missing Amiga resource volume name");
		filename = filename.substr(colon + 1);
		// Resolve only beneath the selected game directory, never Amiga devices.
		if (filename.empty() || filename.contains(':') || filename.contains('\\') || filename.contains("..") || filename.hasPrefix("/"))
			return fail("Unsafe Amiga resource path");
		_paths.push_back(Common::Path(filename, '/'));
	}
	_counts.clear();
	for (uint i = 0; i < 6; ++i) {
		if (!readAmigaNumber(tokens, cursor, 10, value))
			return fail("Invalid Amiga world dimensions");
		_counts.push_back(value);
	}
	if (_counts[0] < 2 || _counts[0] > 2048 || _counts[1] > 1024 || _counts[2] != 12 || _counts[3] < 27 || _counts[3] > 64 || !_counts[4] || _counts[4] > 128)
		return fail("Unsupported Amiga world dimensions");
	Common::Array<uint16> *tables[] = {&_indices, &_masks, &_shifts, &_arguments, &_commands};
	for (uint table = 0; table < ARRAYSIZE(tables); ++table) {
		tables[table]->clear();
		const uint expected = table < 3 ? _counts[3] : _counts[2];
		for (uint i = 0; i < expected; ++i) {
			if (!readAmigaNumber(tokens, cursor, table < 3 ? 16 : 10, value))
				return fail("Truncated Amiga attribute or command table");
			tables[table]->push_back(value);
		}
	}
	for (uint i = 0; i < _indices.size(); ++i) {
		if (_indices[i] > 255 || _shifts[i] >= 16 || (!(_indices[i] & 0x80) && _indices[i] >= _counts[4]))
			return fail("Invalid Amiga attribute mapping");
	}
	for (uint i = 0; i < _arguments.size(); ++i) {
		if (_arguments[i] > 2 || _commands[i] > 1)
			return fail("Invalid Amiga command mapping");
	}
	_windows.clear();
	if (tokens.size() - cursor >= 24) {
		for (uint i = 0; i < 6; ++i) {
			uint16 bounds[4];
			for (uint j = 0; j < 4; ++j) {
				if (!readAmigaNumber(tokens, cursor, 10, bounds[j]))
					return fail("Truncated Amiga window layout");
			}
			if (bounds[2] < 16 || bounds[3] < 16 || uint32(bounds[0]) + bounds[2] > 320 || uint32(bounds[1]) + bounds[3] > 200)
				return fail("Invalid Amiga window bounds");
			_windows.push_back(Common::Rect(bounds[0], bounds[1], bounds[0] + bounds[2], bounds[1] + bounds[3]));
		}
	}
	// The final Deja Vu II scalar belongs to the original memory configuration.
	if (_title == "DejaVuII" && cursor + 1 == tokens.size()) {
		const Common::String &threshold = tokens[cursor++];
		if (threshold.empty() || threshold.size() > 8)
			return fail("Invalid Amiga memory threshold");
		for (uint i = 0; i < threshold.size(); ++i) {
			const char c = threshold[i];
			if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
				return fail("Invalid Amiga memory threshold");
		}
	}
	if ((_title == "DejaVuII" || _title == "Shadowgate") && _windows.size() != 6)
		return fail("Truncated Amiga window layout");
	if (cursor != tokens.size())
		return fail("Invalid trailing Amiga configuration data");
	for (uint i = 0; i < _windows.size(); ++i) {
		const int minimumWidth = i == 0 ? 47 : i == 1 ? 120
										   : i == 2   ? 30
													  : 32;
		const int minimumHeight = i == 1 ? 38 : 24;
		if (_windows[i].width() < minimumWidth || _windows[i].height() < minimumHeight)
			return fail("Amiga window too small for its controls");
	}
	_failure.clear();
	return true;
}

void AmigaResources::apply(GlobalSettings &settings) const {
	settings._numObjects = _counts[0];
	settings._numGlobals = _counts[1];
	settings._numCommands = _counts[2];
	settings._numAttributes = _counts[3];
	settings._numGroups = _counts[4];
	settings._invTop = 43;
	settings._invLeft = 176;
	settings._invHeight = 90;
	settings._invWidth = 88;
	settings._invOffsetY = 8;
	settings._invOffsetX = 8;
	settings._defaultFont = 0;
	settings._defaultSize = 8;
	settings._attrIndices.clear();
	settings._attrMasks = _masks;
	settings._attrShifts.clear();
	settings._cmdArgCnts.clear();
	settings._commands.clear();
	for (uint16 value : _indices)
		settings._attrIndices.push_back(value);
	for (uint16 value : _shifts)
		settings._attrShifts.push_back(value);
	for (uint16 value : _arguments)
		settings._cmdArgCnts.push_back(value);
	for (uint16 value : _commands)
		settings._commands.push_back(value);
}

Common::Path AmigaResources::path(uint index) const {
	return index < _paths.size() ? _paths[index] : Common::Path();
}

} // namespace MacVenture
