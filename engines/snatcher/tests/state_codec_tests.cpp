/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../state_codec.h"
#include <cstdio>
#include <algorithm>
namespace {
int checks = 0, failures = 0;
void check(bool ok, const char *name) {
	++checks;
	if (!ok) {
		++failures;
		std::fprintf(stderr, "FAIL state codec: %s\n", name);
	}
}
void put16(std::vector<uint8_t> &b, size_t at, unsigned n) {
	b[at] = uint8_t(n >> 8);
	b[at + 1] = uint8_t(n);
}
void put32(std::vector<uint8_t> &b, size_t at, uint32_t n) {
	put16(b, at, n >> 16);
	put16(b, at + 2, n);
}
void seal(std::vector<uint8_t> &bytes) {
	uint32_t crc = 0xffffffff;
	for (size_t i = 0; i < bytes.size() - 4; ++i) {
		crc ^= bytes[i];
		for (unsigned j = 0; j < 8; ++j)
			crc = (crc >> 1) ^ ((0u - (crc & 1)) & 0xedb88320);
	}
	put32(bytes, bytes.size() - 4, ~crc);
}
} // namespace
int runStateCodecTests() {
	using namespace Snatcher;
	checks = failures = 0;
	const std::string disc(64, 'a');
	std::string error;
	std::vector<uint8_t> encoded;
	std::vector<NativeSaveSectionId> required(1, kSaveStory);
	NativeSaveEnvelope save, out;
	NativeSaveSection story(kSaveStory);
	story.required = true;
	story.bytes.assign(352, 7);
	save.sections.push_back(story);
	NativeSaveSection audio(kSaveAudio);
	audio.bytes.push_back(23);
	save.sections.push_back(audio);
	check(encodeNativeSave(save, disc, required, encoded, error) && encoded.size() == 461, "bounded semantic envelope encodes");
	check(decodeNativeSave(encoded.data(), encoded.size(), disc, required, out, error) && out.sections.size() == 2 && out.sections[0].id == kSaveStory && out.sections[0].required && out.sections[0].bytes == story.bytes && out.sections[1].bytes == audio.bytes, "native sections round trip");
	std::vector<uint8_t> canonical = encoded;
	std::reverse(save.sections.begin(), save.sections.end());
	check(encodeNativeSave(save, disc, required, encoded, error) && encoded == canonical, "input section order has deterministic encoding");
	for (size_t extent = 0; extent < canonical.size(); ++extent) {
		out.sections.push_back(story);
		check(!decodeNativeSave(canonical.data(), extent, disc, required, out, error) && out.sections.empty() && !error.empty(), "all truncated prefixes fail transactionally");
	}
	for (size_t byte = 0; byte < canonical.size(); ++byte) {
		std::vector<uint8_t> broken = canonical;
		broken[byte] ^= 1;
		out.sections.push_back(story);
		check(!decodeNativeSave(broken.data(), broken.size(), disc, required, out, error) && out.sections.empty(), "single-byte corruption rejected");
	}
	check(!decodeNativeSave(canonical.data(), canonical.size(), std::string(64, 'b'), required, out, error), "wrong-disc rejection");
	check(!decodeNativeSave(nullptr, canonical.size(), disc, required, out, error), "null payload rejection");
	std::vector<uint8_t> changed = canonical;
	put16(changed, 4, 2);
	seal(changed);
	check(!decodeNativeSave(changed.data(), changed.size(), disc, required, out, error), "unsupported envelope version");
	const size_t second = 80 + 12 + 352;
	changed = canonical;
	put16(changed, second, kSaveStory);
	seal(changed);
	check(!decodeNativeSave(changed.data(), changed.size(), disc, required, out, error), "duplicate required or optional identity rejected");
	changed = canonical;
	put16(changed, second, 65000);
	seal(changed);
	check(decodeNativeSave(changed.data(), changed.size(), disc, required, out, error) && out.sections.size() == 1, "unknown optional section skips without guessed semantics");
	changed = canonical;
	put16(changed, second, 65000);
	put16(changed, second + 4, 1);
	seal(changed);
	check(!decodeNativeSave(changed.data(), changed.size(), disc, required, out, error), "unknown required section rejects");
	changed = canonical;
	put16(changed, second + 2, 2);
	seal(changed);
	check(decodeNativeSave(changed.data(), changed.size(), disc, required, out, error) && out.sections.size() == 1, "future optional section version skips");
	changed = canonical;
	put16(changed, 82, 2);
	seal(changed);
	check(!decodeNativeSave(changed.data(), changed.size(), disc, required, out, error), "future required section version rejects");
	changed = canonical;
	put16(changed, 84, 0);
	seal(changed);
	check(!decodeNativeSave(changed.data(), changed.size(), disc, required, out, error), "required caller schema cannot be downgraded optional");
	changed = canonical;
	put16(changed, 12, 33);
	seal(changed);
	check(!decodeNativeSave(changed.data(), changed.size(), disc, required, out, error), "section count bound");
	changed = canonical;
	put16(changed, 12, 1);
	seal(changed);
	check(!decodeNativeSave(changed.data(), changed.size(), disc, required, out, error), "trailing section bytes reject");
	for (unsigned at : {6u, 14u, 86u}) {
		changed = canonical;
		put16(changed, at, 1);
		seal(changed);
		check(!decodeNativeSave(changed.data(), changed.size(), disc, required, out, error), "reserved header fields reject");
	}
	changed = canonical;
	put16(changed, 84, 2);
	seal(changed);
	check(!decodeNativeSave(changed.data(), changed.size(), disc, required, out, error), "unknown flag bits reject");
	changed = canonical;
	put32(changed, 88, 0xffffffff);
	seal(changed);
	check(!decodeNativeSave(changed.data(), changed.size(), disc, required, out, error), "oversized section length rejected before copy");
	changed = canonical;
	put16(changed, 80, 0);
	seal(changed);
	check(!decodeNativeSave(changed.data(), changed.size(), disc, required, out, error), "zero section identity rejects");
	std::vector<NativeSaveSectionId> badRequired(2, kSaveStory);
	check(!encodeNativeSave(save, disc, badRequired, encoded, error) && encoded.empty(), "duplicate caller schema rejects encoding");
	check(!decodeNativeSave(canonical.data(), canonical.size(), disc, badRequired, out, error) && out.sections.empty(), "duplicate caller schema rejects decoding");
	badRequired.assign(1, static_cast<NativeSaveSectionId>(200));
	check(!encodeNativeSave(save, disc, badRequired, encoded, error), "unknown caller requirement rejects");
	{
		NativeSaveEnvelope active;
		NativeSaveSection input(kSaveInput);
		input.version = 12;
		input.required = true;
		input.bytes.resize(2 * 1024 * 1024);
		active.sections.push_back(input);
		std::vector<NativeSaveSectionId> owners = {kSaveInput};
		check(encodeNativeSave(active, disc, owners, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, owners, out, error), "explicit active owner input12 supports a bounded larger payload");
		active.sections[0].version = 11;
		check(!encodeNativeSave(active, disc, owners, encoded, error), "legacy input cannot acquire the active-owner allocation budget");
	}
	NativeSaveEnvelope tooBig;
	NativeSaveSection large(kSaveStory);
	large.required = true;
	large.bytes.resize(1024 * 1024 + 1);
	tooBig.sections.push_back(large);
	check(!encodeNativeSave(tooBig, disc, required, encoded, error) && encoded.empty(), "section allocation bound");
	tooBig.sections[0].bytes.resize(1024 * 1024);
	check(encodeNativeSave(tooBig, disc, required, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, required, out, error) && out.sections[0].bytes.size() == 1024 * 1024, "maximum section boundary accepted");
	for (unsigned i = 2; i <= 4; ++i) {
		NativeSaveSection next(static_cast<NativeSaveSectionId>(i));
		next.bytes.resize(1024 * 1024);
		tooBig.sections.push_back(next);
	}
	check(!encodeNativeSave(tooBig, disc, required, encoded, error) && encoded.empty(), "total envelope allocation bound");
	NativeSaveEnvelope duplicate = save;
	duplicate.sections.push_back(story);
	check(!encodeNativeSave(duplicate, disc, required, encoded, error) && encoded.empty(), "duplicate encoding sections reject");
	NativeSaveEnvelope empty;
	check(!encodeNativeSave(empty, disc, required, encoded, error), "missing required section rejects");
	std::vector<NativeSaveSectionId> none;
	check(encodeNativeSave(empty, disc, none, encoded, error) && encoded.size() == 84 && decodeNativeSave(encoded.data(), encoded.size(), disc, none, out, error) && out.sections.empty(), "empty foundation envelope only under explicit empty schema");
	std::vector<uint8_t> fragment;
	check(encodeStateFragment(story.bytes, disc, fragment, error) && fragment.size() == 428, "legacy SNSF fragment remains unchanged");
	check(!decodeNativeSave(fragment.data(), fragment.size(), disc, none, out, error), "fragment is not full envelope");
	NativeSaveEnvelope versioned;
	NativeSaveSection input(kSaveInput);
	input.version = 2;
	input.required = true;
	input.bytes.push_back(1);
	versioned.sections.push_back(input);
	std::vector<NativeSaveSectionId> inputRequired(1, kSaveInput);
	check(encodeNativeSave(versioned, disc, inputRequired, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, inputRequired, out, error) && out.sections[0].version == 2, "input owner v2 envelope preserves explicit version");
	versioned.sections[0].version = 3;
	check(encodeNativeSave(versioned, disc, inputRequired, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, inputRequired, out, error) && out.sections[0].version == 3, "input owner v3 semantic bookmark/audio caches roundtrip envelope");
	versioned.sections[0].version = 4;
	check(encodeNativeSave(versioned, disc, inputRequired, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, inputRequired, out, error) && out.sections[0].version == 4, "input v4 source notification cursor envelope");
	versioned.sections[0].version = 5;
	check(encodeNativeSave(versioned, disc, inputRequired, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, inputRequired, out, error) && out.sections[0].version == 5, "input v5 retains original-service elapsed origin");
	versioned.sections[0].version = 6;
	check(encodeNativeSave(versioned, disc, inputRequired, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, inputRequired, out, error) && out.sections[0].version == 6, "input v6 resident-cache history remains readable");
	versioned.sections[0].version = 7;
	check(encodeNativeSave(versioned, disc, inputRequired, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, inputRequired, out, error) && out.sections[0].version == 7, "input v7 typed pointer cache retains explicit envelope version");
	versioned.sections[0].version = 8;
	check(encodeNativeSave(versioned, disc, inputRequired, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, inputRequired, out, error) && out.sections[0].version == 8, "input v8 source staging envelope");
	versioned.sections[0].version = 9;
	check(encodeNativeSave(versioned, disc, inputRequired, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, inputRequired, out, error) && out.sections[0].version == 9, "input v9 retains independent idle CD owner");
	versioned.sections[0].version = 10;
	check(encodeNativeSave(versioned, disc, inputRequired, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, inputRequired, out, error) && out.sections[0].version == 10, "input v10 retains opaque legacy header");
	versioned.sections[0].version = 11;
	check(encodeNativeSave(versioned, disc, inputRequired, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, inputRequired, out, error) && out.sections[0].version == 11, "input v11 scopes typed idle PCM context without altering older input layouts");
	versioned.sections[0].version = 14;
	check(!encodeNativeSave(versioned, disc, inputRequired, encoded, error), "unknown future input version stays rejected");
	versioned.sections[0].id = kSaveAudio;
	versioned.sections[0].version = 2;
	check(!encodeNativeSave(versioned, disc, none, encoded, error), "version extension is scoped to input owner");
	NativeSaveEnvelope indexed = save;
	indexed.format = 2;
	NativeSaveSection metadata(kSaveMetadata);
	metadata.bytes = {'C', 'h', 'e', 'c', 'k', 'p', 'o', 'i', 'n', 't'};
	indexed.sections.push_back(metadata);
	check(encodeNativeSave(indexed, disc, required, encoded, error) && encoded[5] == 2 && decodeNativeSave(encoded.data(), encoded.size(), disc, required, out, error) && out.format == 2 && out.sections.size() == 3, "indexed v2 save retains owners and bounded metadata");
	const auto indexedBytes = encoded;
	for (size_t n = 0; n < indexedBytes.size(); ++n) {
		auto broken = indexedBytes;
		broken[n] ^= 1;
		check(!decodeNativeSave(broken.data(), broken.size(), disc, required, out, error) && out.sections.empty(), "indexed header/directory/each payload corruption rejected");
	}
	for (size_t n = 0; n < indexedBytes.size(); ++n)
		check(!decodeNativeSave(indexedBytes.data(), n, disc, required, out, error), "indexed truncation rejected before section access");
	indexed.sections.back().bytes.resize(256);
	check(!encodeNativeSave(indexed, disc, required, encoded, error) && encoded.empty(), "indexed description has strict255-byte bound");
	indexed.sections.back().bytes.resize(255);
	check(encodeNativeSave(indexed, disc, required, encoded, error) && decodeNativeSave(encoded.data(), encoded.size(), disc, required, out, error), "indexed maximum description accepted");
	indexed.sections.push_back(metadata);
	check(!encodeNativeSave(indexed, disc, required, encoded, error), "indexed duplicate sections rejected");
	std::printf("state codec contracts: %d checks, %d failures\n", checks, failures);
	return failures;
}
#ifdef SNATCHER_STATE_CODEC_TEST_MAIN
int main() { return runStateCodecTests() ? 1 : 0; }
#endif
