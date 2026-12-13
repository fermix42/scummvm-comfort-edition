/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "base/plugins.h"

#include "engines/advancedDetector.h"
#include "macventure/macventure.h"

namespace MacVenture {

#define ADGF_DEFAULT (ADGF_DROPLANGUAGE|ADGF_DROPPLATFORM|ADGF_MACRESFORK)

#define MACGAME(n, v, f, md5, s) {n, v, AD_ENTRY1s(f, md5, s), Common::EN_ANY, Common::kPlatformMacintosh, ADGF_DEFAULT|ADGF_TESTING, GUIO1(GUIO_NOMIDI)}
#define DEJAVUMACGAME(v, f, md5, s) {"deja_vu", v, AD_ENTRY1s(f, md5, s), Common::EN_ANY, Common::kPlatformMacintosh, ADGF_DEFAULT | ADGF_TESTING, GUIO11(GUIO_NOMIDI, GAMEOPTION_DEJA_VU_FREEZE_POLICE_TIMER, GAMEOPTION_DEJA_VU_RIG_SLOT_MACHINE, GAMEOPTION_DEJA_VU_UNLIMITED_AMMO, GAMEOPTION_DEJA_VU_NO_ALLIGATORS, GAMEOPTION_DEJA_VU_UNLIMITED_INVENTORY, GAMEOPTION_DEJA_VU_MUGGER_WONT_KILL, GAMEOPTION_DEJA_VU_NON_SUNDAY, GAMEOPTION_DEJA_VU_TURN_COUNTER, GAMEOPTION_PATCH_DEJA_VU_SPEECH_CANCEL, GAMEOPTION_PATCH_DEJA_VU_EXPANDED_DESKTOP)}
#define MACDEMO(n, v, f, md5, s) {n, v, AD_ENTRY1s(f, md5, s), Common::EN_ANY, Common::kPlatformMacintosh, ADGF_DEFAULT|ADGF_TESTING|ADGF_DEMO, GUIO1(GUIO_NOMIDI)}
#define IIGSGAME(n, v, f, md5, s) {n, v, AD_ENTRY1s(f, md5, s), Common::EN_ANY, Common::kPlatformApple2GS, ADGF_DEFAULT|ADGF_UNSTABLE, GUIO1(GUIO_NOMIDI)}

static const ADGameDescription gameDescriptions[] = {
	// Original Mac releases (uses protection)
	MACGAME("shadowgate", "", "Shadowgate", "b9e8e5d68a81cdbd2cbb5cfe8ea7a47d", 58886), // protection cracked
	DEJAVUMACGAME("", "xn--Dj Vu-sqa5d", "9e0436d1f24a1c8a3c9fd846f055201e", 58468),    // original filename is "Déjà Vu", protection cracked
	MACGAME("uninvited", "", "Uninvited", "2cf518cddeda96bfc0cc9ba0bd91b42e", 58631),   // v2.1D1, with protection
	MACGAME("uninvited", "", "Uninvited", "20291feb9bce70a32979031631c42da1", 58639),   // protection cracked

	// 1993 Mac rereleases (identical to the Zojoi rereleases), no protection
	MACGAME("shadowgate", "1993 rerelease", "Shadowgate", "0f4eb65cf369c6c75e4b991b986c34a2", 68718),
	DEJAVUMACGAME("1993 rerelease", "xn--Dj Vu-sqa5d", "0f4eb65cf369c6c75e4b991b986c34a2", 68778), // original filename is "Déjà Vu"
	DEJAVUMACGAME("1993 rerelease", "Deja Vu", "0f4eb65cf369c6c75e4b991b986c34a2", 68778),         // ASCII filename from some MacBinary extractions
	MACGAME("deja_vu2", "1993 rerelease", "Lost in Las Vegas", "0f4eb65cf369c6c75e4b991b986c34a2", 66264),
	MACGAME("uninvited", "1993 rerelease", "Uninvited", "0f4eb65cf369c6c75e4b991b986c34a2", 68974),

	// Native Amiga resource sets; no interpreter executable is required.
	{"deja_vu", "", AD_ENTRY1s("graphics.d", "36c300c2cd1c15ed01b9956dacf743ea", 214964), Common::EN_ANY, Common::kPlatformAmiga, ADGF_UNSTABLE, GUIO9(GUIO_NOMIDI, GAMEOPTION_DEJA_VU_FREEZE_POLICE_TIMER, GAMEOPTION_DEJA_VU_RIG_SLOT_MACHINE, GAMEOPTION_DEJA_VU_UNLIMITED_AMMO, GAMEOPTION_DEJA_VU_NO_ALLIGATORS, GAMEOPTION_DEJA_VU_UNLIMITED_INVENTORY, GAMEOPTION_DEJA_VU_MUGGER_WONT_KILL, GAMEOPTION_DEJA_VU_NON_SUNDAY, GAMEOPTION_DEJA_VU_TURN_COUNTER)},
	{"deja_vu2", "", AD_ENTRY1s("graphics.d2", "31ff2b26ad58112829d53dffd3172642", 273400), Common::EN_ANY, Common::kPlatformAmiga, ADGF_UNSTABLE, GUIO2(GUIO_NOMIDI, GAMEOPTION_DEJA_VU2_TURN_COUNTER)},
	{"shadowgate", "", AD_ENTRY1s("graphics.s", "c72ac22db7082f4d9768d80a8272cfff", 265551), Common::EN_ANY, Common::kPlatformAmiga, ADGF_UNSTABLE, GUIO3(GUIO_NOMIDI, GAMEOPTION_SHADOWGATE_ETERNAL_INITIAL_TORCH, GAMEOPTION_SHADOWGATE_TURN_COUNTER)},
	{"uninvited", "", AD_ENTRY1s("graphics.u", "40ae324a168dfd9ebc8543086bf15860", 222898), Common::EN_ANY, Common::kPlatformAmiga, ADGF_UNSTABLE, GUIO3(GUIO_NOMIDI, GAMEOPTION_UNINVITED_TURN_COUNTER, GAMEOPTION_UNINVITED_DISABLE_POSSESSION)},

	// IIGS releases
	IIGSGAME("shadowgate", "", "SHADOWGATE", "d:45924ea00ea4ef088e00db0ee774b8df", 101376),
	IIGSGAME("deja_vu", "", "DEJAVU", "d:45924ea00ea4ef088e00db0ee774b8df", 101376),
	IIGSGAME("deja_vu", "Zojoi rerelease", "DEJAVU", "d:81f1ee050d2afae2fa90a3306010dc56", 101376), // 6 bytes different, BB BE F0 -> BB BE 80
	IIGSGAME("deja_vu2", "", "DEJAVUII", "d:f6ef6ead871d4d1cc0f6cf840f48b63f", 69047),
	IIGSGAME("uninvited", "", "UNINVITED", "d:45924ea00ea4ef088e00db0ee774b8df", 101376),

	// Misc
	MACDEMO("uninvited", "Demo", "Uninvited Demo", "e53adca77d773dca926f61faac68df86", 53119),
	AD_TABLE_END_MARKER};

} // End of namespace MacVenture

