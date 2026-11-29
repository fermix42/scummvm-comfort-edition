// SPDX-License-Identifier: GPL-3.0-or-later
#include <cxxtest/TestSuite.h>
#include "audio/softsynth/ym2149.h"
#include "audio/mixer_intern.h"
#include "common/system.h"
#include "engines/agi/sound_atari_driver.h"
#include "../system/null_osystem.h"

class AtariPCMTestSuite : public CxxTest::TestSuite {
public:
	void setUp() { Common::install_null_g_system_with_audio(); }
	void tearDown() { Common::uninstall_null_g_system(); }
	class Player : public Agi::AtariSTSoundDriver {
	public:
		Audio::YM2149Emu chip;
		int divider = 3;
		void writeRegister(byte reg, byte value) override { chip.writeReg(reg, value); }
		void update() {
			if (!--divider) {
				divider = 3;
				tick(true);
			}
		}
	};
	void test_toneReachesMixerAsVaryingPCM() {
		Player player;
		TS_ASSERT(player.chip.init());
		const byte data[] = {127, 0x84, 0x12, 0x90, 0};
		player.start(data, sizeof(data));
		player.chip.start(new Common::Functor0Mem<void, Player>(&player, &Player::update), 50);
		int16 samples[2048];
		int minimum = 32767, maximum = -32768;
		Audio::MixerImpl *mixer = static_cast<Audio::MixerImpl *>(g_system->getMixer());
		for (int block = 0; block < 30; ++block) {
			mixer->mixCallback((byte *)samples, sizeof(samples));
			for (int i = 0; i < 2048; ++i) {
				minimum = MIN(minimum, (int)samples[i]);
				maximum = MAX(maximum, (int)samples[i]);
			}
		}
		player.chip.stop();
		TS_ASSERT_LESS_THAN(1024, maximum - minimum);
	}
};
