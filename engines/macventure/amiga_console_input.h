// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_CONSOLE_INPUT_H
#define MACVENTURE_AMIGA_CONSOLE_INPUT_H

namespace MacVenture {

enum AmigaConsoleInputPolicy {
	kLegacyConsoleInput,
	kMainKeyReleaseConsoleInput,
	kPromptKeyReleaseConsoleInput
};

enum AmigaConsoleInputAction {
	kIgnoreConsoleInput,
	kAdvanceConsoleInput,
	kFeedbackConsoleInput
};

/** Classify input by native-equivalent message port, independently of rendering. */
inline AmigaConsoleInputAction amigaConsoleKeyAction(AmigaConsoleInputPolicy policy, bool promptPort, bool released) {
	if (policy == kLegacyConsoleInput)
		// Match CE's one-page-per-click policy for a complete key gesture.
		return promptPort && !released ? kAdvanceConsoleInput : kIgnoreConsoleInput;
	return released && (promptPort || policy == kMainKeyReleaseConsoleInput) ? kAdvanceConsoleInput : kIgnoreConsoleInput;
}

inline AmigaConsoleInputAction amigaConsoleMouseAction(AmigaConsoleInputPolicy policy, bool promptPort, bool leftButton, bool pressed) {
	if (promptPort) {
		// CE usability policy: one mouse click advances only one page,
		// including when the next DejaVu prompt opens before release.
		if (pressed && (policy == kLegacyConsoleInput || leftButton))
			return kAdvanceConsoleInput;
		return kIgnoreConsoleInput;
	}
	return leftButton && pressed ? kFeedbackConsoleInput : kIgnoreConsoleInput;
}

/** Prompt lifetime and input focus remain separate from pending page contents. */
class AmigaConsoleInputSession {
public:
	bool begin(AmigaConsoleInputPolicy policy) {
		if (_active)
			return false;
		_policy = policy;
		_active = _promptFocused = true;
		return true;
	}
	bool close() {
		const bool wasActive = _active;
		_active = _promptFocused = false;
		return wasActive;
	}
	void focusPrompt(bool focused) {
		if (_active)
			_promptFocused = focused;
	}
	AmigaConsoleInputAction key(bool released) const {
		return _active ? amigaConsoleKeyAction(_policy, _promptFocused, released) : kIgnoreConsoleInput;
	}
	AmigaConsoleInputAction keyFromMainPort(bool released) const {
		return _active ? amigaConsoleKeyAction(_policy, false, released) : kIgnoreConsoleInput;
	}
	AmigaConsoleInputAction mouse(bool promptPort, bool leftButton, bool pressed) {
		if (!_active)
			return kIgnoreConsoleInput;
		if (pressed)
			_promptFocused = promptPort;
		return amigaConsoleMouseAction(_policy, promptPort, leftButton, pressed);
	}
	bool active() const { return _active; }
	bool promptFocused() const { return _promptFocused; }

private:
	AmigaConsoleInputPolicy _policy = kPromptKeyReleaseConsoleInput;
	bool _active = false, _promptFocused = false;
};

} // namespace MacVenture

#endif
