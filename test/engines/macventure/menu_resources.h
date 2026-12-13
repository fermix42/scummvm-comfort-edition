/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/menu_resources.h"

class MacVentureMenuResourcesTestSuite : public CxxTest::TestSuite {
public:
	void test_macroman_labels_and_item_metadata() {
		Common::Array<byte> data = fixture();
		MacVenture::MenuResource decoded;
		TS_ASSERT(MacVenture::decodeMenuResource(data, decoded));
		TS_ASSERT_EQUALS(decoded.id, 129);
		TS_ASSERT_EQUALS(decoded.enabledMask, 0xabcdef01U);
		TS_ASSERT_EQUALS(decoded.title, Common::U32String("Game"));
		TS_ASSERT_EQUALS(decoded.entries.size(), 1U);
		TS_ASSERT_EQUALS(decoded.entries[0].title[0], 0x00e9U);
		TS_ASSERT_EQUALS(decoded.entries[0].shortcut, 'K');
		TS_ASSERT_EQUALS(decoded.entries[0].icon, 3);
		TS_ASSERT_EQUALS(decoded.entries[0].mark, 4);
		TS_ASSERT_EQUALS(decoded.entries[0].style, 5);
	}

	void test_every_truncation_preserves_output() {
		const Common::Array<byte> complete = fixture();
		for (uint length = 0; length < complete.size(); ++length) {
			Common::Array<byte> data = complete;
			data.resize(length);
			MacVenture::MenuResource decoded;
			decoded.id = 77;
			decoded.title = Common::U32String("Previous");
			TS_ASSERT(!MacVenture::decodeMenuResource(data, decoded));
			TS_ASSERT_EQUALS(decoded.id, 77);
			TS_ASSERT_EQUALS(decoded.title, Common::U32String("Previous"));
		}
	}

	void test_empty_menu_and_entry_limit() {
		Common::Array<byte> data = fixture();
		data.resize(20);
		data[19] = 0;
		MacVenture::MenuResource decoded;
		TS_ASSERT(MacVenture::decodeMenuResource(data, decoded));
		TS_ASSERT(decoded.entries.empty());
		data.pop_back();
		for (uint i = 0; i < 64; ++i) {
			data.push_back(1);
			data.push_back('A');
			for (uint j = 0; j < 4; ++j)
				data.push_back(0);
		}
		data.push_back(0);
		TS_ASSERT(MacVenture::decodeMenuResource(data, decoded));
		TS_ASSERT_EQUALS(decoded.entries.size(), 64U);
		data.pop_back();
		data.push_back(1);
		data.push_back('B');
		for (uint j = 0; j < 5; ++j)
			data.push_back(0);
		TS_ASSERT(!MacVenture::decodeMenuResource(data, decoded));
		TS_ASSERT_EQUALS(decoded.entries.size(), 64U);
		data.resize(65537);
		TS_ASSERT(!MacVenture::decodeMenuResource(data, decoded));
	}

private:
	Common::Array<byte> fixture() {
		const byte bytes[] = {0, 129, 0, 0, 0, 0, 0, 0, 0, 0, 0xab, 0xcd, 0xef, 1,
							  4, 'G', 'a', 'm', 'e', 1, 0x8e, 3, 'K', 4, 5, 0};
		Common::Array<byte> data;
		for (uint i = 0; i < sizeof(bytes); ++i)
			data.push_back(bytes[i]);
		return data;
	}
};
