/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_ABOUT_FRAGMENTS_H
#define MACVENTURE_ABOUT_FRAGMENTS_H

#include "common/array.h"
#include "common/rect.h"
#include "common/util.h"
#include "macventure/about_motion.h"
#include "macventure/about_shapes.h"

namespace MacVenture {

/** Bounded monochrome fragment composition, independent of clocks and events.
 * Input pixels are zero for white and one for black. Source pixels remain
 * immutable while activation reveals target pixels in the background. Frames
 * contain only the viewport, in row-major order.
 */
class AboutFragmentScene {
public:
	bool initialize(const Common::Array<byte> &source, const Common::Array<byte> &background,
					const Common::Array<byte> &target, uint width, uint height,
					const Common::Array<AboutPolygon> &polygons, const Common::Rect &viewport) {
		if (!width || !height || width > 1024 || height > 1024 ||
			source.size() != width * height || background.size() != source.size() || target.size() != source.size() ||
			polygons.size() < 3 || polygons.size() > 128 || viewport.isEmpty() || viewport.left < 0 || viewport.top < 0 ||
			viewport.right > int(width) || viewport.bottom > int(height))
			return false;
		for (uint i = 0; i < source.size(); ++i) {
			if (source[i] > 1 || background[i] > 1 || target[i] > 1)
				return false;
		}
		AboutFragmentScene decoded;
		decoded._width = width;
		decoded._height = height;
		decoded._viewport = viewport;
		decoded._source = source;
		decoded._background = background;
		decoded._target = target;
		uint32 maskPixels = 0;
		for (uint i = 0; i < polygons.size(); ++i) {
			const Common::Rect &bounds = polygons[i].bounds;
			if (bounds.isEmpty() || bounds.left < 0 || bounds.top < 0 || bounds.right > int(width) || bounds.bottom > int(height))
				return false;
			const uint32 pixels = uint32(bounds.width()) * bounds.height();
			if (pixels > 16 * 1024 * 1024 - maskPixels)
				return false;
			Fragment fragment;
			fragment.sourceBounds = bounds;
			if (!initializeAboutFragment(bounds, i, polygons.size(), fragment.motion) ||
				!rasterizeAboutPolygon(polygons[i], fragment.mask))
				return false;
			maskPixels += pixels;
			decoded._fragments.push_back(fragment);
			decoded._pending.push_back(i);
		}
		decoded._frame.resize(uint32(viewport.width()) * viewport.height());
		decoded.copyBackground();
		decoded._initialized = true;
		swap(decoded);
		return true;
	}

	/** Activate initial fragments in stack order; call once before advancing. */
	bool start(uint initialCount) {
		if (!_initialized || _started || !initialCount || initialCount > _pending.size())
			return false;
		for (uint i = 0; i < initialCount; ++i) {
			const uint index = takePending();
			_active.insert_at(0, index);
		}
		_started = true;
		return true;
	}

	/** Compose one frame; replacements advance at the retired fragment's slot.
	 * Reveals made during a frame enter its background on the following frame.
	 * A false return means no frame was produced, including after completion.
	 */
	bool advanceFrame() {
		if (!_started || _active.empty() || _frames >= 8192)
			return false;
		copyBackground();
		for (uint i = 0; i < _active.size();) {
			const uint index = _active[i];
			const bool active = advanceAboutFragment(_fragments[index].motion, _viewport);
			draw(index);
			if (active) {
				++i;
			} else {
				_retired.insert_at(0, index);
				if (_pending.empty())
					_active.remove_at(i);
				else
					_active[i] = takePending();
			}
		}
		++_frames;
		return true;
	}

	bool isFinished() const { return _started && _active.empty() && _pending.empty(); }
	uint frameCount() const { return _frames; }
	const Common::Rect &viewport() const { return _viewport; }
	const Common::Array<byte> &framePixels() const { return _frame; }
	const Common::Array<byte> &backgroundPixels() const { return _background; }
	const Common::Array<uint> &activeIndices() const { return _active; }
	const Common::Array<uint> &pendingIndices() const { return _pending; }
	const Common::Array<uint> &retiredIndices() const { return _retired; }
	const Common::Array<uint> &activationOrder() const { return _activationOrder; }
	const AboutFragmentMotion &motion(uint index) const {
		assert(index < _fragments.size());
		return _fragments[index].motion;
	}

private:
	struct Fragment {
		Common::Rect sourceBounds;
		AboutFragmentMotion motion;
		Common::Array<byte> mask;
	};

	uint takePending() {
		const uint index = _pending.back();
		_pending.pop_back();
		_activationOrder.push_back(index);
		const Fragment &fragment = _fragments[index];
		const Common::Rect &bounds = fragment.sourceBounds;
		for (int y = 0; y < bounds.height(); ++y) {
			for (int x = 0; x < bounds.width(); ++x) {
				if (fragment.mask[y * bounds.width() + x]) {
					const uint position = (bounds.top + y) * _width + bounds.left + x;
					_background[position] = _target[position];
				}
			}
		}
		return index;
	}

	void copyBackground() {
		for (int y = 0; y < _viewport.height(); ++y)
			for (int x = 0; x < _viewport.width(); ++x)
				_frame[y * _viewport.width() + x] = _background[(_viewport.top + y) * _width + _viewport.left + x];
	}

	void draw(uint index) {
		const Fragment &fragment = _fragments[index];
		const Common::Rect &bounds = fragment.sourceBounds;
		for (int y = 0; y < bounds.height(); ++y) {
			const int32 targetY = int32(fragment.motion.position.y) + y;
			if (targetY < _viewport.top || targetY >= _viewport.bottom)
				continue;
			for (int x = 0; x < bounds.width(); ++x) {
				const int32 targetX = int32(fragment.motion.position.x) + x;
				if (targetX < _viewport.left || targetX >= _viewport.right || !fragment.mask[y * bounds.width() + x])
					continue;
				_frame[(targetY - _viewport.top) * _viewport.width() + targetX - _viewport.left] =
					_source[(bounds.top + y) * _width + bounds.left + x];
			}
		}
	}

	void swap(AboutFragmentScene &other) {
		_source.swap(other._source);
		_background.swap(other._background);
		_target.swap(other._target);
		_frame.swap(other._frame);
		_fragments.swap(other._fragments);
		_pending.swap(other._pending);
		_active.swap(other._active);
		_retired.swap(other._retired);
		_activationOrder.swap(other._activationOrder);
		SWAP(_width, other._width);
		SWAP(_height, other._height);
		SWAP(_viewport, other._viewport);
		SWAP(_initialized, other._initialized);
		SWAP(_started, other._started);
		SWAP(_frames, other._frames);
	}

	uint _width = 0;
	uint _height = 0;
	Common::Rect _viewport;
	Common::Array<byte> _source, _background, _target, _frame;
	Common::Array<Fragment> _fragments;
	Common::Array<uint> _pending, _active, _retired, _activationOrder;
	bool _initialized = false;
	bool _started = false;
	uint _frames = 0;
};

} // End of namespace MacVenture

#endif
