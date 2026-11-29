/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "scene_state.h"
#include "native_archive.h"
#include <map>
#include <algorithm>
namespace Snatcher {
namespace {
uint64_t stamp(const std::vector<uint8_t> &b) {
	uint64_t h = UINT64_C(14695981039346656037);
	for (uint8_t v : b)
		h = (h ^ v) * UINT64_C(1099511628211);
	return h;
}
void layout(NativeArchive &a, SceneLayout &s) {
	a.number(s.width);
	a.number(s.height);
	a.number(s.columns);
	a.number(s.rows);
	for (unsigned i = 0; i < 2; ++i) {
		a.number(s.planeAllocation[i]);
		a.field(s.sourceX[i]);
		a.field(s.sourceY[i]);
		a.flag(s.planeEnabled[i]);
	}
	a.flag(s.displayEnabled);
	a.field(s.backdrop);
	for (unsigned i = 0; i < 2; ++i)
		if (s.sourceX[i] < -65536 || s.sourceX[i] > 65535 || s.sourceY[i] < -65536 || s.sourceY[i] > 65535)
			a.ok = false;
	uint32_t n = uint32_t(s.viewBands.size());
	a.field(n);
	if (n > 256) {
		a.ok = false;
		return;
	}
	if (a.reading)
		s.viewBands.resize(n);
	for (auto &b : s.viewBands) {
		a.number(b.firstRow);
		for (unsigned i = 0; i < 2; ++i) {
			a.field(b.sourceX[i]);
			a.field(b.sourceY[i]);
		}
		a.flag(b.displayEnabled);
		for (unsigned i = 0; i < 2; ++i)
			if (b.sourceX[i] < -65536 || b.sourceX[i] > 65535 || b.sourceY[i] < -65536 || b.sourceY[i] > 65535)
				a.ok = false;
	}
}
void initial(NativeArchive &a, ActorInitializer &s) {
	a.number(s.actorIndex);
	a.field(s.flags);
	a.field(s.x);
	a.field(s.y);
	a.number(s.frameTableOffset);
	a.number(s.sequenceOffset);
}
void piece(NativeArchive &a, PlacedPiece &s) {
	a.field(s.x);
	a.field(s.y);
	a.number(s.width);
	a.number(s.height);
	a.field(s.attributes);
}
void dialogueLayout(NativeArchive &a, DialogueLayout &s) {
	a.field(s.top);
	a.field(s.variant);
	a.flag(s.established);
	a.flag(s.fixedWidth);
	a.flag(s.substitutionKnown);
	a.field(s.substitution);
	if (s.top > 9 || s.variant > 2 || (s.substitutionKnown && s.substitution > 5))
		a.ok = false;
}
void paletteEffect(NativeArchive &a, PaletteEffect &s) {
	a.field(s.type);
	a.field(s.delay);
	a.field(s.byteOffset);
	a.field(s.countMinusOne);
	a.flag(s.replaceCycling);
	uint32_t n = uint32_t(s.frames.size());
	a.field(n);
	if (n > 64) {
		a.ok = false;
		return;
	}
	if (a.reading)
		s.frames.resize(n);
	for (auto &row : s.frames)
		a.vector(row, 128);
	if (s.type > 10 || (s.byteOffset & 1) || unsigned(s.byteOffset) / 2 + s.countMinusOne + 1 > 128)
		a.ok = false;
}
} // namespace
void SceneStateCodec::archiveLayout(NativeArchive &a, SceneLayout &s) { layout(a, s); }
bool SceneStateCodec::renderer(NativeArchive &a, SceneRenderer &r, std::string &error) {
	a.vector(r._patterns._patterns, 65536);
	a.flags(r._patterns._present, 2048);
	for (unsigned i = 0; i < 2; ++i) {
		a.vector(r._maps[i], 32768);
		a.flags(r._known[i], 32768);
	}
	a.vector(r._palette, 128);
	layout(a, r._layout);
	a.flag(r._configured);
	a.flag(r._paletteKnown);
	if (r._patterns._patterns.size() != 65536 || r._patterns._present.size() != 2048 || r._maps[0].size() != 4096 || r._maps[1].size() != 4096 || r._known[0].size() != 4096 || r._known[1].size() != 4096)
		a.ok = false;
	if (a.reading && r._configured) {
		SceneRenderer validate;
		if (!validate.configure(r._layout, error))
			a.ok = false;
	}
	return a.ok;
}
namespace {
void transfer(NativeArchive &a, GraphicsTransfer &t) {
	a.number(t.recordOffset);
	a.number(t.sourceOffset);
	a.number(t.encodedEnd);
	a.field(t.destination);
	a.field(t.delay);
	a.vector(t.decoded, 65536);
	a.flags(t.knownBytes, 65536);
	if (t.decoded.size() > 65536u - t.destination || (!t.knownBytes.empty() && t.knownBytes.size() != t.decoded.size()))
		a.ok = false;
}
void transfers(NativeArchive &a, std::vector<GraphicsTransfer> &ts) {
	uint32_t n = uint32_t(ts.size());
	a.field(n);
	if (n > 4096) {
		a.ok = false;
		return;
	}
	if (a.reading)
		ts.resize(n);
	for (auto &t : ts)
		transfer(a, t);
}
void graphicsTask(NativeArchive &a, SceneGraphicsTask &t) {
	a.field(t.flags);
	a.field(t.progress);
	a.number(t.record);
	transfers(a, t.transfers);
	a.vector(t.stagingOffsets, 4096);
	a.vector(t.copyLengths, 4096);
	uint32_t n = uint32_t(t.stagingSources.size());
	a.field(n);
	if (n > 4096) {
		a.ok = false;
		return;
	}
	if (a.reading)
		t.stagingSources.resize(n);
	for (auto &b : t.stagingSources)
		a.vector(b, 8192);
	if (t.flags) {
		unsigned kind = t.flags & 15;
		if (kind < 1 || kind > 5 || t.transfers.empty() || t.record >= t.transfers.size() || t.progress > 64 || t.stagingOffsets.size() != t.transfers.size() || t.copyLengths.size() != t.transfers.size() || t.stagingSources.size() != t.transfers.size())
			a.ok = false;
		for (unsigned i = 0; i < t.stagingOffsets.size() && i < t.copyLengths.size(); ++i)
			if (t.stagingOffsets[i] > 8192 || t.copyLengths[i] > 8192 - t.stagingOffsets[i])
				a.ok = false;
	} else if (t.progress || t.record || !t.transfers.empty() || !t.stagingOffsets.empty() || !t.copyLengths.empty() || !t.stagingSources.empty())
		a.ok = false;
}
} // namespace
bool SceneStateCodec::scene(NativeArchive &a, SceneRuntime &s, SceneStateSource *source, std::string &error, bool activeOwners) {
	uint32_t magic = activeOwners ? 0x534e5355 : 0x534e5354;
	a.field(magic);
	bool activeState = magic == 0x534e5355;
	bool fullPlanePublicationState = magic == 0x534e5354 || activeState;
	bool scrollPublicationState = magic == 0x534e5353 || fullPlanePublicationState;
	bool fontModeState = magic == 0x534e5352 || scrollPublicationState;
	bool fontClearState = magic == 0x534e5351 || fontModeState;
	bool copyState = magic == 0x534e5350 || fontClearState;
	bool menuTaskState = magic == 0x534e534f || copyState;
	bool submissionState = magic == 0x534e534e || menuTaskState;
	bool rowHistory = magic == 0x534e534d || submissionState;
	bool layerState = magic == 0x534e534c || rowHistory;
	bool freezeState = magic == 0x534e534b || layerState;
	bool phoneFrameState = magic == 0x534e534a || freezeState;
	bool environmentalState = magic == 0x534e5349 || phoneFrameState;
	bool displayedState = magic == 0x534e5348 || environmentalState;
	bool clearedState = magic == 0x534e5347 || displayedState;
	bool legacy = magic == 0x534e5343;
	bool phoneState = magic == 0x534e5346 || clearedState;
	bool actorPhase = magic == 0x534e5345 || phoneState;
	if (!legacy && magic != 0x534e5344 && !actorPhase)
		a.ok = false;
	a.field(s._saveResource);
	a.number(s._saveScene);
	uint64_t assetStamp = 0;
	std::vector<uint8_t> current;
	std::map<uint16_t, std::shared_ptr<const std::vector<uint8_t>>> resourceCache;
	std::map<uint16_t, uint64_t> identityCache;
	if (a.reading) {
		if (!source)
			return false;
		if (s._saveResource != 0xffff) {
			if (s._saveResource >= 97 || !source->loadSceneResource(s._saveResource, current, error))
				return false;
		}
		assetStamp = stamp(current);
		if (s._saveResource != 0xffff) {
			resourceCache[s._saveResource].reset(new std::vector<uint8_t>(current));
			identityCache[s._saveResource] = assetStamp;
		}
	}
	// Active-owner archives retain in-flight handoffs. Stable legacy archives
	// keep their literal original boundary and acquire no inferred clear history.
	else {
		if (!activeOwners && (s._saveResource >= 97 || s._pendingDialogueView || s.graphicsServiceBusy() || s.pendingGraphicsTasks() || s._resourceChangePending || s._pendingGameLayout || !s._effects.empty() || !s._musicCommands.empty() || s._visualBusy)) {
			error = "Stable scene save requires completed presentation owners";
			return false;
		}
		if (s._saveResource != 0xffff && (!s._assets.terminated || s._saveResource >= 97)) {
			error = "scene source identity unavailable";
			return false;
		}
	}
	// Current asset bytes are reloaded; actor source stamps below independently bind
	// every retained resource, including actors surviving a location transition.
	uint64_t savedAssetStamp = s._saveStamp;
	a.field(savedAssetStamp);
	if (a.reading) {
		if (s._saveResource != 0xffff && assetStamp != savedAssetStamp) {
			error = "scene asset source stamp mismatch";
			return false;
		}
		s._saveStamp = savedAssetStamp;
	}
	if (a.reading && s._saveResource != 0xffff && parseSceneAssets(current.data(), current.size(), s._saveScene, 16 * 1024 * 1024, s._assets, error) != kSceneAssetsReady)
		return false;
	a.flag(s._animationClock.clockKnown);
	a.flag(s._animationClock.captureKnown);
	a.field(s._animationClock.sourceTicks);
	a.field(s._animationClock.captured);
	for (unsigned i = 0; i < 64; ++i) {
		ActorControlState &c = s._actors._actors[i];
		a.flag(c.active);
		a.flag(c.reserved);
		a.field(c.flags);
		a.field(c.completionFlags);
		if (actorPhase)
			a.field(c.phase);
		a.field(c.recordIndex);
		a.field(c.remaining);
		a.number(c.parent);
		a.number(c.head);
		a.number(c.next);
		if (c.parent >= 64 || c.head >= 64 || c.next >= 64)
			a.ok = false;
		SceneRuntime::ActorSlot &t = s._slots[i];
		a.flag(t.owned);
		if (clearedState)
			a.flag(t.clearedKnown);
		else if (a.reading)
			t.clearedKnown = false;
		if (t.clearedKnown && (t.owned || c.active || c.reserved))
			a.ok = false;
		if (!t.owned) {
			if (c.active)
				a.ok = false;
			continue;
		}
		a.flag(t.frameKnown);
		a.flag(t.systemSource);
		a.field(t.cdDeadline);
		a.field(t.cadenceMask);
		a.flag(t.catchUp);
		a.field(t.resource);
		a.number(t.frame);
		initial(a, t.initializer);
		for (unsigned j = 0; j < 2; ++j) {
			a.field(t.baseVelocity[j]);
			a.field(t.effectiveVelocity[j]);
		}
		uint64_t expected = a.reading ? 0 : stamp(*t.data);
		a.field(expected);
		if (a.reading) {
			if ((t.systemSource && t.resource != 0xffff) || (!t.systemSource && t.resource >= 97)) {
				error = "actor source resource identity outside native domain";
				return false;
			}
			auto found = resourceCache.find(t.resource);
			if (found == resourceCache.end()) {
				std::vector<uint8_t> bytes;
				if (!(t.systemSource ? source->loadSystemResource(bytes, error) : source->loadSceneResource(t.resource, bytes, error)))
					return false;
				identityCache[t.resource] = stamp(bytes);
				found = resourceCache.emplace(t.resource, std::shared_ptr<const std::vector<uint8_t>>(new std::vector<uint8_t>(bytes))).first;
			}
			if (identityCache[t.resource] != expected) {
				error = "actor resource source stamp mismatch";
				return false;
			}
			t.data = found->second;
			t.player._resource = *t.data;
		}
		AnimationPlayer &p = t.player;
		a.number(p._sequence);
		a.flag(p._first);
		a.flag(p._paused);
		a.flag(p._halted);
		a.flag(p._blocked);
		a.field(p._repeat);
		a.number(p._completionMarkers);
		AnimationState &q = p._state;
		a.flag(q.active);
		a.flag(q.hidden);
		a.number(q.frameIndex);
		a.number(q.recordIndex);
		a.field(q.remaining);
		a.field(q.styleWord);
		a.field(q.paletteOverride);
		a.field(q.x16);
		a.field(q.y16);
		a.field(q.velocityX16);
		a.field(q.velocityY16);
		if (p._halted || !p._scrollRequests.empty() || t.initializer.actorIndex != i || p._sequence > p._resource.size() || p._resource.size() - p._sequence < 4 || (!p._first && (q.recordIndex >= 65536 || (q.recordIndex != 0xffff && size_t(q.recordIndex) >= (p._resource.size() - p._sequence) / 4))) || t.initializer.frameTableOffset >= p._resource.size())
			a.ok = false;
	}
	a.vector(s._palettes._colors, 128);
	a.flag(s._palettes._paused);
	for (auto &slot : s._palettes._slots) {
		paletteEffect(a, slot.effect);
		a.field(slot.wait);
		a.field(slot.updates);
		a.number(slot.frame);
		if (slot.effect.type) {
			PaletteController validator;
			std::string detail;
			if (!validator.enqueue(slot.effect, detail) || ((slot.effect.type == 1 || slot.effect.type == 6) && slot.frame >= slot.effect.frames.size()))
				a.ok = false;
		}
	}
	ScrollSnapshot &scroll = s._scroll._state;
	for (unsigned i = 0; i < 2; ++i) {
		ScrollPoint *points[] = {&scroll.positions[i], &scroll.velocities[i], &scroll.pending[i]};
		for (auto p : points) {
			a.field(p->x16);
			a.field(p->y16);
		}
	}
	uint8_t scrollMode = uint8_t(scroll.nextMode);
	a.field(scrollMode);
	if (scrollMode > 1)
		a.ok = false;
	scroll.nextMode = ScrollUpdateMode(scrollMode);
	a.flag(scroll.paused);
	SceneRenderer &r = s._renderer;
	a.vector(r._patterns._patterns, 65536);
	a.flags(r._patterns._present, 2048);
	for (unsigned i = 0; i < 2; ++i) {
		a.vector(r._maps[i], 32768);
		a.flags(r._known[i], 32768);
	}
	a.vector(r._palette, 128);
	layout(a, r._layout);
	a.flag(r._configured);
	a.flag(r._paletteKnown);
	if (r._patterns._patterns.size() != 65536 || r._patterns._present.size() != 2048 || r._maps[0].size() != 4096 || r._maps[1].size() != 4096 || r._known[0].size() != 4096 || r._known[1].size() != 4096 || (r._paletteKnown && r._palette.size() < 64))
		a.ok = false;
	for (unsigned i = 0; i < 4; ++i) {
		a.vector(s._graphicsTasks._buffers[i], 65536);
		a.flags(s._graphicsTasks._known[i], 65536);
		a.vector(s._graphicsTasks._zeroMask[i], 8192);
		if (s._graphicsTasks._buffers[i].size() != 8192 || s._graphicsTasks._known[i].size() != 8192 || s._graphicsTasks._zeroMask[i].size() != 8192)
			a.ok = false;
	}
	a.vector(s._graphicsTasks._dissolve, 16);
	if (!s._graphicsTasks._dissolve.empty()) {
		SceneGraphicsQueue validate;
		std::string detail;
		if (!validate.setDissolvePattern(s._graphicsTasks._dissolve.data(), s._graphicsTasks._dissolve.size(), detail))
			a.ok = false;
	}
	a.flags(s._knownColors, 128);
	a.flags(s._pendingKnownColors, 128);
	a.flags(s._visibleKnownColors, 128);
	a.vector(s._pendingColors, 128);
	a.vector(s._visibleColors, 128);
	uint32_t pieces = uint32_t(s._menuCursorPieces.size());
	a.field(pieces);
	if (pieces > 80) {
		a.ok = false;
		return false;
	}
	if (a.reading)
		s._menuCursorPieces.resize(pieces);
	for (auto &p : s._menuCursorPieces)
		piece(a, p);
	a.flag(s._menuCursorOwned);
	a.flag(s._visualBusy);
	a.field(s._visualThreshold);
	a.field(s._visualOrigin);
	a.field(s._visualCountdown);
	a.field(s._visualCommand);
	a.flag(s._visualKnown);
	dialogueLayout(a, s._dialogueLayout);
	layout(a, s._baseLayout);
	if (!legacy) {
		NativeLineScrollState line = s._lineScroll.state();
		a.field(line.version);
		a.field(line.mode);
		a.field(line.phase);
		a.flag(line.lineEnabled);
		a.flag(line.completed);
		a.flag(line.active);
		a.flag(line.counterKnown);
		a.field(line.lastGlobalCounter);
		a.field(line.publishedPrefix);
		for (auto &value : line.counters)
			a.field(value);
		for (auto &value : line.computed)
			a.field(value);
		for (auto &value : line.published)
			a.field(value);
		if (a.reading && !s._lineScroll.restore(line, error))
			return false;
	}
	if (phoneState) {
		auto &phone = s._phoneVisual;
		a.field(phone.mode);
		a.field(phone.tag);
		a.field(phone.phase);
		a.field(phone.basePhase);
		a.field(phone.offset);
		a.field(phone.baseOffset);
		a.field(phone.publishedPlaneBY);
		a.flag(phone.temporaryDialogue);
		if (!validatePhoneVisualState(phone, error))
			return false;
		if (phone.mode >= 0x1c && !displayedState) {
			error = "legacy phone view lacks displayed publication history";
			return false;
		}
	}
	a.number(s._transferChannel);
	a.number(s._pendingTransferChannel);
	a.flag(s._transferChannelKnown);
	a.flag(s._pendingTransferChannelKnown);
	a.flag(s._scrollEnabled);
	a.flag(s._cdClockKnown);
	a.field(s._cdClock);
	a.flag(s._cadenceKnown);
	a.field(s._cadenceMask);
	a.flag(s._paletteKnown);
	a.field(s._palettePublicationMode);
	a.field(s._pendingPalettePublication);
	a.flag(s._palettePublicationDirty);
	a.flag(s._paletteSuppressed);
	a.flag(s._paletteSuppressionKnown);
	a.flag(s._effectsSuppressed);
	a.flag(s._soundKnown);
	a.flag(s._musicSuppressed);
	a.flag(s._musicSuppressionKnown);
	a.flag(s._lastMusicKnown);
	a.field(s._lastMusicCommand);
	a.flag(s._lastSecondaryMusicKnown);
	a.field(s._lastSecondaryMusicCommand);
	a.flag(s._textPaletteRequested);
	a.flag(s._palettePosted);
	a.field(s._sceneFlags);
	a.flag(s._sceneFlagsKnown);
	a.flag(s._palettePostedKnown);
	a.flag(s._palettePolicyKnown);
	a.flag(s._freshPaletteRequested);
	a.flag(s._keepSecondaryPalette);
	a.flag(s._textPaletteKnown);
	a.flag(s._resourceChangePending);
	a.vector(s._textPalette, 8);
	a.number(s._paletteBank);
	a.number(s._currentActor);
	a.field(s._audioActivity);
	if (displayedState) {
		a.vector(s._displayedColors, 64);
		a.vector(s._frameDisplayColors, 64);
		a.vector(s._frameLowerColors, 48);
		a.vector(s._alternateColors, 64);
		a.flag(s._displayedHistoryKnown);
		a.flag(s._displayedDirty);
		a.flag(s._alternatePaletteActive);
		a.flag(s._computedPrimaryPosted);
		a.flag(s._pendingPrimaryPosted);
		a.field(s._pendingGameLayout);
		a.flag(s._gameLayoutsKnown);
		if (s._gameLayoutsKnown) {
			layout(a, s._tallGameLayout);
			layout(a, s._wideGameLayout);
		}
		if (s._displayedColors.size() != 64 || s._frameDisplayColors.size() != 64 || (!s._frameLowerColors.empty() && s._frameLowerColors.size() != 48) || (s._alternatePaletteActive ? s._alternateColors.size() != 64 : !s._alternateColors.empty()) || (!activeState && s._pendingGameLayout) || (!s._displayedHistoryKnown && (s._phoneVisual.mode >= 0x1c || !s._frameLowerColors.empty())))
			a.ok = false;
		for (const auto *colors : {&s._displayedColors, &s._frameDisplayColors, &s._frameLowerColors, &s._alternateColors})
			for (uint16_t color : *colors)
				if (color & 0xf111)
					a.ok = false;
		if (s._gameLayoutsKnown) {
			SceneRenderer validate;
			std::string detail;
			if (!validate.configure(s._tallGameLayout, detail) || !validate.configure(s._wideGameLayout, detail) || s._tallGameLayout.columns != 32 || s._tallGameLayout.rows != 64 || s._wideGameLayout.columns != 64 || s._wideGameLayout.rows != 32)
				a.ok = false;
		}
	} else if (a.reading) {
		// Legacy saves preserve their actual native renderer baseline, not an
		// invented original physical history. A real publication/reset rebinds it.
		s._displayedColors = r._palette.size() == 64 ? r._palette : std::vector<uint16_t>(64, 0);
		s._frameDisplayColors = s._displayedColors;
		s._frameLowerColors.clear();
		s._alternateColors.clear();
		s._displayedHistoryKnown = s._displayedDirty = s._alternatePaletteActive = s._computedPrimaryPosted = s._pendingPrimaryPosted = s._gameLayoutsKnown = false;
		s._pendingGameLayout = 0;
	}
	if (s._knownColors.size() != 128 || s._pendingKnownColors.size() != 128 || s._visibleKnownColors.size() != 128 || s._pendingColors.size() != 128 || s._visibleColors.size() != 128 || s._palettes._colors.size() != 128 || s._transferChannel > 3 || s._pendingTransferChannel > 3 || s._paletteBank > 64 || s._currentActor >= 64 || (!activeState && (s._visualBusy || s._resourceChangePending)) || ((s._textPaletteKnown || s._textPaletteRequested) && s._textPalette.size() != 8))
		a.ok = false;
	if (a.reading && a.ok) {
		PaletteController validate;
		if (!validate.setColors(s._palettes._colors, error) || !validate.setColors(s._pendingColors, error) || !validate.setColors(s._visibleColors, error))
			return false;
		s._trace = nullptr;
		s._random = nullptr;
		std::string detail;
		if (r._configured && !r.configure(r._layout, detail)) {
			error = detail;
			return false;
		}
		for (unsigned i = 0; i < 64; ++i) {
			std::vector<unsigned> descendants;
			if (!s.descendants(i, descendants, error))
				return false;
		}
	}
	if (environmentalState) {
		a.field(s._environmentMode);
		a.flag(s._environmentSubmissionKnown);
		bool authored = s._environmentTables.known;
		a.flag(authored);
		uint64_t tableStamp = s._environmentTables.sourceStamp;
		a.field(tableStamp);
		if (a.reading && authored) {
			auto found = resourceCache.find(0xffff);
			if (found == resourceCache.end()) {
				std::vector<uint8_t> sub;
				if (!source || !source->loadSystemResource(sub, error))
					return false;
				found = resourceCache.emplace(0xffff, std::shared_ptr<const std::vector<uint8_t>>(new std::vector<uint8_t>(sub))).first;
			}
			const auto &sub = *found->second;
			if (!s.loadEnvironmentTables(sub.data(), sub.size(), error))
				return false;
			if (s._environmentTables.sourceStamp != tableStamp) {
				error = "Environmental source identity mismatch";
				return false;
			}
		}
		if (s._environmentMode > 9 || (s._environmentMode && (!authored || !s._environmentSubmissionKnown)) || (!authored && tableStamp))
			a.ok = false;
		for (auto &slot : s._environmentState.previous) {
			a.flag(slot.known);
			if (slot.known) {
				piece(a, slot.piece);
				const auto &p = slot.piece;
				if (!p.width || !p.height || p.width > 32 || p.height > 32 || p.width % 8 || p.height % 8 || p.x < -65536 || p.x > 65535 || p.y < -65536 || p.y > 65535)
					a.ok = false;
			}
		}
		uint32_t count = uint32_t(s._environmentSubmission.size());
		a.field(count);
		if (count > 64) {
			a.ok = false;
			return false;
		}
		if (a.reading)
			s._environmentSubmission.resize(count);
		for (auto &p : s._environmentSubmission) {
			piece(a, p);
			if (!p.width || !p.height || p.width > 32 || p.height > 32 || p.width % 8 || p.height % 8 || p.x < -65536 || p.x > 65535 || p.y < -65536 || p.y > 65535)
				a.ok = false;
		}
		if (!s._environmentSubmissionKnown && count)
			a.ok = false;
	}
	if (phoneFrameState) {
		a.flag(s._pendingPhoneKnown);
		a.field(s._pendingPhoneRequest);
		auto &f = s._phoneFrame;
		a.flag(f.known);
		a.field(f.tag);
		a.field(f.program);
		a.field(f.upperBY);
		if ((!s._pendingPhoneKnown && s._pendingPhoneRequest) || (s._pendingPhoneKnown && !((s._pendingPhoneRequest >= 0x17 && s._pendingPhoneRequest <= 0x1d) || s._pendingPhoneRequest == 0xfe || s._pendingPhoneRequest == 0x0f)) || !validatePhoneFramePublication(f, error))
			a.ok = false;
	} else if (a.reading) {
		// SNSI and earlier preserve their literal stored base layout/RGB. They never
		// supplied this frame's prior publication program. A real beginFrame owns it.
		s._phoneFrame = PhoneFramePublication();
		s._pendingPhoneKnown = false;
		s._pendingPhoneRequest = 0;
	}
	if (freezeState) {
		a.flag(s._secondaryScrollFrozen);
		a.field(s._secondaryScrollMemo);
		if (s._secondaryScrollMemo && (layerState ? (s._secondaryScrollMemo < 3 || s._secondaryScrollMemo > 6) : (!s._lineScroll.state().active || s._secondaryScrollMemo != s._lineScroll.state().mode)))
			a.ok = false;
	} else if (a.reading) {
		s._secondaryScrollFrozen = false;
		s._secondaryScrollMemo = 0;
	}
	if (layerState) {
		a.flag(s._fullPlaneScrollOverride);
		a.flag(s._legacyLineComposition);
		a.flag(s._rowSamplingKnown);
		a.flag(s._frameLineSampling);
		a.field(s._pendingSecondaryMode);
		a.flag(s._pendingSamplingReset);
		a.field(s._tailRowsKnown);
		if (s._pendingSecondaryMode > 6 || (!s._rowSamplingKnown && s._tailRowsKnown))
			a.ok = false;
		for (auto &plane : s._rowX)
			for (auto &x : plane) {
				a.field(x);
				if (!s._rowSamplingKnown && x)
					a.ok = false;
			}
	} else if (a.reading) {
		s._fullPlaneScrollOverride = false;
		s._rowSamplingKnown = false;
		s._frameLineSampling = false;
		s._pendingSamplingReset = false;
		s._pendingSecondaryMode = s._tailRowsKnown = 0;
		for (auto &plane : s._rowX)
			for (auto &x : plane)
				x = 0;
		s._legacyLineComposition = s._lineScroll.state().active;
	}
	if (rowHistory) {
		a.flag(s._allRowsKnown);
		a.flag(s._legacyUnknownRows);
		if (s._allRowsKnown && (!s._rowSamplingKnown || s._legacyLineComposition || s._legacyUnknownRows))
			a.ok = false;
	} else if (a.reading) {
		s._allRowsKnown = false;
		s._legacyUnknownRows = true;
	}

	if (submissionState) {
		a.flag(s._displayedSubmissionKnown);
		uint32_t count = uint32_t(s._displayedSubmission.size());
		a.field(count);
		if (count > 64 || (!s._displayedSubmissionKnown && count)) {
			a.ok = false;
			return false;
		}
		if (a.reading)
			s._displayedSubmission.resize(count);
		for (auto &p : s._displayedSubmission) {
			piece(a, p);
			a.field(p.ownerActor);
			if (p.ownerActor > 64 || !p.width || !p.height || p.width > 32 || p.height > 32 || p.width % 8 || p.height % 8 || p.x < -65536 || p.x > 65535 || p.y < -65536 || p.y > 65535)
				a.ok = false;
		}
		for (auto &p : s._environmentSubmission) {
			a.field(p.ownerActor);
			if (p.ownerActor > 64)
				a.ok = false;
		}
	} else if (a.reading && a.ok) {
		// Historical archives describe their literal immediate rendering, not the
		// missing original submission age. Preserve that saved image on migration;
		// subsequent real Main/worker boundaries acquire the separate owners.
		if (s._environmentMode)
			s._displayedSubmission = s._environmentSubmission;
		else {
			std::vector<PlacedPiece> suffix;
			if (!s.collectPieces(s.currentRenderLayout(), s._displayedSubmission, suffix, error))
				return false;
			s._displayedSubmission.insert(s._displayedSubmission.end(), suffix.begin(), suffix.end());
			if (s._displayedSubmission.size() > 64)
				s._displayedSubmission.resize(64);
		}
		s._displayedSubmissionKnown = true;
	}
	if (menuTaskState) {
		a.flag(s._workerVisualBusy);
		a.flag(s._menuCursorPending);
		uint32_t count = uint32_t(s._menuCursorPendingPieces.size());
		a.field(count);
		if (count > 64 || (!s._menuCursorPending && count)) {
			a.ok = false;
			return false;
		}
		if (a.reading)
			s._menuCursorPendingPieces.resize(count);
		for (auto &p : s._menuCursorPendingPieces) {
			piece(a, p);
			if (!p.width || !p.height || p.width > 32 || p.height > 32 || p.width % 8 || p.height % 8)
				a.ok = false;
		}
	}
	if (copyState) {
		uint32_t count = uint32_t(s._graphicsCopies.size());
		a.field(count);
		if (count > 4096) {
			a.ok = false;
			return false;
		}
		if (a.reading)
			s._graphicsCopies.resize(count);
		for (auto &copy : s._graphicsCopies) {
			a.field(copy.channel);
			a.field(copy.offset);
			a.field(copy.count);
			a.field(copy.destination);
			a.vector(copy.bytes, 8192);
			GraphicsTransfer validate;
			if (!s._graphicsTasks.resolveCopy(copy, validate, error))
				a.ok = false;
		}
	}
	if (fontClearState)
		a.flag(s._fontClearPending);
	if (fontModeState) {
		a.flag(s._fontModeKnown);
		a.flag(s._fontFixedWidth);
		if (!s._fontModeKnown && s._fontFixedWidth)
			a.ok = false;
	}
	if (scrollPublicationState) {
		a.flag(s._scrollPublicationKnown);
		for (auto &y : s._frameScrollY) {
			a.field(y);
			if (!s._scrollPublicationKnown && y)
				a.ok = false;
		}
	}
	if (fullPlanePublicationState)
		a.flag(s._fullPlanePublicationEnabled);
	else if (a.reading)
		s._fullPlanePublicationEnabled = true;
	if (activeState) {
		a.field(s._pendingDialogueView);
		a.field(s._nameBlankPhase);
		a.flag(s._mainNameBlankPending);
		a.flag(s._transferCompletionPending);
		a.field(s._transferCopyOffset);
		if ((s._pendingDialogueView && s._pendingDialogueView != 0x0f && (s._pendingDialogueView < 0x14 || s._pendingDialogueView > 0x16)) || s._nameBlankPhase > 3)
			a.ok = false;
		transfers(a, s._pendingTransfers);
		if (s._pendingTransfers.empty() ? s._transferCopyOffset != 0 : s._transferCopyOffset >= s._pendingTransfers[0].decoded.size())
			a.ok = false;
		a.vector(s._effects, 4096);
		uint32_t n = uint32_t(s._musicCommands.size());
		a.field(n);
		if (n > 4096) {
			a.ok = false;
			return false;
		}
		if (a.reading)
			s._musicCommands.resize(n);
		for (auto &c : s._musicCommands) {
			a.field(c.command);
			a.flag(c.resetFade);
		}
		for (auto &task : s._graphicsTasks._slots)
			graphicsTask(a, task);
	}

	return a.ok;
}
bool SceneStateCodec::encode(const SceneRuntime &scene, NativeSaveSection &section, std::string &error, bool randomStateOwned, bool activeOwners) {
	error.clear();
	if (scene._random && !randomStateOwned) {
		error = "scene random owner has not been included in the save schema";
		return false;
	}
	SceneRuntime copy = scene;
	NativeArchive a(activeOwners ? 16 * 1024 * 1024 : 4 * 1024 * 1024);
	if (!SceneStateCodec::scene(a, copy, nullptr, error, activeOwners) || !a.finished() || a.bytes.size() > (activeOwners ? 16u : 1u) * 1024 * 1024) {
		if (error.empty())
			error = "native scene snapshot invalid or oversized";
		return false;
	}
	NativeSaveSection result(kSaveScene);
	result.required = true;
	result.bytes.swap(a.bytes);
	section = result;
	return true;
}
bool SceneStateCodec::decode(const NativeSaveSection &section, SceneStateSource &source, SceneRuntime &scene, std::string &error) {
	error.clear();
	if (section.id != kSaveScene || section.version != 1) {
		error = "unsupported native scene section";
		return false;
	}
	NativeArchive a(section.bytes, 16 * 1024 * 1024);
	SceneRuntime next;
	if (!SceneStateCodec::scene(a, next, &source, error) || !a.finished()) {
		if (error.empty())
			error = "invalid or truncated native scene state";
		return false;
	}
	scene = next;
	return true;
}
bool SceneStateCodec::dialogue(NativeArchive &a, DialogueWindow &w) {
	uint32_t magic = 0x534e4434;
	a.field(magic);
	bool pendingViews = magic == 0x534e4434;
	bool modeState = magic == 0x534e4433 || pendingViews;
	bool menuState = magic == 0x534e4432 || modeState;
	bool taskState = magic == 0x534e4431 || menuState;
	bool dirtyCanvas = magic == 0x534e445a || taskState;
	bool sharedCanvas = magic == 0x534e4459 || dirtyCanvas;
	bool legacy = magic == 0x534e4457;
	if (!legacy && magic != 0x534e4458 && !sharedCanvas)
		a.ok = false;
	dialogueLayout(a, w._layout);
	a.vector(w._source, 65536);
	a.vector(w._patterns, 8192);
	a.vector(w._names, 512);
	a.vector(w._stream, 1024);
	a.number(w._sourceBase);
	a.number(w._sourceCursor);
	a.number(w._streamCursor);
	a.number(w._revealed);
	a.flag(w._menu);
	a.number(w._menuSelection);
	if (!legacy)
		a.field(w._menuCount);
	a.field(w._speakerWord);
	a.field(w._speaker);
	a.field(w._bodyY);
	a.field(w._textColor);
	a.field(w._color);
	a.field(w._x);
	a.field(w._y);
	a.field(w._delay);
	a.field(w._remaining);
	a.field(w._promptOffset);
	a.field(w._promptRemaining);
	a.field(w._mode);
	a.flag(w._loaded);
	a.flag(w._active);
	a.flag(w._waiting);
	a.flag(w._finished);
	a.flag(w._textEnd);
	a.flag(w._streamActive);
	a.flag(w._nameStage);
	a.flag(w._lineBreak);
	a.flag(w._pause);
	a.flag(w._promptVisible);
	a.field(w._transition);
	if (sharedCanvas)
		a.flag(w._canvasFresh);
	else if (a.reading)
		w._canvasFresh = true;
	if (dirtyCanvas) {
		a.field(w._dirtyRows);
		a.flag(w._namesDirty);
		a.flag(w._clearCanvasPending);
		a.flag(w._promptNamesDirty);
	} else if (a.reading) {
		w._dirtyRows = 255;
		w._namesDirty = true;
		w._clearCanvasPending = w._promptNamesDirty = false;
	}
	if (taskState) {
		a.flag(w._taskOwned);
		a.field(w._taskPhase);
		a.flag(w._ackPending);
		a.flag(w._captionResetPending);
		a.flag(w._policyPending);
		a.flag(w._atlasPending);
		if (menuState) {
			a.flag(w._menuTask);
			a.flag(w._menuOpening);
			a.flag(w._menuCursorPending);
			a.field(w._menuPhase);
			a.vector(w._menuPrograms, 4096);
			a.number(w._menuProgramCursor);
			a.number(w._menuSelectionProgram);
			if (w._menuTask) {
				bool cursorBoundary = w._menuProgramCursor == 0, selectionBoundary = false;
				size_t start = 0;
				unsigned programs = 0;
				while (start < w._menuPrograms.size()) {
					if (start == w._menuSelectionProgram)
						selectionBoundary = true;
					if (start + 2 > w._menuPrograms.size() || w._menuPrograms[start] != 0xfc || w._menuPrograms[start + 1]) {
						a.ok = false;
						break;
					}
					size_t end = start;
					while (end < w._menuPrograms.size() && w._menuPrograms[end] != 0xff)
						++end;
					if (end == w._menuPrograms.size() || end - start > 64) {
						a.ok = false;
						break;
					}
					start = end + 1;
					if (start == w._menuProgramCursor)
						cursorBoundary = true;
					++programs;
				}
				if (!cursorBoundary || !selectionBoundary || programs < 2 || programs > 11 || (w._waiting && (w._menuPhase != 5 || w._streamActive || w._menuProgramCursor != w._menuPrograms.size())))
					a.ok = false;
			}
			if (w._menuPhase > 5 || w._menuProgramCursor > w._menuPrograms.size() || w._menuSelectionProgram > w._menuPrograms.size() || (w._menuTask && (!w._menu || w._taskOwned || w._taskPhase || w._ackPending || w._atlasPending)) || (!w._menuTask && (w._menuOpening || w._menuCursorPending || w._menuPhase || !w._menuPrograms.empty() || w._menuProgramCursor || w._menuSelectionProgram)))
				a.ok = false;
		}
		if (w._taskPhase > DialogueWindow::kTaskReopen || (!w._taskOwned && (w._taskPhase || w._ackPending || (!w._menuTask && (w._captionResetPending || w._policyPending || w._atlasPending)))) || (w._taskOwned && (w._menu || w._transition || w._waiting != (w._taskPhase == DialogueWindow::kTaskInput))) || (w._ackPending && (!w._waiting || w._taskPhase != DialogueWindow::kTaskInput)) || (w._taskOwned && w._streamActive && w._taskPhase != DialogueWindow::kTaskBody && w._taskPhase != DialogueWindow::kTaskReady))
			a.ok = false;
	}
	if (modeState) {
		a.flag(w._fontModePending);
		a.flag(w._fontModeBound);
	}
	if (dirtyCanvas && w._clearCanvasPending && (!w._canvasFresh || !w._namesDirty))
		a.ok = false;
	if (pendingViews) {
		a.queue(w._views, 32);
		for (auto v : w._views)
			if (v > kDialogueReopenView)
				a.ok = false;
	}
	if ((!legacy && w._menu && (!w._menuCount || w._menuCount > 8 || w._menuSelection >= w._menuCount)) || w._sourceCursor > w._source.size() || w._streamCursor > w._stream.size() || w._mode > 255 || w._transition > 4 || w._color > 15 || w._textColor > 7 || w._menuSelection >= 31 || w._menuCount > 8 || (!pendingViews && !w._views.empty()) || (w._active && (w._patterns.size() != 8192 || w._names.size() != 512)))
		a.ok = false;
	return a.ok;
}
bool SceneStateCodec::dialogueAssociation(const DialogueWindow &w, const std::vector<uint8_t> &source, size_t offset, uint16_t speaker, bool ready) { return w._loaded && !w._menu && w._active && !w._finished && w._waiting == ready && w._sourceBase == offset && w._speakerWord == speaker && offset <= source.size() && w._source.size() <= source.size() - offset && !w._source.empty() && std::equal(w._source.begin(), w._source.end(), source.begin() + offset); }
bool SceneStateCodec::bindMenuCount(DialogueWindow &w, unsigned count, std::string &error) {
	error.clear();
	if (!w._menu || !count || count > 8 || w._menuSelection >= count || (w._menuCount && w._menuCount != count)) {
		error = "native menu source/count association mismatch";
		return false;
	}
	w._menuCount = uint8_t(count);
	return true;
}
bool SceneStateCodec::menuAssociation(const DialogueWindow &w, unsigned selected, bool ready) { return w._loaded && w._menu && w._active && w._waiting && !w._finished && w._menuSelection == selected && !ready; }
bool SceneStateCodec::encodeDialogue(const DialogueWindow &window, std::vector<uint8_t> &bytes, std::string &error) {
	error.clear();
	DialogueWindow copy = window;
	NativeArchive a;
	if (!dialogue(a, copy) || !a.finished()) {
		error = "dialogue has invalid or unpublished continuation ownership";
		return false;
	}
	bytes.swap(a.bytes);
	return true;
}
bool SceneStateCodec::decodeDialogue(const std::vector<uint8_t> &bytes, const std::vector<uint8_t> &sub, DialogueWindow &window, std::string &error) {
	error.clear();
	DialogueWindow next;
	if (!next.loadAssets(sub.data(), sub.size(), error))
		return false;
	NativeArchive a(bytes);
	if (!dialogue(a, next) || !a.finished()) {
		error = "invalid native dialogue snapshot";
		return false;
	}
	window = next;
	return true;
}
} // namespace Snatcher
