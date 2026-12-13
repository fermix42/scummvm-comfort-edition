// SPDX-License-Identifier: GPL-3.0-or-later
#include "macventure/amiga_original.h"

#include "common/archive.h"
#include "common/endian.h"
#include "common/fs.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "common/ptr.h"

namespace MacVenture {
namespace {

struct OriginalProfile {
	const char *game;
	uint32 size;
	const char *md5;
	uint32 busy;
	uint32 commands[8];
	uint32 menu[20];
	uint32 gadget;
	uint16 diplomaFlags;
	uint32 textTable;
	uint32 audioTables;
	uint32 musicPeriods, musicBank;
};

// File offsets are version-bound to complete original interpreter identities.
static const OriginalProfile kProfiles[] = {
	{"deja_vu", 63296, "1a46ef34af1a4ece56d60976ef6fd1e9", 60376, {56882, 56958, 57034, 57110, 57208, 57280, 57352, 57450}, {37476, 37462, 37454, 37430, 527, 37414, 37400, 0, 37376, 37364, 37354, 37346, 37330, 37320, 37308, 37298, 37286, 4294967295, 4294967295, 4294967295}, 55976, 1, 0, 0, 0, 0},
	{"deja_vu2", 66916, "86cbeb553804f5ec099176adfee5751d", 64314, {61416, 61492, 61568, 61644, 61742, 61814, 61886, 61984}, {40978, 40964, 40950, 0, 40922, 40896, 40868, 40838, 40812, 40786, 40756, 40730, 4294967295, 4294967295, 4294967295, 4294967295, 4294967295, 4294967295, 4294967295, 4294967295}, 60378, 1, 31384, 59946, 64684, 64872},
	{"shadowgate", 68312, "ddae01547eb90ac3f30f5269e7281d52", 65758, {62264, 62340, 62416, 62492, 62590, 62662, 62734, 62832}, {40618, 40604, 40596, 40572, 5286, 40556, 0, 40544, 40532, 40516, 40504, 40494, 40484, 40472, 40460, 40450, 40440, 40428, 4294967295, 4294967295}, 61366, 2, 0, 60870, 65982, 66184},
	{"uninvited", 67676, "dd0f2c686c5d9ec2767c9a52bbd8b995", 65238, {61744, 61820, 61896, 61972, 62070, 62142, 62214, 62312}, {39634, 39620, 39612, 39588, 6106, 39572, 0, 39560, 39548, 39538, 39522, 39510, 39500, 39490, 39478, 39466, 39456, 39446, 4294967295, 4294967295}, 60846, 0, 0, 60302, 0, 0},
};

struct OriginalMember {
	Common::Path name;
	Common::Array<byte> data;
};

class OriginalArchive : public Common::Archive {
public:
	Common::Array<OriginalMember> members;

