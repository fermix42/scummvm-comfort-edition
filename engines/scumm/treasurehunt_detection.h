/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SCUMM_TREASUREHUNT_DETECTION_H
#define SCUMM_TREASUREHUNT_DETECTION_H

#include "common/fs.h"
#include "common/algorithm.h"
#include "common/hashmap.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "common/ptr.h"
#include "common/stream.h"
#include "common/str.h"

namespace Scumm {

/** A complete installation keeps the two original resource trees separate. */
struct TreasureHuntInstallation {
	Common::FSNode discs[2];
	bool macintosh = false;

	static Common::FSNode child(const Common::FSNode &parent, const Common::String &name) {
		Common::FSList children;
		if (parent.getChildren(children, Common::FSNode::kListAll)) {
			for (const auto &node : children) {
				if (node.getName().equalsIgnoreCase(name))
					return node;
			}
		}
		return parent.getChild(name);
	}

	static bool hasFile(const Common::FSNode &parent, const Common::String &name, uint32 size = 0) {
		Common::FSNode node = child(parent, name);
		if (!node.exists() || node.isDirectory())
			return false;
		Common::SeekableReadStream *stream = node.createReadStream();
		const bool valid = stream && stream->size() > 0 && (!size || stream->size() == size);
		delete stream;
		return valid;
	}

	// The supported English media footprint includes every movie and level file.
	// Hash names and lengths, not directory enumeration order or extra readmes.
	static bool completeMedia(const Common::FSNode &disc, int number) {
		const Common::FSNode data = child(disc, "data");
		Common::Array<Common::String> names;
		Common::HashMap<Common::String, uint32> sizes;
		Common::FSList entries;
		if (!data.getChildren(entries, Common::FSNode::kListFilesOnly))
			return false;
		for (const auto &entry : entries) {
			if (entry.getName().hasSuffixIgnoreCase(".dat")) {
				Common::ScopedPtr<Common::SeekableReadStream> stream(entry.createReadStream());
				if (!stream || stream->size() < 104 || stream->size() > 0xFFFFFFFFLL || stream->readUint32BE() != MKTAG('S', 'M', 'K', '2'))
					return false;
				Common::String name = entry.getName();
				name.toLowercase();
				names.push_back(name);
				sizes[name] = uint32(stream->size());
			}
		}
		entries.clear();
		if (!child(data, "levels").getChildren(entries, Common::FSNode::kListFilesOnly))
			return false;
		for (const auto &entry : entries) {
			if (entry.getName().hasSuffixIgnoreCase(".wiz") || entry.getName().hasSuffixIgnoreCase(".bre")) {
				Common::ScopedPtr<Common::SeekableReadStream> stream(entry.createReadStream());
				if (!stream || stream->size() <= 0 || stream->size() > 0xFFFFFFFFLL)
					return false;
				Common::String name = entry.getName();
				name.toLowercase();
				names.push_back("levels/" + name);
				sizes["levels/" + name] = uint32(stream->size());
			}
		}
		Common::sort(names.begin(), names.end());
		Common::MemoryWriteStreamDynamic inventory(DisposeAfterUse::YES);
		for (const auto &name : names) {
			inventory.write(name.c_str(), name.size() + 1);
			inventory.writeUint32LE(sizes[name]);
		}
		Common::MemoryReadStream fingerprint(inventory.getData(), inventory.size());
		const char *expected[] = {"7b4a87f08bdf188e954f75bda63c4c39", "0a33637716b208f9931ed9e8e8bbf8fb"};
		return Common::computeStreamMD5AsString(fingerprint) == expected[number - 1];
	}

	bool open(const Common::FSNode &root) {
		discs[0] = child(root, "disc1");
		discs[1] = child(root, "disc2");
		if (!discs[0].isDirectory() || !discs[1].isDirectory())
			return false;
		macintosh = hasFile(discs[0], "Blue'sTreasureHunt-Disc1 (0)");
		for (int i = 0; i < 2; ++i) {
			const Common::String base = Common::String::format("Blue'sTreasureHunt-Disc%d", i + 1);
			const char *const pcSuffixes[] = {".he0", ".(a)", ".he2", ".he4"};
			const char *const macSuffixes[] = {" (0)", " (a)", " (2)", " (4)"};
			const uint32 sizes[2][4] = {{47257, 80873647, 56218296, 21895806}, {47257, 86266545, 48427092, 21895806}};
			for (int j = 0; j < 4; ++j) {
				if (!hasFile(discs[i], base + (macintosh ? macSuffixes[j] : pcSuffixes[j]), sizes[i][j]))
					return false;
			}
			if (!hasFile(discs[i], macintosh ? "Blue'sTreasureHunt (b)" : "Blue'sTreasureHunt.(b)", 24731447))
				return false;
			if (!hasFile(discs[i], base + (macintosh ? "" : ".exe")) &&
				(macintosh || !hasFile(discs[i], base + ".he3")))
				return false;
			if (!completeMedia(discs[i], i + 1))
				return false;
		}
		return true;
	}
};

} // namespace Scumm

#endif