static const DebugChannelDef debugFlagList[] = {
	{MacVenture::kMVDebugMain, "main", "Engine state"},
	{MacVenture::kMVDebugGUI, "gui", "Gui"},
	{MacVenture::kMVDebugText, "text", "Text decoders and printers"},
	{MacVenture::kMVDebugImage, "image", "Image decoders and renderers"},
	{MacVenture::kMVDebugScript, "script", "Script engine"},
	{MacVenture::kMVDebugSound, "sound", "Sound decoders"},
	{MacVenture::kMVDebugContainer, "container", "Containers"},
	DEBUG_CHANNEL_END
};

static const PlainGameDescriptor macventureGames[] = {
	{ "shadowgate", "Shadowgate" },
	{ "deja_vu", "Deja Vu: A Nightmare Comes True!!"},
	{ "deja_vu2", "Deja Vu II: Lost in Last Vegas"},
	{ "uninvited", "Uninvited."},
	{ nullptr, nullptr }
};

namespace MacVenture {

class MacVentureMetaEngineDetection : public AdvancedMetaEngineDetection<ADGameDescription> {
public:
	MacVentureMetaEngineDetection() : AdvancedMetaEngineDetection(MacVenture::gameDescriptions, macventureGames) {
		_guiOptions = GUIO1(GUIO_NOMIDI);
	}

	const char *getName() const override {
		return "macventure";
	}

	const char *getEngineName() const override {
		return "MacVenture";
	}

	const char *getOriginalCopyright() const override {
		return "(C) ICOM Simulations";
	}

	const DebugChannelDef *getDebugChannels() const override {
		return debugFlagList;
	}
};

} // End of namespace MacVenture

REGISTER_PLUGIN_STATIC(MACVENTURE_DETECTION, PLUGIN_TYPE_ENGINE_DETECTION, MacVenture::MacVentureMetaEngineDetection);
