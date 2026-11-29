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

#include "common/config-manager.h"
#include "common/unicode-bidi.h"
#include "agi/agi.h"
#include "agi/sprite.h"     // for commit_both()
#include "agi/graphics.h"
#include "agi/keyboard.h"
#include "agi/text.h"
#include "agi/systemui.h"
#include "agi/words.h"

namespace Agi {

TextMgr::TextMgr(AgiEngine *vm, Words *words, GfxMgr *gfx) {
	_vm = vm;
	_words = words;
	_gfx = gfx;

	_systemUI = nullptr;

	memset(&_messageState, 0, sizeof(_messageState));
	_textPos.row = 0;
	_textPos.column = 0;
	_reset_Column = 0;

	charAttrib_Set(15, 0);

	_messageState.wanted_TextPos.row = -1;
	_messageState.wanted_TextPos.column = -1;
	_messageState.wanted_Text_Width = -1;

	_textPosArrayCount = 0;
	memset(&_textPosArray, 0, sizeof(_textPosArray));
	_textAttribArrayCount = 0;
	memset(&_textAttribArray, 0, sizeof(_textAttribArray));

	_inputEditEnabled = false;
	_inputCursorChar = 0;

	_statusEnabled = false;
	_statusRow = 0;

	_promptRow = 0;
	promptDisable();
	promptReset();

	_inputStringRow = 0;
	_inputStringColumn = 0;
	_inputStringEntered = false;
	_inputStringMaxLen = 0;
	_inputStringCursorPos = 0;
	_inputString[0] = 0;

	configureScreen(2);

	_messageBoxCancelled = false;

	_optionCommandPromptWindow = false;

	if (ConfMan.getBool("commandpromptwindow")) {
		_optionCommandPromptWindow = true;
	}
}

TextMgr::~TextMgr() {
}

void TextMgr::init(SystemUI *systemUI) {
	_systemUI = systemUI;
}

void TextMgr::configureScreen(uint16 gameRow) {
	_window_Row_Min = gameRow;
	_window_Row_Max = gameRow + 21;

	// forward data to GfxMgr as well
	_gfx->setRenderStartOffset(gameRow * FONT_VISUAL_HEIGHT);
}
uint16 TextMgr::getWindowRowMin() {
	return _window_Row_Min;
}

void TextMgr::dialogueOpen() {
	_messageState.dialogue_Open = true;
}

void TextMgr::dialogueClose() {
	_messageState.dialogue_Open = false;
}

void TextMgr::charPos_Clip(int16 &row, int16 &column) {
	row = CLIP<int16>(row, 0, FONT_ROW_CHARACTERS - 1);
	column = CLIP<int16>(column, 0, FONT_COLUMN_CHARACTERS - 1);
}

void TextMgr::charPos_Set(int16 row, int16 column) {
	_textPos.row = row;
	_textPos.column = column;
}

void TextMgr::charPos_Set(TextPos_Struct *posPtr) {
	_textPos.row    = posPtr->row;
	_textPos.column = posPtr->column;
}

void TextMgr::charPos_Get(int16 &row, int16 &column) {
	row = _textPos.row;
	column = _textPos.column;
}

void TextMgr::charPos_Get(TextPos_Struct *posPtr) {
	posPtr->row    = _textPos.row;
	posPtr->column = _textPos.column;
}

void TextMgr::charPos_Push() {
	if (_textPosArrayCount < TEXTPOSARRAY_MAX) {
		charPos_Get(&_textPosArray[_textPosArrayCount]);
		_textPosArrayCount++;
	}
}

void TextMgr::charPos_Pop() {
	if (_textPosArrayCount > 0) {
		_textPosArrayCount--;
		charPos_Set(&_textPosArray[_textPosArrayCount]);
	}
}

void TextMgr::charPos_SetInsideWindow(int16 windowRow, int16 windowColumn) {
	if (!_messageState.window_Active)
		return;

	_textPos.row = _messageState.textPos.row + windowRow;
	_textPos.column = _messageState.textPos.column + windowColumn;
}

static byte charAttrib_CGA_Conversion[] = {
	0, 1, 1, 1, 2, 2, 2, 3, 3, 1, 1, 1, 2, 2, 2
};

void TextMgr::charAttrib_Set(byte foreground, byte background) {
	// Original $599a/$59d0 keeps only the low four selector bits.
	if (_vm->isKQ2AtariST10())
		foreground &= 0x0f;
	_textAttrib.foreground = foreground;
	_textAttrib.background = calculateTextBackground(background);

	if (!_vm->_game.gfxMode) {
		// Text-mode:
		// just use the given colors directly
		_textAttrib.combinedForeground = foreground;
		_textAttrib.combinedBackground = background;
	} else {
		// Graphics-mode:
		switch (_vm->_renderMode) {
		case Common::kRenderCGA:
			// CGA
			if (background) {
				_textAttrib.combinedForeground = 3;
				_textAttrib.combinedBackground = 8; // enable invert of colors
			} else {
				if (foreground > 14) {
					_textAttrib.combinedForeground = 3;
				} else {
					_textAttrib.combinedForeground = charAttrib_CGA_Conversion[foreground & 0x0F];
				}
				_textAttrib.combinedBackground = 0;
			}
			break;
		case Common::kRenderHercA:
		case Common::kRenderHercG:
			if (background) {
				_textAttrib.combinedForeground = 0;
				_textAttrib.combinedBackground = 1;
			} else {
				_textAttrib.combinedForeground = 1;
				_textAttrib.combinedBackground = 0;
			}
			break;
		default:
			// EGA-handling:
			if (background) {
				_textAttrib.combinedForeground = 15;
				_textAttrib.combinedBackground = 8; // enable invert of colors
			} else {
				_textAttrib.combinedForeground = foreground;
				_textAttrib.combinedBackground = 0;
			}
			break;
		}
	}
}

byte TextMgr::charAttrib_GetForeground() {
	return _textAttrib.foreground;
}
byte TextMgr::charAttrib_GetBackground() {
	return _textAttrib.background;
}

void TextMgr::charAttrib_Push() {
	if (_textAttribArrayCount < TEXTATTRIBARRAY_MAX) {
		memcpy(&_textAttribArray[_textAttribArrayCount], &_textAttrib, sizeof(_textAttrib));
		_textAttribArrayCount++;
	}
}

void TextMgr::charAttrib_Pop() {
	if (_textAttribArrayCount > 0) {
		_textAttribArrayCount--;
		memcpy(&_textAttrib, &_textAttribArray[_textAttribArrayCount], sizeof(_textAttrib));
	}
}

byte TextMgr::calculateTextBackground(byte background) {
	if ((_vm->_game.gfxMode) && (background)) {
		return 15; // interpreter sets 0xFF, but drawClearCharacter() would use upper 4 bits by shift
	}
	return 0;
}

void TextMgr::display(int16 textNr, int16 textRow, int16 textColumn) {
	const char *logicTextPtr = nullptr;
	char *processedTextPtr   = nullptr;

	charPos_Push();
	charPos_Set(textRow, textColumn);

	if (textNr >= 1 && textNr <= _vm->_game._curLogic->numTexts) {
		logicTextPtr = _vm->_game._curLogic->texts[textNr - 1];
		processedTextPtr = stringPrintf(logicTextPtr);

		int16 calculatedWidth = 0;
		processedTextPtr = stringWordWrap(processedTextPtr, 40, &calculatedWidth);

		if (_vm->isLanguageRTL()) {
			// handles setting cursor position and processing string for proper RTL alignment
			displayAdjustRTL(textRow, textColumn, processedTextPtr, calculatedWidth);
		} 

#ifdef USE_TTS
		if (!_vm->_game.gfxMode) {
			_vm->sayText(processedTextPtr);
		} else if (_vm->_game.curLogicNr != 0) {
			if (_vm->_previousDisplayRow != -1 && textRow != _vm->_previousDisplayRow + 1) {
				_vm->_combinedText += "\n";
				_vm->_replaceDisplayNewlines = false;
			}

			_vm->_combinedText += " ";
			_vm->_combinedText += processedTextPtr;
		} else if (_vm->_voiceClock) {
			_vm->sayText(processedTextPtr);
			_vm->_voiceClock = false;
		}

		_vm->_previousDisplayRow = textRow;
#endif

		displayText(processedTextPtr);

		// Signal, that non-blocking text is shown at the moment
		if (textRow > 0) {
			// only signal, when it's not the status line (kq3)
			_vm->nonBlockingText_IsShown();
		}
	}
	charPos_Pop();
}

void TextMgr::displayAdjustRTL(int16 textRow, int16 textColumn, char *text, int16 calculatedWidth) {
	if (strchr(text, '\n') != nullptr) {
		// For multi-line strings, we rely on rightAlign() in displayText() 
		// to pad each line to get proper right-alignment appearance.
		charPos_Set(textRow, 0);

		// We only pad to 39 columns, because padding to 40 leads to an extra
		// row being inserted since the newline pushes the line length past 40.
		// The result is that word-wrapped lines in RTL always start indented
		// one column from the right edge.
		_messageState.textSize_Width = 39;

		// Prepend spaces for first-line indent. This mimics the behavior
		// of LTR text, where textColumn determines the first line indent.
		// NOTE: This doesn't work perfectly if the first line's line break
		// is autogenerated by word-wrapping because that happens before the
		// indent is set. In that case, use a manual line break in your
		// message to ensure you don't have more text than your indent
		// position can accommodate
		Common::String padded;
		for (int16 i = 0; i < textColumn; i++)
			padded += ' ';
		padded += text;
		Common::strlcpy(text, padded.c_str(), 2000);
	} else {
		// For single lines, position them indented from the right edge
		textColumn = MAX<int16>(0, 40 - textColumn - calculatedWidth);
		charPos_Set(textRow, textColumn);
	}
}

void TextMgr::displayTextInsideWindow(const char *textPtr, int16 windowRow, int16 windowColumn) {
	if (!_messageState.window_Active)
		return;

	charPos_Push();
	int16 textRow = _messageState.textPos.row + windowRow;
	int16 textColumn = _messageState.textPos.column + windowColumn;
	charPos_Set(textRow, textColumn);
	displayText(textPtr);
	charPos_Pop();
}

Common::String rightAlign(Common::String line, va_list args) {
	uint width = va_arg(args, uint);

	while (line.size() < width)
		line = " " + line;
	return line;
}

void TextMgr::displayText(const char *textPtr, bool disabledLook) {
	Common::String textString;
	if (_vm->isLanguageRTL()) {
		textString = textPtr;
		if (_vm->getLanguage() == Common::HE_ISR)
			textString = Common::convertBiDiStringByLines(textString, Common::kWindows1255);

		if (textString.contains('\n'))
			textString = textString.forEachLine(rightAlign, (uint)_messageState.textSize_Width);

		textPtr = textString.c_str();
	}

	const char *curTextPtr = textPtr;

	while (1) {
		byte curCharacter = *curTextPtr;
		if (!curCharacter)
			break;

		curTextPtr++;
		displayCharacter(curCharacter, disabledLook);
	}
}

void TextMgr::displayCharacter(byte character, bool disabledLook) {
	TextPos_Struct charCurPos;

	charPos_Get(&charCurPos);

	switch (character) {
	case 0x08: // backspace
		if (charCurPos.column) {
			charCurPos.column--;
		} else if (charCurPos.row > 21) {
			charCurPos.column = (FONT_COLUMN_CHARACTERS - 1);
			charCurPos.row--;
		}
		clearBlock(charCurPos.row, charCurPos.column, charCurPos.row, charCurPos.column, _textAttrib.background);
		charPos_Set(&charCurPos);
		break;

	case 0x0D:
	case 0x0A: // CR/LF
		if (charCurPos.row < (FONT_ROW_CHARACTERS - 1))
			charCurPos.row++;
		charCurPos.column = _reset_Column;
		charPos_Set(&charCurPos);
		break;
	default:
		// ch_attrib(state.text_comb, conversion);
		_gfx->drawCharacter(charCurPos.row, charCurPos.column, character, _textAttrib.combinedForeground, _textAttrib.combinedBackground, disabledLook);

		charCurPos.column++;
		if (charCurPos.column <= (FONT_COLUMN_CHARACTERS - 1)) {
			charPos_Set(&charCurPos);
		} else {
			displayCharacter(0x0D); // go to next line
		}
	}
}

void TextMgr::print(int16 textNr) {
	const char *logicTextPtr = nullptr;
	if (textNr >= 1 && textNr <= _vm->_game._curLogic->numTexts) {
		logicTextPtr = _vm->_game._curLogic->texts[textNr - 1];
		_vm->testCLIRecordPrint(textNr);
		if (_vm->isKQ2AtariST10()) {
			const Common::String wrapped(formatST10Text(logicTextPtr));
			printV1WrappedText(wrapped.c_str());
		} else if (_vm->getVersion() < 0x2000) {
			printV1Text(stringPrintf(logicTextPtr));
		} else {
			messageBox(logicTextPtr);
		}
	}
}

void TextMgr::printV1Text(const char *text) {
	const Common::String wrapped(stringWordWrap(text, 40));
	printV1WrappedText(wrapped.c_str());
}

void TextMgr::printV1WrappedText(const char *line) {
	// V1 prints in the four text rows below the picture. Only a full
	// page waits for a key; the final page leaves the scripts running.
	int pageLines = 0;
	while (*line && !_vm->shouldQuit()) {
		if (pageLines == 4) {
			drawV1Text(false);
			_vm->waitST10TextPage(false);
			clearV1Text();
			pageLines = 0;
		}
		const char *end = strchr(line, '\n');
		if (!end)
			end = line + strlen(line);
		appendV1TextLine(Common::String(line, end - line));
		++pageLines;
		line = *end ? end + 1 : end;
	}
	// A full final page must be acknowledged before the prompt takes
	// its last row. Otherwise drawing the prompt silently loses line 1.
	if (_promptEnabled && pageLines == 4 && !_vm->shouldQuit()) {
		drawV1Text(false);
		_vm->waitST10TextPage(false);
	}
	drawV1Text(_promptEnabled);
}

void TextMgr::showObjectDescriptionST10(const char *description) {
	const bool hadPrompt = _promptEnabled;
	promptDisable();
	Common::String wrapped(formatST10Text(description));
	if (!wrapped.empty())
		wrapped += '\n';
	wrapped += "Press RETURN to continue.";
#ifdef USE_TTS
	_vm->sayText(wrapped.c_str(), Common::TextToSpeechManager::INTERRUPT, false);
#endif
	// Keep the footer in the same paginated stream: it must not silently
	// push an unread description line out of the four-row console.
	printV1WrappedText(wrapped.c_str());
	_vm->waitST10TextPage(true);
#ifdef USE_TTS
	_vm->stopTextToSpeech();
#endif
	_promptEnabled = hadPrompt;
	promptRedraw();
}

void TextMgr::readPromptST10() {
	const bool hadPrompt = _promptEnabled;
	promptDisable();
	_vm->testCLIRecordSystemPrint("New prompt:");
	printV1Text("New prompt:");
	_vm->cycleInnerLoopActive(CYCLE_INNERLOOP_GETSTRING);
	stringSet("");
	// Original $2cda passes capacity30 to $2af8, including the terminator.
	stringEdit(29);
	if (stringWasEntered()) {
		_st10Prompt = (const char *)_inputString;
		if (_v1TextLineCount)
			_v1TextLines[_v1TextLineCount - 1] += _st10Prompt;
	}
	_promptEnabled = hadPrompt;
	promptRedraw();
}

bool TextMgr::readNumberST10(const char *leadIn) {
	const bool hadPrompt = _promptEnabled;
	promptDisable();
	_vm->testCLIRecordSystemPrint(leadIn);
	printV1Text(leadIn);
	_vm->cycleInnerLoopActive(CYCLE_INNERLOOP_GETNUMBER);
	stringSet("");
	// Original $2af8 receives capacity 4, including its terminator.
	stringEdit(3);
	const bool entered = stringWasEntered();
	if (entered && _v1TextLineCount)
		_v1TextLines[_v1TextLineCount - 1] += (const char *)_inputString;
	_promptEnabled = hadPrompt;
	promptRedraw();
	return entered;
}

void TextMgr::printAt(int16 textNr, int16 textPos_Row, int16 textPos_Column, int16 text_Width) {
	// Sierra didn't do clipping, we do it for security
	charPos_Clip(textPos_Row, textPos_Column);

	_messageState.wanted_TextPos.row = textPos_Row;
	_messageState.wanted_TextPos.column = textPos_Column;
	_messageState.wanted_Text_Width = text_Width;

	if (_messageState.wanted_Text_Width == 0) {
		_messageState.wanted_Text_Width = 30;
	}
	print(textNr);

	_messageState.wanted_TextPos.row = -1;
	_messageState.wanted_TextPos.column = -1;
	_messageState.wanted_Text_Width = -1;
}

bool TextMgr::messageBox(const char *textPtr) {
	drawMessageBox(textPtr);

	if (_vm->getFlag(VM_FLAG_OUTPUT_MODE)) {
		// non-blocking window
		_vm->setFlag(VM_FLAG_OUTPUT_MODE, false);

		// Signal, that non-blocking text is shown at the moment
		_vm->nonBlockingText_IsShown();
		return true;
	}

	// blocking window
	_vm->_noSaveLoadAllowed = true;
	_vm->nonBlockingText_Forget();

	// timed window
	uint32 windowTimer = _vm->getVar(VM_VAR_WINDOW_AUTO_CLOSE_TIMER);
	debugC(3, kDebugLevelText, "blocking window v21=%d", windowTimer);

	// 1 = 0.5 seconds. NB: ScummVM runs at 40 fps, not 20, so we have
	// to multiply by 20, not 10, to get the number of cycles.
	windowTimer = windowTimer * 20;
	_messageBoxCancelled = false;

	_vm->inGameTimerResetPassedCycles();
	_vm->cycleInnerLoopActive(CYCLE_INNERLOOP_MESSAGEBOX);
	do {
		_vm->processAGIEvents();
		_vm->inGameTimerUpdate();

		if (windowTimer > 0) {
			Common::TextToSpeechManager *ttsMan = g_system->getTextToSpeechManager();
			if (_vm->inGameTimerGetPassedCycles() >= windowTimer && (!ttsMan || !ttsMan->isSpeaking())) {
				// Timer reached, close automatically
				_vm->cycleInnerLoopInactive();
			}
		}
	} while (_vm->cycleInnerLoopIsActive() && !(_vm->shouldQuit() || _vm->_restartGame));

	_vm->inGameTimerResetPassedCycles();

	_vm->setVar(VM_VAR_WINDOW_AUTO_CLOSE_TIMER, 0);

	closeWindow();
	_vm->_noSaveLoadAllowed = false;

	if (_messageBoxCancelled)
		return false;
	return true;
}

void TextMgr::messageBox_KeyPress(uint16 newKey) {
	switch (newKey) {
	case AGI_KEY_ENTER:
		_vm->cycleInnerLoopInactive(); // exit messagebox-loop
		break;
	case AGI_KEY_ESCAPE:
		_messageBoxCancelled = true;
		_vm->cycleInnerLoopInactive(); // exit messagebox-loop
		break;
	case AGI_MOUSE_BUTTON_LEFT: {
		// Check, if mouse cursor is within message box
		// If it is, take the click as ENTER.
		// That's what AGI on Amiga + Apple IIgs did.
		// On Atari ST at least via emulator it seems that the mouse cursor froze when messageboxes were diplayed.
		if (isMouseWithinMessageBox()) {
			_vm->cycleInnerLoopInactive(); // exit messagebox-loop
		}
		break;
	}
	default:
		break;
	}
}

void TextMgr::drawMessageBox(const char *textPtr, int16 forcedHeight, int16 wantedWidth, bool forcedWidth) {
	int16 maxWidth = wantedWidth;
	int16 startingRow = 0;
	char *processedTextPtr;

	if (_messageState.window_Active) {
		closeWindow();
	}
	charAttrib_Push();
	charPos_Push();
	charAttrib_Set(0, 15);

	if ((_messageState.wanted_Text_Width == -1) && (maxWidth == 0)) {
		maxWidth = 30;
	} else if (_messageState.wanted_Text_Width != -1) {
		maxWidth = _messageState.wanted_Text_Width;
	}

	processedTextPtr = stringPrintf(textPtr);

	int16 calculatedWidth = 0;
	int16 calculatedHeight = 0;

	processedTextPtr = stringWordWrap(processedTextPtr, maxWidth, &calculatedWidth, &calculatedHeight);
	_messageState.textSize_Width  = calculatedWidth;
	_messageState.textSize_Height = calculatedHeight;

	_messageState.printed_Height = _messageState.textSize_Height;

	// Caller wants to force specified width/height? set it
	if (forcedHeight)
		_messageState.textSize_Height = forcedHeight;

	if (forcedWidth) {
		if (wantedWidth)
			_messageState.textSize_Width = wantedWidth;
	}

	if (_messageState.wanted_TextPos.row == -1) {
		startingRow = ((HEIGHT_MAX - _messageState.textSize_Height - 1) / 2) + 1;
	} else {
		startingRow = _messageState.wanted_TextPos.row;
	}
	_messageState.textPos.row = startingRow + _window_Row_Min;
	_messageState.textPos_Edge.row = _messageState.textSize_Height + _messageState.textPos.row - 1;

	if (_messageState.wanted_TextPos.column == -1) {
		_messageState.textPos.column = (FONT_COLUMN_CHARACTERS - _messageState.textSize_Width) / 2;
	} else {
		_messageState.textPos.column = _messageState.wanted_TextPos.column;
	}
	_messageState.textPos_Edge.column = _messageState.textPos.column + _messageState.textSize_Width;

	charPos_Set(_messageState.textPos.row, _messageState.textPos.column);

	_messageState.backgroundSize_Width = (_messageState.textSize_Width * FONT_VISUAL_WIDTH) + 10;
	_messageState.backgroundSize_Height = (_messageState.textSize_Height * FONT_VISUAL_HEIGHT) + 10;
	_messageState.backgroundPos_x = (_messageState.textPos.column * FONT_VISUAL_WIDTH) - 5;
	_messageState.backgroundPos_y = (startingRow * FONT_VISUAL_HEIGHT) - 5;
	// original AGI used lowerY here, calculated using (_messageState.textPos_Edge.row - _window_Row_Min + 1) * FONT_VISUAL_HEIGHT + 4;

	// Hardcoded colors: white background and red lines
	_gfx->drawBox(_messageState.backgroundPos_x, _messageState.backgroundPos_y, _messageState.backgroundSize_Width, _messageState.backgroundSize_Height, 15, 4);

	_messageState.window_Active = true;

	_reset_Column = _messageState.textPos.column;
	displayText(processedTextPtr);
#ifdef USE_TTS
	_vm->sayText(processedTextPtr);
#endif
	_reset_Column = 0;

	charPos_Pop();
	charAttrib_Pop();

	_messageState.dialogue_Open = true;
}

void TextMgr::getMessageBoxInnerDisplayDimensions(int16 &x, int16 &y, int16 &width, int16 &height) {
	if (!_messageState.window_Active)
		return;

	y = _messageState.textPos.row;
	x = _messageState.textPos.column;
	width = _messageState.textSize_Width;
	height = _messageState.textSize_Height;
	_gfx->translateFontRectToDisplayScreen(x, y, width, height);
}

bool TextMgr::isMouseWithinMessageBox() {
	// Find out, where current mouse cursor actually is
	int16 mouseY = _vm->_mouse.pos.y;
	int16 mouseX = _vm->_mouse.pos.x;

	if (_messageState.window_Active) {
		_gfx->translateDisplayPosToGameScreen(mouseX, mouseY);

		if ((mouseX >= _messageState.backgroundPos_x) && (mouseX < (_messageState.backgroundPos_x + _messageState.backgroundSize_Width))) {
			if ((mouseY >= _messageState.backgroundPos_y) && (mouseY < (_messageState.backgroundPos_y + _messageState.backgroundSize_Height))) {
				return true;
			}
		}
	}
	return false;
}

void TextMgr::closeWindow(bool ttsStopSpeech) {
	if (_messageState.window_Active) {
		// Close the window by copying the game screen to the display screen.
		// Our graphics code was designed with the assumption that the window would
		// always be contained within the game screen, but MUMG nursery rhymes pass
		// y=0 to print.at to place the text at the top of the game screen with the
		// window border over the menu bar. We now support this, but the background
		// position is in game screen coordinates, so it will have a negative y value
		// that we must limit to zero before copying. Bugs #13820, #15241
		const int16 x = _messageState.backgroundPos_x;
		const int16 y = MAX<int16>(0, _messageState.backgroundPos_y);
		_gfx->render_Block(x, y, _messageState.backgroundSize_Width, _messageState.backgroundSize_Height);
	}

#ifdef USE_TTS
	if (ttsStopSpeech && (_messageState.dialogue_Open || _messageState.window_Active)) {
		_vm->stopTextToSpeech();
	}
#endif

	_messageState.dialogue_Open = false;
	_messageState.window_Active = false;
}

void TextMgr::statusRow_Set(int16 row) {
	_statusRow = row;
}
int16 TextMgr::statusRow_Get() {
	return _statusRow;
}

void TextMgr::statusEnable() {
	_statusEnabled = true;
}
void TextMgr::statusDisable() {
	_statusEnabled = false;
}
bool TextMgr::statusEnabled() {
	return _statusEnabled;
}

void TextMgr::statusDraw(bool ttsVoiceScore, bool ttsVoiceSound) {
	char *statusTextPtr = nullptr;

	charAttrib_Push();
	charPos_Push();

	if (_statusEnabled) {
		clearLine(_statusRow, 15);

		charAttrib_Set(0, 15);
		statusTextPtr = stringPrintf(_systemUI->getStatusTextScore());
		if (!_vm->isLanguageRTL())
			charPos_Set(_statusRow, 1);
		else
			charPos_Set(_statusRow, FONT_COLUMN_CHARACTERS - Common::strnlen(statusTextPtr, FONT_COLUMN_CHARACTERS) - 1);
		displayText(statusTextPtr);

#ifdef USE_TTS
		if (ttsVoiceScore) {
			_vm->sayText(statusTextPtr, Common::TextToSpeechManager::INTERRUPT);
		}
#endif

		if (!_vm->isLanguageRTL())
			charPos_Set(_statusRow, 30);
		else
			charPos_Set(_statusRow, 1);
		if (_vm->getFlag(VM_FLAG_SOUND_ON)) {
			statusTextPtr = stringPrintf(_systemUI->getStatusTextSoundOn());
		} else {
			statusTextPtr = stringPrintf(_systemUI->getStatusTextSoundOff());
		}
		displayText(statusTextPtr);

#ifdef USE_TTS
		if (ttsVoiceSound) {
			_vm->sayText(statusTextPtr);
		}
#endif
	}

	charPos_Pop();
	charAttrib_Pop();
}

void TextMgr::statusClear() {
	clearLine(_statusRow, 0);
}

void TextMgr::clearLine(int16 row, byte color) {
	clearLines(row, row, color);
}

void TextMgr::clearLines(int16 row_Upper, int16 row_Lower, byte color) {
	clearBlock(row_Upper, 0, row_Lower, FONT_COLUMN_CHARACTERS - 1, color);
}

void TextMgr::clearBlock(int16 row_Upper, int16 column_Upper, int16 row_Lower, int16 column_Lower, byte color) {
	// Sierra didn't do clipping of the coordinates, we do it for security
	//  and b/c there actually are some games, that call commands with invalid coordinates
	//  see cmdClearLines() comments.
	charPos_Clip(row_Upper, column_Upper);
	charPos_Clip(row_Lower, column_Lower);

#ifdef USE_TTS
	_vm->_combinedText.clear();
#endif

	int16 x = column_Upper;
	int16 y = row_Upper;
	int16 width = (column_Lower + 1 - column_Upper);
	int16 height = (row_Lower + 1 - row_Upper);
	_gfx->translateFontRectToDisplayScreen(x, y, width, height);

	_gfx->drawDisplayRect(x, y, width, height, color);
}

void TextMgr::clearBlockInsideWindow(int16 windowRow, int16 windowColumn, int16 width, byte color) {
	int16 row;
	int16 column;
	if (!_messageState.window_Active)
		return;

	row = _messageState.textPos.row + windowRow;
	column = _messageState.textPos.column + windowColumn;
	clearBlock(row, column, row, column + width - 1, color);
}

bool TextMgr::inputGetEditStatus() {
	return _inputEditEnabled;
}

void TextMgr::inputEditOn() {
	if (!_inputEditEnabled) {
		_inputEditEnabled = true;
		if (_inputCursorChar) {
			displayCharacter(0x08); // backspace
		}
	}
}

void TextMgr::inputEditOff() {
	if (_inputEditEnabled) {
		_inputEditEnabled = false;
		if (_inputCursorChar) {
			displayCharacter(_inputCursorChar);
		}
	}
}

void TextMgr::inputSetCursorChar(int16 cursorChar) {
	_inputCursorChar = cursorChar;
}

byte TextMgr::inputGetCursorChar() {
	return _inputCursorChar;
}

void TextMgr::promptRow_Set(int16 row) {
	_promptRow = row;
}

int16 TextMgr::promptRow_Get() {
	return _promptRow;
}

void TextMgr::promptReset() {
	_promptCursorPos = 0;
	memset(_prompt, 0, sizeof(_prompt));
	memset(_promptPrevious, 0, sizeof(_promptPrevious));
}

void TextMgr::promptEnable() {
	_promptEnabled = true;
}
void TextMgr::promptDisable() {
	_promptEnabled = false;
}
bool TextMgr::promptIsEnabled() {
	return _promptEnabled;
}

void TextMgr::promptKeyPress(uint16 newKey) {
	int16 maxChars = 0;
	int16 scriptsInputLen = _vm->getVar(VM_VAR_MAX_INPUT_CHARACTERS);

	bool acceptableInput = false;

	// FEATURE: Sierra didn't check for valid characters (filtered out umlauts etc.)
	// In text-mode this sort of worked at least with the DOS interpreter
	// but as soon as invalid characters were used in graphics mode they weren't properly shown
	switch (_vm->getLanguage()) {
	case Common::RU_RUS:
	case Common::HE_ISR:
		if ((newKey >= 0x20) && (newKey <= 0xff))
			acceptableInput = true;
		break;
	case Common::FR_FRA:
		if ((newKey >= 0x20) && (newKey != 0x5e) && (newKey <= 0xff))
			acceptableInput = true;
		break;
	default:
		if ((newKey >= 0x20) && (newKey <= 0x7f))
			acceptableInput = true;
		break;
	}

	if (_optionCommandPromptWindow) {
		// Forward to command prompt window, using last command
		if (acceptableInput) {
			promptCommandWindow(false, newKey);
		}
		return;
	}

	if (_vm->isKQ2AtariST10()) {
		maxChars = 79; // Original $6b06 tests the input count against $4f.
	} else {
		if (_messageState.dialogue_Open) {
			maxChars = TEXT_STRING_MAX_SIZE - 4;
		} else {
			maxChars = TEXT_STRING_MAX_SIZE - (_vm->getVersion() < 0x2000 ? 2 : strlen(_vm->_game.getString(0)));
		}

		if (_promptCursorPos)
			maxChars--;

		if (scriptsInputLen < maxChars)
			maxChars = scriptsInputLen;
	}

	inputEditOn();

	switch (newKey) {
	case AGI_KEY_BACKSPACE: {
		if (_promptCursorPos) {
			_promptCursorPos--;
			_prompt[_promptCursorPos] = 0;
			displayCharacter(newKey);
			if (_vm->isLanguageRTL())
				promptRedraw();

			promptRememberForAutoComplete();
		}
		break;
	}
	case 0x0A: // LF
		break;
	case AGI_KEY_ENTER: {
		if (_promptCursorPos) {
			// something got entered? -> process it and pass it to the scripts
			promptRememberForAutoComplete(true);

			memcpy(&_promptPrevious, &_prompt, sizeof(_prompt));
#ifdef USE_TTS
			_vm->sayText((char *)&_prompt);
#endif
			// parse text
			_vm->_words->parseUsingDictionary((char *)&_prompt);

			if (_vm->getVersion() < 0x2000)
				appendV1TextLine((_vm->isKQ2AtariST10() ? _st10Prompt : Common::String(">")) + " " + (char *)_prompt);
			_promptCursorPos = 0;
			_prompt[0] = 0;
			if (_vm->isKQ2AtariST10() && !_vm->_words->getUnknownAtariWord().empty()) {
				const Common::String message = Common::String::format("I don't understand \"%s\".", _vm->_words->getUnknownAtariWord().c_str());
				_vm->testCLIRecordSystemPrint(message);
				// Original $4c52 emits the unknown word into the character
				// stream without pre-wrapping its expanded length. The ST
				// console then wraps at40 columns, including inside the word.
				Common::String wrapped;
				for (uint start = 0; start < message.size(); start += FONT_COLUMN_CHARACTERS) {
					if (start)
						wrapped += '\n';
					wrapped += message.substr(start, FONT_COLUMN_CHARACTERS);
				}
				printV1WrappedText(wrapped.c_str());
			}
			promptRedraw();
		}
		break;
	}
	default:
		if (maxChars > _promptCursorPos) {
			if (acceptableInput) {
				_prompt[_promptCursorPos] = newKey;
				_promptCursorPos++;
				_prompt[_promptCursorPos] = 0;
				displayCharacter(newKey);
				if (_vm->isLanguageRTL())
					promptRedraw();

				promptRememberForAutoComplete();
			}
		}
		break;
	}

	inputEditOff();
}

void TextMgr::promptCancelLine() {
	if (_optionCommandPromptWindow) {
		// Abort, in case command prompt window is active
		return;
	}

	while (_promptCursorPos) {
		promptKeyPress(0x08); // Backspace until prompt is empty
	}
}

void TextMgr::promptEchoLine() {
	int16 previousLen = strlen((char *)_promptPrevious);

	if (_optionCommandPromptWindow) {
		// Forward to command prompt window, using last command
		promptCommandWindow(true, 0);
		return;
	}

	if (_promptCursorPos < previousLen) {
		inputEditOn();

		while (_promptPrevious[_promptCursorPos]) {
			promptKeyPress(_promptPrevious[_promptCursorPos]);
		}
		promptRememberForAutoComplete();

		inputEditOff();
	}
}

void TextMgr::promptRedraw() {
	if (_vm->getVersion() < 0x2000) {
		if (_promptEnabled)
			drawV1Text(true);
		return;
	}
	if (_promptEnabled) {
		if (_optionCommandPromptWindow) {
			// Abort, in case command prompt window is active
			return;
		}

		inputEditOn();
		clearLine(_promptRow, _textAttrib.background);
		charPos_Set(_promptRow, 0);
		// agi_printf(str_wordwrap(msg, state.string[0], 40) );

		const char *textPtr = _vm->_game.getString(0);
		textPtr = stringPrintf(textPtr);
		textPtr = stringWordWrap(textPtr, 40);

		if (!_vm->isLanguageRTL()) {
			displayText(textPtr);
			displayText((char *)&_prompt);
			inputEditOff();
		} else {
			charPos_Set(_promptRow, FONT_COLUMN_CHARACTERS - 2 - Common::strnlen((const char *)_prompt, FONT_COLUMN_CHARACTERS));
			inputEditOff();
			displayText((char *)&_prompt);
			displayText(textPtr);
			charPos_Set(_promptRow, FONT_COLUMN_CHARACTERS - 1);
		}
	}
}

void TextMgr::appendV1TextLine(const Common::String &line) {
	if (_vm->isKQ2AtariST10() && line.size() > FONT_COLUMN_CHARACTERS) {
		// Long entered commands occupy physical console rows, just as the
		// original character stream wraps at40 columns.
		for (uint start = 0; start < line.size(); start += FONT_COLUMN_CHARACTERS)
			appendV1TextLine(line.substr(start, FONT_COLUMN_CHARACTERS));
		return;
	}
	if (_v1TextLineCount == 4) {
		for (int i = 0; i < 3; ++i)
			_v1TextLines[i] = _v1TextLines[i + 1];
		--_v1TextLineCount;
	}
	_v1TextLines[_v1TextLineCount++] = line;
}

void TextMgr::clearV1Text() {
	_v1TextLineCount = 0;
	_promptRow = 21;
	clearLines(21, 24, 0);
}

void TextMgr::drawV1Text(bool showPrompt) {
	showPrompt = showPrompt && !_optionCommandPromptWindow;
	const int promptRows = showPrompt && _vm->isKQ2AtariST10() ? (int(_st10Prompt.size()) + 2 + _promptCursorPos + FONT_COLUMN_CHARACTERS - 1) / FONT_COLUMN_CHARACTERS : 1;
	const int maxLines = showPrompt ? 4 - promptRows : 4;
	while (_v1TextLineCount > maxLines) {
		for (int i = 1; i < _v1TextLineCount; ++i)
			_v1TextLines[i - 1] = _v1TextLines[i];
		--_v1TextLineCount;
	}
	charAttrib_Push();
	charAttrib_Set(15, 0);
	clearLines(21, 24, 0);
	for (int i = 0; i < _v1TextLineCount; ++i) {
		charPos_Set(21 + i, 0);
		displayText(_v1TextLines[i].c_str());
	}
	_promptRow = 21 + MIN<int>(_v1TextLineCount, 3);
	if (showPrompt) {
		_inputCursorChar = '_'; // V1's built-in prompt/cursor, not V2 script strings.
		// The old cursor was erased with the console. inputEditOn() would
		// backspace over the last character of the history we just drew.
		_inputEditEnabled = true;
		charPos_Set(_promptRow, 0);
		displayText((_vm->isKQ2AtariST10() ? _st10Prompt : Common::String(">")).c_str());
		displayText(" ");
		displayText((char *)_prompt);
		inputEditOff();
	}
	charAttrib_Pop();
}

// for AGI1
void TextMgr::promptClear() {
	if (_optionCommandPromptWindow) {
		// Abort, in case command prompt window is active
		return;
	}
	clearLine(_promptRow, _textAttrib.background);
}

void TextMgr::promptRememberForAutoComplete(bool entered) {
}

void TextMgr::promptCommandWindow(bool recallLastCommand, uint16 newKey) {
	Common::String commandText;

	if (recallLastCommand) {
		commandText += Common::String((char *)_promptPrevious);
	}
	if (newKey) {
		if (newKey != ' ') {
			// Only add char, when it's not a space.
			// Original AGI did not filter space, but it makes no sense to start with a space.
			// Space would get filtered anyway during dictionary parsing.
			commandText += newKey;
		}
	}

	if (_systemUI->askForCommand(commandText)) {
		if (commandText.size()) {
			// Something actually was entered?
			Common::strcpy_s((char *)_prompt, sizeof(_prompt), commandText.c_str());
			promptRememberForAutoComplete(true);
			memcpy(&_promptPrevious, &_prompt, sizeof(_prompt));
			// parse text
			_vm->_words->parseUsingDictionary((char *)&_prompt);

			_prompt[0] = 0;
		}
	}
}

bool TextMgr::stringWasEntered() {
	return _inputStringEntered;
}

void TextMgr::stringSet(const char *text) {
	strncpy((char *)_inputString, text, sizeof(_inputString));
	_inputString[sizeof(_inputString) - 1] = 0; // terminator
}

void TextMgr::stringPos_Get(int16 &row, int16 &column) {
	row = _inputStringRow;
	column = _inputStringColumn;
}
int16 TextMgr::stringGetMaxLen() {
	return _inputStringMaxLen;
}

void TextMgr::stringEdit(int16 stringMaxLen) {
	int16 inputStringLen = strlen((const char *)_inputString);

	// Remember current position for predictive dialog
	_inputStringRow = _textPos.row;
	_inputStringColumn = _textPos.column;

	if (_inputCursorChar) {
		// Cursor character is shown, which means we are one beyond the start of the input
		// Adjust the column for predictive input dialog
		_inputStringColumn--;
	}

	// Caller can set the input string
	_inputStringCursorPos = 0;
	if (!_vm->isLanguageRTL()) {
		while (_inputStringCursorPos < inputStringLen) {
			displayCharacter(_inputString[_inputStringCursorPos]);
			_inputStringCursorPos++;
		}
	} else {
		while (_inputStringCursorPos < inputStringLen)
			_inputStringCursorPos++;
		if (stringMaxLen == 30)
			// called from askForSaveGameDescription
			charPos_Set(_textPos.row, 34 - _inputStringCursorPos);
		else
			charPos_Set(_textPos.row, stringMaxLen + 2 - _inputStringCursorPos);
		inputEditOff();
		displayText((const char *)_inputString);
	}

	// should never happen unless there is a coding glitch
	assert(_inputStringCursorPos <= stringMaxLen);

	_inputStringMaxLen = stringMaxLen;
	_inputStringEntered = false;

	if (!_vm->isLanguageRTL())
		inputEditOff();

	do {
		_vm->processAGIEvents();
	} while (_vm->cycleInnerLoopIsActive() && !(_vm->shouldQuit() || _vm->_restartGame));

	inputEditOn();
	// Fix deletion of first letter after ENTER.
	if (_vm->isLanguageRTL()) {
		for (int i = 0; i < _inputStringCursorPos; i++)
			displayCharacter(0x08);
		displayCharacter(' ');
		displayText((const char *)_inputString);
	}	

	// Forget non-blocking text, user was asked to enter something
	_vm->nonBlockingText_Forget();
}

void TextMgr::stringKeyPress(uint16 newKey) {
	inputEditOn();

	switch (newKey) {
	case 0x3:       // ctrl-c
	case 0x18: {    // ctrl-x
		// clear string
		while (_inputStringCursorPos) {
			_inputStringCursorPos--;
			_inputString[_inputStringCursorPos] = 0;
			displayCharacter(0x08);
		}
		break;
	}

	case AGI_KEY_BACKSPACE: {
		if (_inputStringCursorPos) {
			_inputStringCursorPos--;
			_inputString[_inputStringCursorPos] = 0;
			displayCharacter(newKey);
			if (_vm->isLanguageRTL()) {
				for (int i = 0; i < _inputStringCursorPos; i++)
					displayCharacter(0x08);
				displayCharacter(' ');
				inputEditOff();
				displayText((const char *)_inputString);
			}

			stringRememberForAutoComplete();
		}
		break;
	}

	case AGI_KEY_ENTER: {
		stringRememberForAutoComplete(true);

		_inputStringEntered = true;
#ifdef USE_TTS
		_vm->sayText((const char *)_inputString);
#endif

		_vm->cycleInnerLoopInactive(); // exit GetString-loop
		break;
	}

	case AGI_KEY_ESCAPE: {
		_inputString[0] = 0;
		_inputStringCursorPos = 0;
		_inputStringEntered = false;

		_vm->cycleInnerLoopInactive(); // exit GetString-loop
		break;
	}

	default:
		if (_inputStringMaxLen > _inputStringCursorPos) {
			bool acceptableInput = false;

			// FEATURE: Sierra didn't check for valid characters (filtered out umlauts etc.)
			// In text-mode this sort of worked at least with the DOS interpreter
			// but as soon as invalid characters were used in graphics mode they weren't properly shown
			switch (_vm->getLanguage()) {
			case Common::RU_RUS:
			case Common::HE_ISR:
				if ((newKey >= 0x20) && (newKey <= 0xff))
					acceptableInput = true;
				break;
			case Common::FR_FRA:
				if ((newKey >= 0x20) && (newKey != 0x5e) && (newKey <= 0xff))
					acceptableInput = true;
				break;
			default:
				if ((newKey >= 0x20) && (newKey <= 0x7f))
					acceptableInput = true;
				break;
			}

			if (acceptableInput) {
				if ((_vm->_game.cycleInnerLoopType == CYCLE_INNERLOOP_GETSTRING) ||
					_vm->isKQ2AtariST10() || ((newKey >= '0') && (newKey <= '9'))) {
					// Additionally check for GETNUMBER-mode, if character is a number
					// Sierra also did not do this
					_inputString[_inputStringCursorPos] = newKey;
					_inputStringCursorPos++;
					_inputString[_inputStringCursorPos] = 0;
					if (!_vm->isLanguageRTL()) {
						displayCharacter(newKey);
					} else {
						for(int i = 0; i < _inputStringCursorPos ; i++)
							displayCharacter(0x08);
						inputEditOff();
						displayText((const char *)_inputString);
					}

					stringRememberForAutoComplete();
				}
			}
		}
		break;
	}

	inputEditOff();
}

void TextMgr::stringRememberForAutoComplete(bool entered) {
}

/**
 * Wraps text line to the specified width.
 * @param originalText  String to wrap.
 * @param maxWidth      Length of line.
 */
char *TextMgr::stringWordWrap(const char *originalText, int16 maxWidth, int16 *calculatedWidthPtr, int16 *calculatedHeightPtr) {
	static char resultWrappedBuffer[2000];
	int16 boxWidth = 0;
	int16 boxHeight = 0;
	int16 lineWidth = 0; // width of current line

	int16 lineWidthLeft = maxWidth; // width left of current line

	int16 wordStartPos = 0;
	int16 curReadPos = 0;
	int16 curWritePos = 0;

	//memset(resultWrappedBuffer, 0, sizeof(resultWrappedBuffer)); for debugging

	// Good testcases:
	// King's Quest 1 intro:              the scrolling text is filled up with spaces, so that old lines are erased
	// Apple IIgs restart system UI:      spaces used to make the window larger
	// Gold Rush Stagecoach path room 60: "  Lake Michigan!", with max length 9 -> should get split into "  Lake" / "Michigan!"

	while (originalText[curReadPos]) {
		// Try to find out length of next word

		// If first character is a space, skip it, so that we process at least this space
		if (originalText[curReadPos] == ' ')
			curReadPos++;

		while (originalText[curReadPos]) {
			if (originalText[curReadPos] == ' ')
				break;
			if (originalText[curReadPos] == 0x0A)
				break;
			curReadPos++;
		}
		byte wordEndChar = originalText[curReadPos];

		// Calculate word length
		int16 wordLen = curReadPos - wordStartPos;

		if (wordLen >= lineWidthLeft) {
			// Not enough space left

			// If first character right after the new line is a space, skip over it
			if (wordLen) {
				if (originalText[wordStartPos] == ' ') {
					wordStartPos++;
					wordLen--;
				}
			}

			if (wordLen > maxWidth) {
				// Word way too long, split it in half
				curReadPos = curReadPos - (wordLen - maxWidth);
				wordLen = maxWidth;
			}

			// Add new line
			resultWrappedBuffer[curWritePos++] = 0x0A;
			if (lineWidth > boxWidth)
				boxWidth = lineWidth;
			boxHeight++; lineWidth = 0;
			lineWidthLeft = maxWidth;

			// Reached absolute maximum? -> exit now
			if (boxHeight >= HEIGHT_MAX)
				break;
		}

		// Copy current word over
		memcpy(&resultWrappedBuffer[curWritePos], &originalText[wordStartPos], wordLen);
		lineWidth += wordLen;
		lineWidthLeft -= wordLen;
		curWritePos += wordLen;

		if (wordEndChar == 0x0A) {
			// original text had a new line, so force it
			curReadPos++;

			resultWrappedBuffer[curWritePos++] = 0x0A;
			if (lineWidth > boxWidth)
				boxWidth = lineWidth;
			boxHeight++; lineWidth = 0;
			lineWidthLeft = maxWidth;

			// Reached absolute maximum? -> exit now
			if (boxHeight >= HEIGHT_MAX)
				break;
		}

		wordStartPos = curReadPos;
	}

	resultWrappedBuffer[curWritePos] = 0;

	if (curReadPos > 0) {
		if (lineWidth > boxWidth)
			boxWidth = lineWidth;
		boxHeight++;
	}

	if (calculatedWidthPtr) {
		*calculatedWidthPtr = boxWidth;
	}
	if (calculatedHeightPtr) {
		*calculatedHeightPtr = boxHeight;
	}
	return resultWrappedBuffer;
}

// ===============================================================

static void safeStrcat(Common::String &p, const char *t) {
	if (t != nullptr)
		p += t;
}

/**
 * Formats AGI string.
 * This function turns a AGI string into a real string expanding values
 * according to the AGI format specifiers.
 * @param s  string containing the format specifier
 * @param n  logic number
 */
Common::String TextMgr::formatST10Text(const char *text) {
	// $4ae0 wraps while reading the source, before losing percent markers.
	// In particular a word substitution that does not fit ($4b4c) leaves
	// the preceding literal separator intact, unlike ordinary backtracking.
	Common::String result;
	int pos = 0;
	while (text[pos]) {
		const int start = pos;
		while (text[pos] == ' ')
			++pos;
		Common::String line;
		while (line.size() < 40 && text[pos] && text[pos] != '\r') {
			if (text[pos] != '%') {
				line += text[pos++];
				continue;
			}
			const char selector = text[pos + 1];
			if (!selector) {
				++pos;
				break;
			}
			if (selector >= '1' && selector <= '5') {
				const char *word = _vm->_words->getEgoWord(selector - '1');
				if (line.size() + strlen(word) >= 40)
					break;
				line += word;
			}
			pos += 2;
		}
		if (line.size() == 40) {
			int keep = 39;
			while (keep > 0 && line[keep] != ' ') {
				--pos;
				--keep;
			}
			line = Common::String(line.c_str(), keep);
		}
		// The supplied resources contain no embedded CR and the qualified
		// substitutions always advance. Keep malformed inputs bounded rather
		// than reproducing an original non-advancing read outside the source.
		if (text[pos < 0 ? 0 : pos] == '\r')
			++pos;
		if (pos <= start && text[start]) {
			pos = start + 1;
			line += text[start];
		}
		result += line;
		if (text[pos])
			result += '\n';
	}
	return result;
}

char *TextMgr::stringPrintf(const char *originalText) {
	static char resultPrintfBuffer[2000];
	Common::String resultString;
	char z[16];
	if (_vm->isKQ2AtariST10()) {
		// Original $4b0e consumes exactly two bytes for a percent marker;
		// only selectors 1..5 insert stored parser words. Later AGI's
		// typed substitutions and backslash escaping do not apply.
		while (*originalText) {
			if (*originalText != '%') {
				resultString += *originalText++;
				continue;
			}
			++originalText;
			if (!*originalText)
				break;
			const char selector = *originalText++;
			if (selector >= '1' && selector <= '5')
				resultString += _vm->_words->getEgoWord(selector - '1');
		}
		assert(resultString.size() < sizeof(resultPrintfBuffer));
		Common::strlcpy(resultPrintfBuffer, resultString.c_str(), sizeof(resultPrintfBuffer));
		return resultPrintfBuffer;
	}

	debugC(3, kDebugLevelText, "logic %d, '%s'", _vm->_game.curLogicNr, originalText);

	while (*originalText) {
		switch (*originalText) {
		case '%':
			originalText++;
			switch (*originalText++) {
				int i;
			case 'v':
				i = strtoul(originalText, nullptr, 10);
				while (*originalText >= '0' && *originalText <= '9')
					originalText++;
				Common::sprintf_s(z, "%015i", _vm->getVar(i));

				i = 99;
				if (*originalText == '|') {
					originalText++;
					i = strtoul(originalText, nullptr, 10);
					while (*originalText >= '0' && *originalText <= '9')
						originalText++;
				}

				if (i == 99) {
					// remove all leading 0
					// don't remove the 3rd zero if 000
					for (i = 0; z[i] == '0' && i < 14; i++)
						;
				} else {
					i = 15 - i;
				}
				safeStrcat(resultString, z + i);
				break;
			case '0':
				i = strtoul(originalText, nullptr, 10) - 1;
				safeStrcat(resultString, _vm->objectName(i));
				break;
			case 'g':
				i = strtoul(originalText, nullptr, 10) - 1;
				safeStrcat(resultString, _vm->_game.logics[0].texts[i]);
				break;
			case 'w':
				i = strtoul(originalText, nullptr, 10) - 1;
				safeStrcat(resultString, _vm->_words->getEgoWord(i));
				break;
			case 's':
				i = strtoul(originalText, nullptr, 10);
				safeStrcat(resultString, stringPrintf(_vm->_game.getString(i)));
				break;
			case 'm':
				i = strtoul(originalText, nullptr, 10) - 1;
				if (_vm->_game.logics[_vm->_game.curLogicNr].numTexts > i)
					safeStrcat(resultString, stringPrintf(_vm->_game.logics[_vm->_game.curLogicNr].texts[i]));
				break;
			default:
				break;
			}

			while (*originalText >= '0' && *originalText <= '9')
				originalText++;
			break;

		case '\\':
			originalText++;
			// FALL THROUGH

		default:
			resultString += *originalText++;
			break;
		}
	}

	assert(resultString.size() < sizeof(resultPrintfBuffer));
	Common::strlcpy(resultPrintfBuffer, resultString.c_str(), 2000);
	return resultPrintfBuffer;
}

} // End of namespace Agi
