/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "common/endian.h"
#include "common/memstream.h"
#include "engines/macventure/saveformat.h"

class MacVentureSaveFormatTestSuite : public CxxTest::TestSuite {
	MacVenture::SaveExtras sample() {
		MacVenture::SaveExtras state;
		state.present = true;
		state.randomSeed = 0xABCDEF12;
		state.font = 22;
		state.fontSize = 14;
		state.consoleScroll = 123;
		state.activeReference = 1;
		state.activeObject = 1;
		state.input = "saved input";
		MacVenture::SavedWindowState window;
		window.reference = 1;
		window.object = 1;
		window.visible = true;
		window.bounds = Common::Rect(20, 40, 148, 189);
		window.scroll = Common::Point(-8, 16);
		state.windows.push_back(window);
		return state;
	}

	MacVenture::SaveExtras amigaSample() {
		MacVenture::SaveExtras state = sample();
		state.platform = 1;
		state.fontSize = 8;
		state.windows[0].bounds = Common::Rect(10, 10, 100, 80);
		for (uint reference = 0x80; reference <= 0x84; ++reference) {
			MacVenture::SavedWindowState window;
			window.reference = reference;
			window.bounds = Common::Rect(0, 0, reference == 0x80 ? 122 : 64, 38);
			state.windows.push_back(window);
		}
		return state;
	}

public:
	void testEncodedAmigaHistoryRoundTripAndLegacyViewVersion() {
		MacVenture::SaveExtras state = amigaSample();
		state.amigaConsoleStatePresent = true;
		state.amigaConsoleHistoryPresent = true;
		state.amigaConsoleHistory.resize(MacVenture::kSavedAmigaConsoleHistorySize);
		for (uint i = 0; i < state.amigaConsoleHistory.size(); ++i)
			state.amigaConsoleHistory[i] = byte(i * 13);
		state.amigaConsoleReader = 1900;
		state.amigaConsoleWriter = 27;
		state.amigaConsoleWrapped = true;
		state.amigaConsoleActive = true;
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(MacVenture::writeSaveExtras(output, state));
		TS_ASSERT_EQUALS(READ_BE_UINT16(output.getData() + 8), 5);
		Common::MemoryReadStream input(output.getData(), output.size());
		MacVenture::SaveExtras restored;
		TS_ASSERT(MacVenture::readSaveExtras(input, restored));
		TS_ASSERT(restored.amigaConsoleHistory == state.amigaConsoleHistory);
		TS_ASSERT_EQUALS(restored.amigaConsoleReader, 1900);
		TS_ASSERT_EQUALS(restored.amigaConsoleWriter, 27);
		TS_ASSERT(restored.amigaConsoleWrapped && restored.amigaConsoleActive);
		Common::MemoryReadStream truncated(output.getData(), output.size() - 1);
		TS_ASSERT(!MacVenture::readSaveExtras(truncated, restored));
		TS_ASSERT(!restored.present && !restored.amigaConsoleHistoryPresent);
		Common::Array<byte> invalid;
		invalid.resize(output.size());
		for (uint i = 0; i < invalid.size(); ++i)
			invalid[i] = output.getData()[i];
		WRITE_BE_UINT16(&invalid[46], 4); // Unknown history-state flag.
		Common::MemoryReadStream badFlags(&invalid[0], invalid.size());
		TS_ASSERT(!MacVenture::readSaveExtras(badFlags, restored));
		TS_ASSERT(!restored.present && !restored.amigaConsoleHistoryPresent);
		state.amigaConsoleHistoryPresent = false;
		Common::MemoryWriteStreamDynamic legacy(DisposeAfterUse::YES);
		TS_ASSERT(MacVenture::writeSaveExtras(legacy, state));
		TS_ASSERT_EQUALS(READ_BE_UINT16(legacy.getData() + 8), 4);
	}

	void testInvalidEncodedHistoryRejectsBeforeWriting() {
		MacVenture::SaveExtras state = amigaSample();
		state.amigaConsoleStatePresent = true;
		state.amigaConsoleHistoryPresent = true;
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		state.amigaConsoleHistory.resize(MacVenture::kSavedAmigaConsoleHistorySize);
		state.amigaConsoleWriter = 10;
		state.amigaConsoleReader = 11;
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		state.amigaConsoleWrapped = true;
		state.amigaConsoleReader = MacVenture::kSavedAmigaConsoleHistorySize;
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		TS_ASSERT_EQUALS(output.size(), 0U);
	}

