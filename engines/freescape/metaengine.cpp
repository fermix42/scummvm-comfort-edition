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

#include "common/translation.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "common/savefile.h"
#include "engines/ce_achievements.h"
#include "backends/keymapper/action.h"
#include "backends/keymapper/keymap.h"
#include "backends/keymapper/standard-actions.h"
#include "graphics/scaler.h"


#include "freescape/freescape.h"
#include "freescape/games/castle/castle.h"
#include "freescape/games/dark/dark.h"
#include "freescape/games/driller/driller.h"
#include "freescape/games/eclipse/eclipse.h"
#include "freescape/games/3dck/3dck.h"
#include "freescape/games/3dck/8bit.h"
#include "freescape/detection.h"


const ADExtraGuiOptionsMap optionsList[] = {
	{
		GAMEOPTION_PRERECORDED_SOUNDS,
		{
			_s("Prerecorded sounds"),
			_s("Use high-quality pre-recorded sounds instead of pc speaker emulation"),
			"prerecorded_sounds",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_EXTENDED_TIMER,
		{
			_s("Extended timer"),
			_s("Start the game timer at 99:59:59"),
			"extended_timer",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_AUTOMATIC_DRILLING,
		{
			_s("Automatic drilling"),
			_s("Allow to successfully drill in any part of the area in Driller"),
			"automatic_drilling",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_DISABLE_DEMO_MODE,
		{
			_s("Disable demo mode"),
			_s("Never activate demo mode"),
			"disable_demo_mode",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_DISABLE_SENSORS,
		{
			_s("Disable sensors"),
			_s("Sensors will not shoot the player"),
			"disable_sensors",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_DISABLE_SENSORS,
		{
			_s("Disable falling"),
			_s("Player cannot fall over edges"),
			"disable_falling",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_INVERT_Y,
		{
			_s("Invert Y-axis on mouse"),
			_s("Use alternative camera controls"),
			"invert_y",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_AUTHENTIC_GRAPHICS,
		{
			_s("Authentic graphics"),
			_s("Keep graphics as close as possible to the original"),
			"authentic_graphics",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_TRAVEL_ROCK,
		{
			_s("Enable rock travel"),
			_s("Enable traveling using a rock shoot at start"),
			"rock_travel",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_MODERN_MOVEMENT,
		{
			_s("Smoother movement"),
			_s("Use smoother movements instead of discrete steps"),
			"smooth_movement",
			true,
			0,
			0
		}
	},
	{
		GAMEOPTION_WASD_CONTROLS,
		{
			// I18N: Use modern FPS-style controls: WASD for movement, Shift to run
			_s("WASD controls"),
			_s("Use WASD keys for movement and Shift to run"),
			"wasd_controls",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_WASD_CONTROLS,
		{ _s("Modern Controls"), _s("WASD movement, E to interact, hold Shift to run and Ctrl to crawl"),
		  "modern_controls", false, 0, 0 }
	},
	{
		GAMEOPTION_INVERT_Y,
		{ _s("Inverted Mouse Y"), _s("Mouse up looks down. Disable for mouse up to look up."),
		  "castle_inverted_mouse_y", true, 0, 0 }
	},
	{
		GAMEOPTION_OPL_MUSIC,
		{
			// I18N: Enable background music using AdLib/OPL2 FM synthesis
			_s("Backported music from C64 releases (AdLib)"),
			_s("Enable background music ported from the C64 version using AdLib FM synthesis"),
			"opl_music",
			false,
			0,
			0
		}
	},
	{
		GAMEOPTION_AY_MUSIC,
		{
			// I18N: Enable background music using AY chip emulation
			_s("Backported music from C64 releases"),
			_s("Enable background music ported from the C64 version"),
			"ay_music",
			false,
			0,
			0
		}
	},
	// Castle Master uses CE's gated Cheats tab; other Freescape titles retain their options.
	{ GAMEOPTION_DISABLE_SENSORS,
	  { _s("Disable sensors"), _s("Spirits will not attack the player"),
	    "disable_sensors", false, 0, 0, kExtraGuiOptionFlagCheat } },
	{ GAMEOPTION_DISABLE_FALLING,
	  { _s("Disable falling"), _s("Prevent damage from falling over edges"),
	    "disable_falling", false, 0, 0, kExtraGuiOptionFlagCheat } },
	{ GAMEOPTION_TRAVEL_ROCK,
	  { _s("Enable rock travel"), _s("Enable traveling using a rock thrown at the start"),
	    "rock_travel", false, 0, 0, kExtraGuiOptionFlagCheat } },
	AD_EXTRA_GUI_OPTIONS_TERMINATOR
};

class FreescapeMetaEngine : public AdvancedMetaEngine<ADGameDescription> {
public:
	const char *getName() const override {
		return "freescape";
	}

	const ADExtraGuiOptionsMap *getAdvancedExtraGuiOptions() const override {
		return optionsList;
	}

	Common::Error createInstance(OSystem *syst, Engine **engine, const ADGameDescription *gd) const override;
	void getSavegameThumbnail(Graphics::Surface &thumb) override;
	Common::KeymapArray initKeymaps(const char *target) const override;
	bool hasFeatureForTarget(MetaEngineFeature f, const char *target) const override;
	SaveStateDescriptor querySaveMetaInfos(const char *target, int slot) const override;
	SaveStateList listSaves(const char *target) const override;
	SaveStateList listSaves(const char *target, bool saveMode) const override;
	Common::String getSavegameFile(int slot, const char *target = nullptr) const override;
	int getAutosaveSlot() const override;
	bool isSaveSlotAllowed(const char *target, int slot) const override;
	bool isAdvancedExtraGuiOptionAllowedForTarget(const Common::String &target, const ADExtraGuiOptionsMap &entry) const override;
	Common::StringArray controlOptionKeys(const Common::String &target, bool cheats = false) const {
		Common::StringArray keys;
		for (const auto &option : cheats ? getCheatExtraGuiOptions(target) : getRegularExtraGuiOptions(target))
			keys.push_back(option.configOption);
		return keys;
	}

private:
	mutable Common::String _loadTarget;
	mutable Common::StringArray _loadFiles;
};

Common::StringArray Freescape::castleControlOptionKeys(const Common::String &target, bool cheats) {
	return static_cast<const FreescapeMetaEngine *>(g_engine->getMetaEngine())->controlOptionKeys(target, cheats);
}

static bool usesCastleSessions(const char *target) {
	if (!target)
		return false;
	const Common::String game = ConfMan.get("gameid", target);
	return game == "castlemaster" || game == "castlemaster2";
}

bool FreescapeMetaEngine::isAdvancedExtraGuiOptionAllowedForTarget(const Common::String &target, const ADExtraGuiOptionsMap &entry) const {
	const Common::Platform platform = Common::parsePlatform(ConfMan.get("platform", target));
	const bool castle = ConfMan.get("gameid", target) == "castlemaster" &&
		(platform == Common::kPlatformDOS || platform == Common::kPlatformZX);
	const Common::String key = entry.option.configOption;
	const bool castleMaster = ConfMan.get("gameid", target) == "castlemaster";
	if (castleMaster && (key == "extended_timer" || key == "disable_demo_mode"))
		return false;
	if (key == "disable_sensors" || key == "disable_falling" || key == "rock_travel")
		return bool(entry.option.flags & kExtraGuiOptionFlagCheat) == castleMaster;

	if (key == "modern_controls" || key == "castle_inverted_mouse_y") {
		if (castle) {
			// Carry explicit older preferences forward without reversing their meaning.
			const auto *domain = ConfMan.getDomain(target);
			const char *oldKey = key == "modern_controls" ? "wasd_controls" : "invert_y";
			if (domain && !domain->contains(key) && domain->contains(oldKey))
				ConfMan.setBool(key, key == "modern_controls" ? ConfMan.getBool(oldKey, target) : !ConfMan.getBool(oldKey, target), target);
		}
		return castle;
	}
	if (castle && (key == "wasd_controls" || key == "invert_y"))
		return false;
	return true;
}

static Common::String castleSessionPrefix(const char *target, const Common::String &session) {
	if (session.empty())
		return Common::String(target) + "-ce-untracked";
	Common::MemoryReadStream id((const byte *)session.c_str(), session.size());
	return Common::String(target) + "-ce-" + Common::computeStreamMD5AsString(id);
}

int FreescapeMetaEngine::getAutosaveSlot() const {
	return usesCastleSessions(ConfMan.getActiveDomainName().c_str()) ? Freescape::kCastleAutosaveSlot : -1;
}

bool FreescapeMetaEngine::isSaveSlotAllowed(const char *target, int slot) const {
	return usesCastleSessions(target) ? slot >= 1 && slot <= getMaximumSaveSlot() : AdvancedMetaEngine::isSaveSlotAllowed(target, slot);
}

bool FreescapeMetaEngine::hasFeatureForTarget(MetaEngineFeature f, const char *target) const {
	if (f == kSavesUseCompactLoadList && usesCastleSessions(target))
		return true;
	return AdvancedMetaEngine::hasFeatureForTarget(f, target);
}

Common::String FreescapeMetaEngine::getSavegameFile(int slot, const char *target) const {
	if (!usesCastleSessions(target))
		return AdvancedMetaEngine::getSavegameFile(slot, target);
	if (slot == kSavegameFilePattern)
		return Common::String(target) + "*.###";
	// Load rows identify files, independently of the currently active session.
	// Retain this mapping until the chooser explicitly refreshes its list.
	if (slot >= 1000) {
		if (_loadTarget != target)
			listSaves(target, false);
		return uint(slot - 1000) < _loadFiles.size() ? _loadFiles[slot - 1000] : Common::String();
	}
	if (slot < 0 || (slot > getMaximumSaveSlot() && slot != Freescape::kCastleLegacyAutosaveSlot))
		return Common::String();
	const Common::String session = Common::CEAchievements().getCurrentPlaythroughForTarget(target);
	const Common::String bank = Common::String::format("%s.%03d", castleSessionPrefix(target, session).c_str(), slot);
	// Slot 0 used to hold manual saves. A distinct filename preserves every
	// old .000 save and .999 autosave, including their session sidecars. Both
	// remain loadable through file handles; new manual saves use slots 1..99.
	if (slot == Freescape::kCastleAutosaveSlot)
		return castleSessionPrefix(target, session) + "-autosave.000";
	if (g_system->getSavefileManager()->exists(bank))
		return bank;
	// Existing saves retain their names and ownership. Only reuse one when it
	// belongs to the current session (including the legacy untracked case).
	const Common::String legacy = AdvancedMetaEngine::getSavegameFile(slot, target);
	if (g_system->getSavefileManager()->exists(legacy) &&
	    Common::CEAchievements().getSavePlaythroughForFile(legacy) == session)
		return legacy;
	return session.empty() && !g_system->getSavefileManager()->exists(legacy) ? legacy : bank;
}

SaveStateDescriptor FreescapeMetaEngine::querySaveMetaInfos(const char *target, int slot) const {
	SaveStateDescriptor desc = AdvancedMetaEngine::querySaveMetaInfos(target, slot);
	if (usesCastleSessions(target) && (slot == Freescape::kCastleAutosaveSlot || desc.isAutosave())) {
		const bool occupied = desc.isValid();
		if (!occupied) {
			desc = SaveStateDescriptor(this, slot, "Autosave");
			desc.setAutosave(true);
		}
		desc.setWriteProtectedFlag(true);
		desc.setDeletableFlag(occupied);
	}
	if (usesCastleSessions(target) && slot >= 1000 && desc.isValid()) {
		const Common::String file = getSavegameFile(slot, target);
		if (file.size() >= 4 && file[file.size() - 4] == '.')
			desc.setDisplaySaveSlot(atoi(file.c_str() + file.size() - 3));
	}
	return desc;
}

SaveStateList FreescapeMetaEngine::listSaves(const char *target) const {
	return usesCastleSessions(target) ? listSaves(target, false) : AdvancedMetaEngine::listSaves(target);
}

SaveStateList FreescapeMetaEngine::listSaves(const char *target, bool saveMode) const {
	if (!usesCastleSessions(target))
		return AdvancedMetaEngine::listSaves(target, saveMode);
	SaveStateList saves;
	if (saveMode) {
		for (int slot = 1; slot <= getMaximumSaveSlot(); ++slot) {
			SaveStateDescriptor desc = querySaveMetaInfos(target, slot);
			if (desc.isValid())
				saves.push_back(desc);
		}
		return saves;
	}
	_loadTarget = target;
	_loadFiles = g_system->getSavefileManager()->listSavefiles(AdvancedMetaEngine::getSavegameFile(kSavegameFilePattern, target));
	Common::StringArray bankFiles = g_system->getSavefileManager()->listSavefiles(Common::String(target) + "-ce-*.###");
	for (const auto &file : bankFiles)
		_loadFiles.push_back(file);
	Common::sort(_loadFiles.begin(), _loadFiles.end());
	for (uint i = 0; i < _loadFiles.size(); ++i) {
		SaveStateDescriptor desc = querySaveMetaInfos(target, 1000 + i);
		if (desc.isValid())
			saves.push_back(desc);
	}
	return saves;
}

Common::Error FreescapeMetaEngine::createInstance(OSystem *syst, Engine **engine, const ADGameDescription *gd) const {
	if (Common::String(gd->gameId) == "driller" || Common::String(gd->gameId) == "spacestationoblivion") {
		*engine = (Engine *)new Freescape::DrillerEngine(syst, gd);
	} else if (Common::String(gd->gameId) == "darkside") {
		*engine = (Engine *)new Freescape::DarkEngine(syst, gd);
	} else if (Common::String(gd->gameId) == "totaleclipse" || Common::String(gd->gameId) == "totaleclipse2") {
		*engine = (Engine *)new Freescape::EclipseEngine(syst, gd);
	} else if (Common::String(gd->gameId) == "castlemaster" || Common::String(gd->gameId) == "castlemaster2") {
		*engine = (Engine *)new Freescape::CastleEngine(syst, gd);
	} else if (Common::String(gd->gameId) == "3dkit") {
		if (gd->platform == Common::kPlatformAmstradCPC || gd->platform == Common::kPlatformZX || gd->platform == Common::kPlatformC64)
			*engine = new Freescape::Kit8Engine(syst, gd);
		else
			*engine = new Freescape::KitEngine(syst, gd);
	} else
		*engine = new Freescape::FreescapeEngine(syst, gd);

	return Common::kNoError;
}

Common::KeymapArray FreescapeMetaEngine::initKeymaps(const char *target) const {
	using namespace Freescape;

	FreescapeEngine *engine = (Freescape::FreescapeEngine *)g_engine;
	Common::Keymap *engineKeyMap = new Common::Keymap(Common::Keymap::kKeymapTypeGame, "freescape", "Freescape game");
	Common::Keymap *infoScreenKeyMap = new Common::Keymap(Common::Keymap::kKeymapTypeGame, "infoscreen-keymap", "Information screen keymapping");

	if (engine)
		engine->initKeymaps(engineKeyMap, infoScreenKeyMap, target);

	Common::KeymapArray keymaps(2);
	keymaps[0] = engineKeyMap;
	keymaps[1] = infoScreenKeyMap;

	return keymaps;
}

void FreescapeMetaEngine::getSavegameThumbnail(Graphics::Surface &thumb) {
	Freescape::FreescapeEngine *engine = (Freescape::FreescapeEngine *)g_engine;
	assert(engine->_savedScreen);
	Graphics::Surface *scaledSavedScreen = engine->_savedScreen->scale(kThumbnailWidth, kThumbnailHeight2);
	assert(scaledSavedScreen);
	thumb.copyFrom(*scaledSavedScreen);

	scaledSavedScreen->free();
	delete scaledSavedScreen;
}

namespace Freescape {

bool FreescapeEngine::isDemo() const {
	return (bool)(_gameDescription->flags & ADGF_DEMO);
}

} // namespace Freescape

#if PLUGIN_ENABLED_DYNAMIC(FREESCAPE)
REGISTER_PLUGIN_DYNAMIC(FREESCAPE, PLUGIN_TYPE_ENGINE, FreescapeMetaEngine);
#else
REGISTER_PLUGIN_STATIC(FREESCAPE, PLUGIN_TYPE_ENGINE, FreescapeMetaEngine);
#endif