	bool hasFile(const Common::Path &path) const override {
		return find(path) != nullptr;
	}
	int listMembers(Common::ArchiveMemberList &list) const override {
		for (const auto &member : members)
			list.push_back(Common::ArchiveMemberPtr(new Common::GenericArchiveMember(member.name, *this)));
		return members.size();
	}
	const Common::ArchiveMemberPtr getMember(const Common::Path &path) const override {
		return hasFile(path) ? Common::ArchiveMemberPtr(new Common::GenericArchiveMember(path, *this)) : Common::ArchiveMemberPtr();
	}
	Common::SeekableReadStream *createReadStreamForMember(const Common::Path &path) const override {
		const OriginalMember *member = find(path);
		if (!member)
			return nullptr;
		byte *copy = static_cast<byte *>(malloc(member->data.size()));
		memcpy(copy, member->data.data(), member->data.size());
		return new Common::MemoryReadStream(copy, member->data.size(), DisposeAfterUse::YES);
	}
	void add(const char *name, Common::MemoryWriteStreamDynamic &stream) {
		OriginalMember member;
		member.name = Common::Path(name);
		member.data.resize(stream.size());
		memcpy(member.data.data(), stream.getData(), stream.size());
		members.push_back(member);
	}

private:
	const OriginalMember *find(const Common::Path &path) const {
		for (const auto &member : members) {
			if (member.name.equalsIgnoreCase(path))
				return &member;
		}
		return nullptr;
	}
};

static void writePointerHeader(Common::WriteStream &stream, uint16 height, uint16 x, uint16 y) {
	stream.writeUint32BE(MKTAG('M', 'V', 'C', 'P'));
	stream.writeUint16BE(16);
	stream.writeUint16BE(height);
	stream.writeUint16BE(x);
	stream.writeUint16BE(y);
	const byte palette[] = {0, 0, 0, 238, 17, 17, 0, 0, 0, 255, 204, 170};
	stream.write(palette, sizeof(palette));
}

static bool readOriginal(OriginalArchive &archive, const Common::Array<byte> &raw, const OriginalProfile &profile) {
	Common::MemoryWriteStreamDynamic commands(DisposeAfterUse::YES);
	commands.writeUint32BE(MKTAG('M', 'V', 'C', 'C'));
	for (uint32 offset : profile.commands) {
		if (offset + 20 > raw.size())
			return false;
		const byte *descriptor = raw.data() + offset;
		const uint16 width = READ_BE_UINT16(descriptor + 4);
		const uint16 height = READ_BE_UINT16(descriptor + 6);
		const uint stride = ((width + 15) / 16) * 2;
		if (width < 10 || width > 60 || height < 12 || height > 14 || stride * height > offset)
			return false;
		const byte *bitmap = descriptor - stride * height;
		commands.writeUint16BE(width);
		commands.writeUint16BE(height);
		for (uint y = 0; y < height; ++y) {
			for (uint x = 0; x < width; ++x)
				commands.writeByte(bitmap[y * stride + x / 8] & (0x80 >> (x % 8)) ? 5 : 1);
		}
	}
	archive.add("command-art", commands);

	Common::MemoryWriteStreamDynamic busy(DisposeAfterUse::YES);
	writePointerHeader(busy, 27, 7, 12);
	if (profile.busy + 108 > raw.size())
		return false;
	for (uint y = 0; y < 27; ++y) {
		const byte *row = raw.data() + profile.busy + y * 4;
		const uint16 low = READ_BE_UINT16(row), high = READ_BE_UINT16(row + 2);
		for (uint x = 0; x < 16; ++x)
			busy.writeByte(((low >> (15 - x)) & 1) | (((high >> (15 - x)) & 1) << 1));
	}
	archive.add("cursor-busy", busy);

	Common::MemoryWriteStreamDynamic menu(DisposeAfterUse::YES);
	for (uint32 offset : profile.menu) {
		if (offset == 0xffffffff)
			break;
		if (!offset) {
			menu.write("---", 3);
		} else {
			uint length = 0;
			while (offset + length < raw.size() && raw[offset + length] && length < 256)
				++length;
			if (length == 256 || offset + length >= raw.size())
				return false;
			menu.write(raw.data() + offset, length);
		}
		menu.writeByte('\n');
	}
	archive.add("about-menu", menu);

	if (profile.gadget + 44 > raw.size())
		return false;
	const byte *gadget = raw.data() + profile.gadget;
	const uint16 left = READ_BE_UINT16(gadget + 4), top = READ_BE_UINT16(gadget + 6);
	const uint16 width = READ_BE_UINT16(gadget + 8), height = READ_BE_UINT16(gadget + 10);
	if (left + width > 320 || top + height > 200 || !width || height != 9)
		return false;
	Common::MemoryWriteStreamDynamic diploma(DisposeAfterUse::YES);
	diploma.writeUint16BE(left);
	diploma.writeUint16BE(top);
	diploma.writeUint16BE(left + width);
	diploma.writeUint16BE(top + height);
	diploma.writeUint16BE(34);
	diploma.writeUint16BE(profile.diplomaFlags);
	archive.add("diploma-layout", diploma);
	if (profile.textTable) {
		if (profile.textTable + 318 > raw.size() || READ_BE_UINT32(raw.data() + profile.textTable) != 0x004f0000)
			return false;
		Common::MemoryWriteStreamDynamic table(DisposeAfterUse::YES);
		table.write(raw.data() + profile.textTable, 318);
		archive.add("text-huffman", table);
	}
	if (profile.audioTables) {
		if (profile.audioTables > raw.size() || raw.size() - profile.audioTables < 32)
			return false;
		Common::MemoryWriteStreamDynamic tables(DisposeAfterUse::YES);
		tables.write(raw.data() + profile.audioTables, 32);
		archive.add("audio-tables", tables);
	}
	if (profile.musicPeriods) {
		if (profile.musicPeriods > raw.size() || raw.size() - profile.musicPeriods < 48 ||
			profile.musicBank > raw.size() || raw.size() - profile.musicBank < 4)
			return false;
		Common::MemoryWriteStreamDynamic music(DisposeAfterUse::YES);
		for (uint i = 0; i < 12; ++i) {
			const uint32 period = READ_BE_UINT32(raw.data() + profile.musicPeriods + i * 4);
			if (period < 100 || period > 1000)
				return false;
			music.writeUint16BE(uint16(period));
		}
		const uint32 bank = READ_BE_UINT32(raw.data() + profile.musicBank);
		if (bank > 65535)
			return false;
		music.writeUint16BE(uint16(bank));
		archive.add("music-parameters", music);
	}
	if (!strcmp(profile.game, "deja_vu") || !strcmp(profile.game, "uninvited")) {
		const bool dejaVu = !strcmp(profile.game, "deja_vu");
		const uint32 periodsOffset = dejaVu ? 60608 : 65474;
		const uint32 notesOffset = dejaVu ? 60708 : 48236;
		const uint32 notesSize = dejaVu ? 232 : 1652;
		const uint32 waveOffset = dejaVu ? 60940 : 49888;
		const uint32 waveSize = dejaVu ? 256 : 768;
		if (periodsOffset + 48 > raw.size() || notesOffset + notesSize > raw.size() || waveOffset + waveSize > raw.size())
			return false;
		Common::MemoryWriteStreamDynamic score(DisposeAfterUse::YES);
		for (uint i = 0; i < 12; ++i) {
			const uint32 period = READ_BE_UINT32(raw.data() + periodsOffset + i * 4);
			if (period < 100 || period > 1000)
				return false;
			score.writeUint16BE(uint16(period));
		}
		for (uint i = 0; i < notesSize; ++i) {
			if (raw[notesOffset + i] > 100)
				return false;
		}
		if (READ_BE_UINT32(raw.data() + notesOffset + notesSize - 4))
			return false;
		score.write(raw.data() + waveOffset, waveSize);
		score.write(raw.data() + notesOffset, notesSize);
		archive.add("embedded-score", score);
		if (dejaVu) {
			const uint32 sirenWaveOffset = 60496;
			if (sirenWaveOffset + 2 > raw.size())
				return false;
			Common::MemoryWriteStreamDynamic siren(DisposeAfterUse::YES);
			siren.write(raw.data() + sirenWaveOffset, 2);
			archive.add("siren-wave", siren);
		}
	}
	return true;
}
} // namespace

bool mountAmigaOriginalData(const Common::FSNode &directory, const char *game, Common::String &failure) {
	Common::FSList files;
	if (!directory.getChildren(files, Common::FSNode::kListFilesOnly)) {
		failure = "Cannot read the original Amiga game directory.";
		return false;
	}
	for (const auto &file : files) {
		Common::ScopedPtr<Common::SeekableReadStream> stream(file.createReadStream());
		if (!stream)
			continue;
		for (const auto &profile : kProfiles) {
			if (strcmp(game, profile.game) || stream->size() != profile.size)
				continue;
			stream->seek(0);
			if (Common::computeStreamMD5AsString(*stream) != profile.md5)
				continue;
			Common::Array<byte> raw;
			raw.resize(profile.size);
			stream->seek(0);
			Common::ScopedPtr<OriginalArchive> archive(new OriginalArchive());
			if (stream->read(raw.data(), raw.size()) != raw.size() || !readOriginal(*archive, raw, profile)) {
				failure = "Cannot read resources from the original Amiga game interpreter.";
				return false;
			}
			SearchMan.add("macventure-amiga-original", archive.release(), 10);
			return true;
		}
	}
	failure = "Missing or unsupported original Amiga game interpreter. Include the original executable with the supported game files.";
	return false;
}

void unmountAmigaOriginalData() {
	SearchMan.remove("macventure-amiga-original");
}
} // namespace MacVenture