	void testAmigaRandomIdentityKeepsAllSeedBitsAndLegacyKinds() {
		for (uint16 kind = 0; kind <= 2; ++kind) {
			MacVenture::SaveExtras state = amigaSample();
			state.randomKind = kind;
			state.randomSeed = kind == 1 ? 0x12345678 : 0xfedcba98;
			Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
			TS_ASSERT(MacVenture::writeSaveExtras(output, state));
			Common::MemoryReadStream input(output.getData(), output.size());
			MacVenture::SaveExtras restored;
			TS_ASSERT(MacVenture::readSaveExtras(input, restored));
			TS_ASSERT_EQUALS(restored.randomKind, kind);
			TS_ASSERT_EQUALS(restored.randomSeed, state.randomSeed);
		}
	}

	void test_amiga_character_view_roundtrip_and_truncation() {
		MacVenture::SaveExtras state = amigaSample();
		state.amigaConsoleStatePresent = true;
		state.amigaConsoleCharacter = 27;
		state.amigaConsolePot = 0x1234;
		state.amigaConsoleBody = 0x4321;
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(MacVenture::writeSaveExtras(output, state));
		for (uint32 size = 1; size < output.size(); ++size) {
			Common::MemoryReadStream truncated(output.getData(), size);
			MacVenture::SaveExtras restored;
			TS_ASSERT(!MacVenture::readSaveExtras(truncated, restored));
			TS_ASSERT(!restored.present);
		}
		Common::MemoryReadStream input(output.getData(), output.size());
		MacVenture::SaveExtras restored;
		TS_ASSERT(MacVenture::readSaveExtras(input, restored));
		TS_ASSERT(restored.amigaConsoleStatePresent);
		TS_ASSERT_EQUALS(restored.amigaConsoleCharacter, state.amigaConsoleCharacter);
		TS_ASSERT_EQUALS(restored.amigaConsolePot, state.amigaConsolePot);
		TS_ASSERT_EQUALS(restored.amigaConsoleBody, state.amigaConsoleBody);
	}
	void test_amiga_character_view_rejects_invalid_platform_and_extent() {
		MacVenture::SaveExtras state = sample();
		state.amigaConsoleStatePresent = true;
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		TS_ASSERT_EQUALS(output.size(), 0U);
		state = amigaSample();
		state.amigaConsoleStatePresent = true;
		state.amigaConsoleCharacter = 1024 * 1024 + 1;
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		TS_ASSERT_EQUALS(output.size(), 0U);
	}
	void test_versioned_random_identity_roundtrip_and_truncation() {
		MacVenture::SaveExtras state = sample();
		state.randomKind = 1;
		state.randomSeed = 282475249;
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(MacVenture::writeSaveExtras(output, state));
		for (uint32 size = 1; size < output.size(); ++size) {
			Common::MemoryReadStream truncated(output.getData(), size);
			MacVenture::SaveExtras restored;
			TS_ASSERT(!MacVenture::readSaveExtras(truncated, restored));
			TS_ASSERT(!restored.present);
		}
		Common::MemoryReadStream input(output.getData(), output.size());
		MacVenture::SaveExtras restored;
		TS_ASSERT(MacVenture::readSaveExtras(input, restored));
		TS_ASSERT_EQUALS(restored.randomKind, 1);
		TS_ASSERT_EQUALS(restored.randomSeed, state.randomSeed);
		TS_ASSERT_EQUALS(restored.input, state.input);
	}
	void test_invalid_random_identity_is_rejected_before_output() {
		MacVenture::SaveExtras state = sample();
		state.randomKind = 1;
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		TS_ASSERT_EQUALS(output.size(), 0U);
		state.randomKind = 2;
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		TS_ASSERT_EQUALS(output.size(), 0U);
	}
	void test_untrusted_random_identity_never_publishes_snapshot_state() {
		MacVenture::SaveExtras state = sample();
		state.randomKind = 1;
		state.randomSeed = 1;
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(MacVenture::writeSaveExtras(output, state));
		Common::Array<byte> bytes;
		bytes.resize(output.size());
		memcpy(bytes.data(), output.getData(), output.size());
		bytes[19] = 2;
		Common::MemoryReadStream input(bytes.data(), bytes.size());
		MacVenture::SaveExtras restored;
		TS_ASSERT(!MacVenture::readSaveExtras(input, restored));
		TS_ASSERT(!restored.present);
		bytes[19] = 1;
		bytes[14] = 0x80;
		Common::MemoryReadStream invalidSeed(bytes.data(), bytes.size());
		TS_ASSERT(!MacVenture::readSaveExtras(invalidSeed, restored));
		TS_ASSERT(!restored.present);
	}
	void test_amiga_platform_roundtrip_and_every_truncated_prefix() {
		MacVenture::SaveExtras original = amigaSample();
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(MacVenture::writeSaveExtras(output, original));
		TS_ASSERT_EQUALS(output.getData()[9], 3);
		for (uint32 size = 1; size < output.size(); ++size) {
			Common::MemoryReadStream input(output.getData(), size);
			MacVenture::SaveExtras restored;
			TS_ASSERT(!MacVenture::readSaveExtras(input, restored));
			TS_ASSERT(!restored.present);
		}
		Common::MemoryReadStream input(output.getData(), output.size());
		MacVenture::SaveExtras restored;
		TS_ASSERT(MacVenture::readSaveExtras(input, restored));
		TS_ASSERT_EQUALS(restored.platform, 1);
		TS_ASSERT_EQUALS(restored.fontSize, 8);
		TS_ASSERT_EQUALS(restored.randomSeed, original.randomSeed);
		TS_ASSERT_EQUALS(restored.windows[0].bounds, original.windows[0].bounds);
	}
	void test_amiga_requires_its_static_windows_before_writing() {
		for (uint i = 1; i <= 5; ++i) {
			MacVenture::SaveExtras state = amigaSample();
			state.windows.remove_at(i);
			Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
			TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
			TS_ASSERT_EQUALS(output.size(), 0U);
		}
	}
	void test_amiga_rejects_geometry_that_cannot_hold_its_controls() {
		MacVenture::SaveExtras state = amigaSample();
		state.windows[1].bounds.right = 32;
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		TS_ASSERT_EQUALS(output.size(), 0U);
		state = amigaSample();
		state.windows[0].bounds.left = -1;
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		TS_ASSERT_EQUALS(output.size(), 0U);
	}

