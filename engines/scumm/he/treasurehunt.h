/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SCUMM_HE_TREASUREHUNT_H
#define SCUMM_HE_TREASUREHUNT_H

#include "scumm/he/intern_he.h"
#include "common/array.h"

namespace Scumm {

/** Complete-installation host integration; original game save files stay compatible. */
class ScummEngineTreasureHunt : public ScummEngine_v99he {
public:
	ScummEngineTreasureHunt(OSystem *syst, const DetectorResult &dr);
	bool canSaveGameStateCurrently(Common::U32String *msg = nullptr) override;
	bool canSaveAutosaveCurrently() override;
	bool canLoadGameStateCurrently(Common::U32String *msg = nullptr) override;
	Common::Error saveGameState(int slot, const Common::String &description, bool autosave = false) override;
	Common::Error loadGameState(int slot) override;
	Common::JSONValue *testCLIState() override;
	Common::JSONValue *testCLICommand(Common::JSONValue &request) override;
	void noteConfigWrite(const char *section, const char *option, const char *value);
	static int savedDisc(const Common::String &target, int slot, bool *autosave = nullptr);
	static int preferredDisc(const Common::String &target);

protected:
	void scummLoop(int delta) override;
	void quitGameFromScript() override;
	bool loadState(int slot, bool compat, Common::String &fileName) override;
	Common::SeekableWriteStream *openSaveFileForWriting(int slot, bool compat, Common::String &fileName) override;
	Common::SeekableReadStream *openSaveFileForReading(int slot, bool compat, Common::String &fileName) override;

private:
	struct NativeFile {
		bool present = false;
		Common::Array<byte> data;
	};
	struct SaveBundle {
		int disc = 0;
		bool autosave = false;
		Common::String player;
		NativeFile files[5];
	};
	int _disc;
	int _requestedDisc = 0;
	int _pendingHunt = 0;
	int _pendingDestination = 0;
	bool _transitionPending = false;
	bool _savingAutosave = false;
	bool _handoffStarting = false;
	bool _lastLoadFailed = false;
	bool _lastHandoffFailed = false;
	Common::Array<byte> _restoreImage;
	int _restoreSlot = -1;
	Common::String _testFault;
	int _testFaultAfter = 0;
	uint _testFaultsConsumed = 0;
	Common::String _requestedPlayer;

	Common::String playerName();
	void rememberProgress(int disc, const Common::String &player);
	bool queueHandoff(int disc, int slot, const Common::String &player);
	bool collectBundle(SaveBundle &bundle);
	bool restoreBundle(const SaveBundle &bundle, SaveBundle *previous = nullptr);
	bool takeTestFault(const char *phase);
	static bool readBundle(Common::SeekableReadStream &stream, SaveBundle &bundle);
	static void writeBundle(Common::SeekableWriteStream &stream, const SaveBundle &bundle);
	static bool validPlayer(const Common::String &player);
};

} // namespace Scumm

#endif
