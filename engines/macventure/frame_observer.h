/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_FRAME_OBSERVER_H
#define MACVENTURE_FRAME_OBSERVER_H

#include "common/array.h"
#include "common/formats/json.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "common/rect.h"
#include "graphics/surface.h"

namespace MacVenture {

/** Bounded scene observations at engine refreshes; never retains asset pixels.
 * Call only for opt-in diagnostics. Times are wrapping backend milliseconds,
 * not physical display or original-interpreter timing measurements.
 */
class SceneFrameObserver {
public:
	struct Frame {
		Common::Rect bounds;
		Common::String md5;
		uint32 firstMillis;
		uint32 lastMillis;
		uint32 refreshes;
	};

	explicit SceneFrameObserver(uint32 limit = 512) : _limit(MIN<uint32>(limit, 512)), _truncated(false), _rejected(0) {}

	bool record(const Graphics::Surface &surface, const Common::Rect &bounds, byte black, uint32 millis) {
		if (_truncated)
			return false;
		if (surface.format.bytesPerPixel != 1 || !surface.getPixels() || bounds.isEmpty() ||
			bounds.left < 0 || bounds.top < 0 || bounds.right > surface.w || bounds.bottom > surface.h ||
			bounds.width() > 1024 || bounds.height() > 1024) {
			if (_rejected != 0xffffffffU)
				++_rejected;
			return false;
		}
		Common::Array<byte> pixels;
		pixels.resize(uint32(bounds.width()) * bounds.height());
		uint32 index = 0;
		for (int y = bounds.top; y < bounds.bottom; ++y) {
			const byte *row = static_cast<const byte *>(surface.getBasePtr(bounds.left, y));
			for (int x = 0; x < bounds.width(); ++x)
				pixels[index++] = row[x] == black ? 1 : 0;
		}
		Common::MemoryReadStream stream(pixels.data(), pixels.size());
		const Common::String md5 = Common::computeStreamMD5AsString(stream);
		if (!_frames.empty() && _frames.back().bounds == bounds && _frames.back().md5 == md5) {
			Frame &last = _frames.back();
			last.lastMillis = millis;
			if (last.refreshes != 0xffffffffU)
				++last.refreshes;
			return true;
		}
		if (_frames.size() >= _limit) {
			_truncated = true;
			return false;
		}
		const Frame frame = {bounds, md5, millis, millis, 1};
		_frames.push_back(frame);
		return true;
	}

	const Common::Array<Frame> &frames() const { return _frames; }
	bool truncated() const { return _truncated; }
	uint32 rejected() const { return _rejected; }

	Common::JSONValue *snapshot() const {
		Common::JSONObject result;
		result["ok"] = new Common::JSONValue(true);
		result["scope"] = new Common::JSONValue("Window-manager scene at engine refresh; black=1, other palette indices=0; direct backend overlays and physical display timing excluded");
		result["truncated"] = new Common::JSONValue(_truncated);
		result["rejected"] = new Common::JSONValue((long long)_rejected);
		Common::JSONArray frames;
		for (const auto &frame : _frames) {
			Common::JSONObject row;
			Common::JSONArray bounds;
			bounds.push_back(new Common::JSONValue((long long)frame.bounds.left));
			bounds.push_back(new Common::JSONValue((long long)frame.bounds.top));
			bounds.push_back(new Common::JSONValue((long long)frame.bounds.right));
			bounds.push_back(new Common::JSONValue((long long)frame.bounds.bottom));
			row["bounds"] = new Common::JSONValue(bounds);
			row["scene_md5"] = new Common::JSONValue(frame.md5);
			row["first_millis"] = new Common::JSONValue((long long)frame.firstMillis);
			row["last_millis"] = new Common::JSONValue((long long)frame.lastMillis);
			row["refreshes"] = new Common::JSONValue((long long)frame.refreshes);
			frames.push_back(new Common::JSONValue(row));
		}
		result["frames"] = new Common::JSONValue(frames);
		return new Common::JSONValue(result);
	}

private:
	uint32 _limit;
	bool _truncated;
	uint32 _rejected;
	Common::Array<Frame> _frames;
};

} // namespace MacVenture

#endif