	void test_invalid_platform_is_rejected_before_writing() {
		MacVenture::SaveExtras state = sample();
		state.platform = 2;
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		TS_ASSERT_EQUALS(output.size(), 0U);
		state.platform = 0;
		state.fontSize = 8;
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		TS_ASSERT_EQUALS(output.size(), 0U);
	}

	void test_roundtrip_preserves_random_and_interface_state() {
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		const MacVenture::SaveExtras original = sample();
		TS_ASSERT(MacVenture::writeSaveExtras(output, original));
		Common::MemoryReadStream input(output.getData(), output.size());
		MacVenture::SaveExtras restored;
		TS_ASSERT(MacVenture::readSaveExtras(input, restored));
		TS_ASSERT(restored.present);
		TS_ASSERT_EQUALS(restored.randomKind, 0);
		TS_ASSERT_EQUALS(restored.randomSeed, original.randomSeed);
		TS_ASSERT_EQUALS(restored.font, 22);
		TS_ASSERT_EQUALS(restored.fontSize, 14);
		TS_ASSERT_EQUALS(restored.consoleScroll, 123U);
		TS_ASSERT_EQUALS(restored.input, original.input);
		TS_ASSERT_EQUALS(restored.windows.size(), 1U);
		TS_ASSERT_EQUALS(restored.windows[0].bounds, original.windows[0].bounds);
		TS_ASSERT_EQUALS(restored.windows[0].scroll.x, -8);
		TS_ASSERT_EQUALS(restored.windows[0].scroll.y, 16);
		TS_ASSERT_EQUALS(input.pos(), output.size());
	}
	void test_truncated_tail_never_publishes_partial_state() {
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(MacVenture::writeSaveExtras(output, sample()));
		for (uint32 size = 1; size < output.size(); ++size) {
			Common::MemoryReadStream input(output.getData(), size);
			MacVenture::SaveExtras restored;
			TS_ASSERT(!MacVenture::readSaveExtras(input, restored));
			TS_ASSERT(!restored.present);
		}
	}
	void test_legacy_metadata_is_left_for_shared_reader() {
		const byte bytes[] = {'S', 'C', 'V', 'M', 1, 2, 3, 4};
		Common::MemoryReadStream input(bytes, sizeof(bytes));
		MacVenture::SaveExtras restored;
		TS_ASSERT(MacVenture::readSaveExtras(input, restored));
		TS_ASSERT(!restored.present);
		TS_ASSERT_EQUALS(input.pos(), 0);
	}
	void test_short_original_tail_remains_compatible() {
		const byte bytes[] = {0, 0};
		Common::MemoryReadStream input(bytes, sizeof(bytes));
		MacVenture::SaveExtras restored;
		TS_ASSERT(MacVenture::readSaveExtras(input, restored));
		TS_ASSERT(!restored.present);
		TS_ASSERT_EQUALS(input.pos(), 0);
	}
	void test_invalid_layout_is_rejected_before_writing() {
		MacVenture::SaveExtras state = sample();
		state.windows.push_back(state.windows[0]);
		Common::MemoryWriteStreamDynamic output(DisposeAfterUse::YES);
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		TS_ASSERT_EQUALS(output.size(), 0U);
		state = sample();
		state.windows[0].bounds.right = state.windows[0].bounds.left;
		TS_ASSERT(!MacVenture::writeSaveExtras(output, state));
		TS_ASSERT_EQUALS(output.size(), 0U);
	}
};
