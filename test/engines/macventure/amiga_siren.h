// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "macventure/amiga_siren.h"
#include "../../system/null_osystem.h"

class AmigaSirenTestSuite : public CxxTest::TestSuite {
public:
	void setUp() { Common::install_null_g_system_with_audio(); }
	void tearDown() { Common::uninstall_null_g_system(); }

	void testFiniteOwnedStereoOutputAndRepeatability() {
		Common::Array<byte> wave, first, second;
		wave.push_back(64);
		wave.push_back(192);
		TS_ASSERT(MacVenture::renderAmigaSiren(wave, first));
		TS_ASSERT(MacVenture::renderAmigaSiren(wave, second));
		TS_ASSERT_EQUALS(first.size(), 701496U);
		TS_ASSERT_EQUALS(first.size(), second.size());
		bool leftSignal = false, rightSignal = false, differs = false;
		for (uint frame = 0; frame < first.size() / 4; ++frame) {
			leftSignal |= READ_LE_UINT16(first.data() + frame * 4) != 0;
			rightSignal |= READ_LE_UINT16(first.data() + frame * 4 + 2) != 0;
			for (uint component = 0; component < 4; ++component)
				differs |= first[frame * 4 + component] != second[frame * 4 + component];
		}
		TS_ASSERT(leftSignal && rightSignal && !differs);
	}

	void testMalformedWaveDoesNotReplaceOutput() {
		Common::Array<byte> wave, output;
		output.push_back(42);
		for (uint size = 0; size <= 3; ++size) {
			if (size == 2)
				continue;
			wave.resize(size);
			TS_ASSERT(!MacVenture::renderAmigaSiren(wave, output));
			TS_ASSERT_EQUALS(output.size(), 1U);
			TS_ASSERT_EQUALS(output[0], 42);
		}
	}
};
