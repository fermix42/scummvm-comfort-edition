/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MACVENTURE_ABOUT_MOTION_H
#define MACVENTURE_ABOUT_MOTION_H

#include "common/rect.h"

namespace MacVenture {

struct AboutFragmentMotion {
	Common::Point position;
	Common::Point velocity;
	Common::Point acceleration;
	Common::Rect bounds;
};

/** Add motion words with defined signed wraparound on every host. */
inline int16 addAboutMotionWord(int16 value, int16 delta) {
	const uint16 word = uint16(uint32(uint16(value)) + uint16(delta));
	return word >= 0x8000 ? int16(int32(word) - 65536) : int16(word);
}

/** Initialize a fragment's staged fall; leave output intact on invalid input. */
inline bool initializeAboutFragment(const Common::Rect &bounds, uint index, uint count, AboutFragmentMotion &output) {
	if (count < 3 || count > 128 || index >= count || bounds.width() <= 0 || bounds.height() <= 0 ||
		bounds.width() > 2048 || bounds.height() > 2048)
		return false;
	AboutFragmentMotion motion;
	const int stagger = 3 * int((count - index) / (count / 3));
	motion.position = Common::Point(bounds.left, bounds.top);
	motion.velocity = Common::Point(0, bounds.top / 75 + stagger);
	motion.acceleration = Common::Point(0, bounds.top / 75 + 2);
	motion.bounds = Common::Rect(bounds.width(), bounds.height());
	output = motion;
	return true;
}

/** Advance position before velocity and report whether the fragment is active.
 * Touching a viewport edge remains active; removal occurs after crossing it.
 * Invalid rectangles do not alter the motion state. Translated bounds are
 * compared without narrowing to signed coordinates.
 */
inline bool advanceAboutFragment(AboutFragmentMotion &motion, const Common::Rect &viewport) {
	if (motion.bounds.isEmpty() || viewport.isEmpty())
		return false;
	motion.position.x = addAboutMotionWord(motion.position.x, motion.velocity.x);
	motion.position.y = addAboutMotionWord(motion.position.y, motion.velocity.y);
	motion.velocity.x = addAboutMotionWord(motion.velocity.x, motion.acceleration.x);
	motion.velocity.y = addAboutMotionWord(motion.velocity.y, motion.acceleration.y);
	const int32 left = int32(motion.position.x) + motion.bounds.left;
	const int32 top = int32(motion.position.y) + motion.bounds.top;
	const int32 right = int32(motion.position.x) + motion.bounds.right;
	const int32 bottom = int32(motion.position.y) + motion.bounds.bottom;
	return left <= viewport.right && top <= viewport.bottom && right >= viewport.left && bottom >= viewport.top;
}

} // End of namespace MacVenture

#endif
