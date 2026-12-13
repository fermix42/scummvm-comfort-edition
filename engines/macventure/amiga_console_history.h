// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MACVENTURE_AMIGA_CONSOLE_HISTORY_H
#define MACVENTURE_AMIGA_CONSOLE_HISTORY_H

#include "common/scummsys.h"
#include "common/array.h"
#include "common/str.h"

namespace MacVenture {

/** Device writes and logical counters remain distinct for long UI tokens. */
struct AmigaConsolePage {
	Common::Array<Common::String> writes;
	uint16 row = 0;
	uint32 column = 0;
	bool full = false;
};

/** Project printable console writes with delayed wrapping and bounded rows. */
inline Common::Array<Common::String> layoutAmigaConsoleWrites(const AmigaConsolePage &page, uint16 columns, uint16 rows) {
	columns = columns ? columns : 1;
	rows = rows ? rows : 1;
	Common::Array<Common::String> lines;
	lines.push_back(Common::String());
	uint16 column = 0;
	for (const auto &write : page.writes) {
		for (char value : write) {
			if (value == '\n' || column == columns) {
				if (lines.size() == rows) {
					for (uint i = 1; i < lines.size(); ++i)
						lines[i - 1] = lines[i];
					lines.back().clear();
				} else {
					lines.push_back(Common::String());
				}
				column = 0;
			}
			if (value != '\n') {
				lines.back() += value;
				++column;
			}
		}
	}
	return lines;
}

/** One legacy write handoff; history is committed only with its device write. */
struct AmigaLegacyConsoleWrite {
	Common::String text;
	bool clear = false;
	bool wait = false;
	bool recordReturn = false;
};

/** Legacy page waits suspend a return before its device and history writes. */
class AmigaLegacyConsoleCursor {
public:
	explicit AmigaLegacyConsoleCursor(uint16 rows) : _rows(rows ? rows : 1) {}

	AmigaLegacyConsoleWrite requestReturn(bool recordHistory) {
		return requestReturn(recordHistory, recordHistory);
	}

	AmigaLegacyConsoleWrite requestReturn(bool interactive, bool recordHistory) {
		if (_returnPending) {
			AmigaLegacyConsoleWrite result;
			result.wait = true;
			return result;
		}
		++_row;
		_column = 0;
		_returnPending = true;
		_recordReturn = recordHistory;
		if (interactive && _row == _rows) {
			_waiting = true;
			AmigaLegacyConsoleWrite result;
			result.wait = true;
			return result;
		}
		return finishReturn();
	}

	AmigaLegacyConsoleWrite acceptContinue() {
		if (!_waiting)
			return AmigaLegacyConsoleWrite();
		_waiting = false;
		_clearBeforeText = true;
		return finishReturn();
	}

	AmigaLegacyConsoleWrite writeText(const Common::String &text, uint32 measuredLength) {
		AmigaLegacyConsoleWrite result;
		if (_waiting) {
			result.wait = true;
			return result;
		}
		if (_clearBeforeText && (text.empty() || text[0] != '\r')) {
			result.clear = true;
			_clearBeforeText = false;
			_row = _column = 0;
		}
		result.text = text;
		_column += measuredLength;
		return result;
	}

	void resetReplayRow() { _row = 0; }
	/** External prompt completion also clears before the next non-return write. */
	void acceptPrompt() { _clearBeforeText = true; }
	void setRows(uint16 rows) { _rows = rows ? rows : 1; }
	void adoptReplayPosition(uint32 row, uint32 column) {
		_row = row;
		_column = column;
		_clearBeforeText = false;
	}
	uint32 row() const { return _row; }
	uint32 column() const { return _column; }
	bool waiting() const { return _waiting; }

private:
	AmigaLegacyConsoleWrite finishReturn() {
		AmigaLegacyConsoleWrite result;
		result.text = "\r\n";
		result.recordReturn = _recordReturn;
		_returnPending = false;
		return result;
	}

	uint16 _rows;
	uint32 _row = 0, _column = 0;
	bool _returnPending = false, _recordReturn = false;
	bool _waiting = false, _clearBeforeText = false;
};

/** Owned encoded history; visible text does not preserve fragment boundaries. */
class AmigaConsoleHistory {
public:
	enum { kCapacity = 2000 };

	AmigaConsoleHistory() { clear(); }

	void clear() {
		_bytes.resize(kCapacity);
		for (uint i = 0; i < kCapacity; ++i)
			_bytes[i] = 0;
		_reader = _writer = 0;
		_wrapped = _active = false;
	}

	void appendByte(byte value) {
		_bytes[_writer++] = value;
		if (_writer == kCapacity) {
			_writer = 0;
			_wrapped = true;
		}
	}

	/** DVII/SG/UI append through NUL; CR becomes NUL, LF, NUL. */
	void appendLaterFragment(const Common::String &text) {
		if (!_active)
			_reader = _writer;
		for (uint i = 0; i < text.size() && text[i]; ++i) {
			if (text[i] == '\r') {
				appendByte(0);
				appendByte('\n');
				appendByte(0);
			} else {
				appendByte(byte(text[i]));
			}
		}
		appendByte(0);
		_active = true;
	}

	void appendLaterReturn() {
		if (_active) {
			appendLaterFragment("\n");
		} else {
			appendByte('\n');
			appendByte(0);
		}
	}

	/** Legacy history records CR/NUL before the substituted printable space. */
	void appendLegacyFragment(const Common::String &text) {
		for (uint i = 0; i < text.size() && text[i]; ++i) {
			if (text[i] == '\r') {
				appendByte('\r');
				appendByte(0);
				appendByte(' ');
			} else {
				appendByte(byte(text[i]));
			}
		}
		appendByte(0);
	}

	void appendLegacyReturn() {
		appendByte('\r');
		appendByte(0);
	}

	/** Legacy reflow consumes complete NUL fragments, not space tokens. */
	bool readLegacyFragment(Common::Array<byte> &fragment) {
		fragment.clear();
		if (_reader == _writer)
			return false;
		do {
			const byte value = _bytes[_reader];
			_reader = uint16((_reader + 1) % kCapacity);
			fragment.push_back(value);
			if (!value)
				break;
		} while (_reader != _writer);
		return true;
	}

	/** The returned bytes include the consumed NUL or space delimiter. */
	bool readLaterToken(Common::Array<byte> &token) {
		token.clear();
		if (_reader == _writer)
			return false;
		do {
			const byte value = _bytes[_reader];
			_reader = uint16((_reader + 1) % kCapacity);
			token.push_back(value);
			if (!value || value == ' ')
				break;
		} while (_reader != _writer);
		return true;
	}

	/** Lay out one later-title page; UI passes false for explicit clipping. */
	AmigaConsolePage readLaterPage(uint16 columns, uint16 rows, bool clipLongTokens) {
		columns = columns ? columns : 1;
		rows = rows ? rows : 1;
		AmigaConsolePage page;
		Common::Array<byte> token;
		while (_reader != _writer) {
			const uint16 before = _reader;
			readLaterToken(token);
			uint32 length = token.size();
			const bool newline = token[0] == '\n';
			if (page.column + length > columns || newline) {
				if (page.row >= rows - 1) {
					if (!newline)
						_reader = before;
					page.full = true;
					return page;
				}
				++page.row;
				page.column = 0;
				page.writes.push_back("\n");
				if (newline)
					token[0] = 0;
			}
			uint32 start = 0;
			if (!page.column && token[0] == ' ') {
				start = 1;
				--length;
			}
			if (start < token.size() && token[start]) {
				if (clipLongTokens && page.column + length > columns)
					length = columns;
				Common::String write;
				for (uint32 i = start; i < token.size() && i - start < length && token[i]; ++i)
					write += char(token[i]);
				page.writes.push_back(write);
				page.column += length;
			}
		}
		_active = false;
		return page;
	}

	/** Select encoded bytes, then align forward using only preceding spaces. */
	uint16 selectReadIndex(uint32 page, uint16 pot) const {
		if (pot < 3000)
			pot = 0;
		uint32 index;
		if (_wrapped) {
			const uint32 available = page < kCapacity ? kCapacity - page : 0;
			index = (_writer + uint32(uint64(available) * pot / 65535)) % kCapacity;
		} else {
			index = page < _writer ? uint32(uint64(_writer - page) * pot / 65535) : 0;
		}
		if (!index)
			return 0;
		const uint16 unaligned = uint16(index);
		for (uint i = 0; i < kCapacity; ++i) {
			if (_bytes[(index + kCapacity - 1) % kCapacity] == ' ')
				return index;
			index = (index + 1) % kCapacity;
		}
		// A ring without spaces cannot satisfy the native search. Keep a
		// bounded starting position instead of looping indefinitely.
		return unaligned;
	}

	uint16 body(uint32 page) const {
		const uint32 length = extent();
		if (!length || page >= length)
			return 65535;
		return uint16(uint64(page) * 65536 / length);
	}

	uint16 automaticBody(uint32 page) const {
		const uint32 length = extent();
		return !length || page >= length ? 65535 : uint16(uint64(page) * 65535 / length);
	}

	uint16 automaticPot(uint32 page) const {
		if (!_wrapped)
			return _writer && _reader > page ? uint16(uint64(_reader - page) * 65535 / _writer) : 0;
		const int32 distance = int32(_writer) - _reader - int32(page < kCapacity ? page : kCapacity);
		const uint32 offset = uint32(distance < 0 ? distance + kCapacity : distance);
		const uint32 pot = uint32(offset * uint32(65535)) / kCapacity;
		return uint16(pot > 65535 ? 65535 : pot);
	}

	/** Visible-byte projection for legacy save prefixes, never a paging source. */
	Common::String laterText() const {
		Common::String text;
		const uint32 first = _wrapped ? _writer : 0;
		for (uint32 i = 0; i < extent(); ++i) {
			const byte value = _bytes[(first + i) % kCapacity];
			if (value)
				text += char(value);
		}
		return text;
	}

	bool setReader(uint16 reader) {
		if (reader >= kCapacity || (!_wrapped && reader > _writer))
			return false;
		_reader = reader;
		return true;
	}

	void finishReading() {
		if (_reader == _writer)
			_active = false;
	}

	const Common::Array<byte> &bytes() const { return _bytes; }
	uint16 reader() const { return _reader; }
	uint16 writer() const { return _writer; }
	uint32 extent() const { return _wrapped ? kCapacity : _writer; }
	bool wrapped() const { return _wrapped; }
	bool active() const { return _active; }

	/** Validate a complete candidate before replacing live history. */
	bool restore(const Common::Array<byte> &bytes, uint16 reader, uint16 writer, bool wrapped, bool active) {
		if (bytes.size() != kCapacity || reader >= kCapacity || writer >= kCapacity || (!wrapped && reader > writer))
			return false;
		_bytes = bytes;
		_reader = reader;
		_writer = writer;
		_wrapped = wrapped;
		_active = active;
		return true;
	}

private:
	Common::Array<byte> _bytes;
	uint16 _reader, _writer;
	bool _wrapped, _active;
};

/** Resumable legacy word emission; ring bytes are recorded as input is read. */
class AmigaLegacyConsoleWriter {
public:
	AmigaLegacyConsoleWriter(uint16 columns, uint16 rows, AmigaConsoleHistory &history)
		: _columns(columns ? columns : 1), _rows(rows ? rows : 1), _cursor(_rows), _history(history) {}

	AmigaLegacyConsoleWriter(const AmigaLegacyConsoleWriter &) = delete;
	AmigaLegacyConsoleWriter &operator=(const AmigaLegacyConsoleWriter &) = delete;

	/** Cancel transient output on load/geometry reset; history ownership stays external. */
	void reset(uint16 columns, uint16 rows) {
		_columns = columns ? columns : 1;
		_rows = rows ? rows : 1;
		_cursor = AmigaLegacyConsoleCursor(_rows);
		_input.clear();
		_word.clear();
		_position = _length = _returns = 0;
		_ended = _busy = false;
		_stage = kRead;
	}

	/** A window resize changes geometry without canceling a suspended word. */
	void setGeometry(uint16 columns, uint16 rows) {
		_columns = columns ? columns : 1;
		_rows = rows ? rows : 1;
		_cursor.setRows(_rows);
	}

	bool begin(const Common::String &text, bool recordHistory = true) {
		if (_busy || _cursor.waiting())
			return false;
		_input = text;
		_recordHistory = recordHistory;
		_word.clear();
		_position = _length = _returns = 0;
		_ended = false;
		_busy = true;
		_stage = kRead;
		return true;
	}

	AmigaLegacyConsoleWrite next() {
		while (_busy) {
			if (_cursor.waiting()) {
				AmigaLegacyConsoleWrite result;
				result.wait = true;
				return result;
			}
			switch (_stage) {
			case kRead: {
				if (!_recordHistory && _cursor.row() >= _rows) {
					_ended = true;
					_stage = kReturns;
					break;
				}
				byte value = _position < _input.size() ? byte(_input[_position++]) : 0;
				if (value == '\r') {
					if (_recordHistory) {
						_history.appendByte('\r');
						_history.appendByte(0);
					}
					value = ' ';
					++_returns;
				}
				if (_recordHistory)
					_history.appendByte(value);
				++_length;
				if (value)
					_word += char(value);
				else
					_ended = true;
				if (value == ' ' && _length != 1) {
					_stage = kCheckWrap;
				} else if (value == ' ' && !_cursor.column()) {
					_word.clear();
					_length = 0;
					_stage = kReturns;
				} else if (_ended) {
					_stage = _length > 1 ? kCheckWrap : kReturns;
				}
				break;
			}
			case kCheckWrap:
				_stage = kWrite;
				if (_length + _cursor.column() > _columns) {
					if (!_recordHistory && !_ended && _cursor.row() >= uint32(_rows - 1)) {
						_cursor.resetReplayRow();
						_busy = false;
						_input.clear();
						return AmigaLegacyConsoleWrite();
					}
					_stage = kSkipSpaces;
					// Width wraps wait like normal output but do not enter history.
					return _cursor.requestReturn(_recordHistory, false);
				}
				break;
			case kSkipSpaces:
				while (!_ended && _position < _input.size() && _input[_position] == ' ') {
					if (_recordHistory)
						_history.appendByte(' ');
					++_position;
				}
				_stage = kWrite;
				break;
			case kWrite: {
				Common::String text = _word;
				if (!_cursor.column() && !text.empty() && text[0] == ' ')
					text = text.substr(1);
				const uint32 measuredLength = _length;
				_word.clear();
				_length = 0;
				_stage = kReturns;
				return _cursor.writeText(text, measuredLength);
			}
			case kReturns:
				if (_returns) {
					--_returns;
					return _cursor.requestReturn(_recordHistory, false);
				}
				if (_ended) {
					_busy = false;
					_input.clear();
				} else {
					_stage = kRead;
				}
				break;
			}
		}
		return AmigaLegacyConsoleWrite();
	}

	AmigaLegacyConsoleWrite requestReturn() {
		if (_busy) {
			AmigaLegacyConsoleWrite result;
			result.wait = true;
			return result;
		}
		return commitReturn(_cursor.requestReturn(true, true));
	}
	AmigaLegacyConsoleWrite acceptContinue() { return commitReturn(_cursor.acceptContinue()); }
	bool busy() const { return _busy; }
	bool waiting() const { return _cursor.waiting(); }
	void adoptReplayPosition(uint32 row, uint32 column) { _cursor.adoptReplayPosition(row, column); }
	void finishCommand() { _cursor.resetReplayRow(); }
	void acceptPrompt() { _cursor.acceptPrompt(); }
	uint32 row() const { return _cursor.row(); }
	uint32 column() const { return _cursor.column(); }

private:
	AmigaLegacyConsoleWrite commitReturn(AmigaLegacyConsoleWrite result) {
		if (result.recordReturn)
			_history.appendLegacyReturn();
		return result;
	}

	enum Stage { kRead,
				 kCheckWrap,
				 kSkipSpaces,
				 kWrite,
				 kReturns };
	uint16 _columns, _rows;
	AmigaLegacyConsoleCursor _cursor;
	AmigaConsoleHistory &_history;
	Common::String _input, _word;
	uint32 _position = 0, _length = 0, _returns = 0;
	bool _ended = false, _busy = false, _recordHistory = true;
	Stage _stage = kRead;
};

/** Retained legacy device page and its owned synchronous output continuation. */
class AmigaLegacyConsolePage {
public:
	AmigaLegacyConsolePage(uint16 columns, uint16 rows)
		: _columns(columns ? columns : 1), _rows(rows ? rows : 1), _writer(_columns, _rows, _history) {
		_lines.push_back(Common::String());
	}

	bool append(const Common::String &text) {
		if (!_writer.begin(text))
			return false;
		drain();
		return true;
	}

	void appendReturn() { apply(_writer.requestReturn()); }
	/** A completed legacy command resets its page budget, not its device column. */
	void finishCommand() { _writer.finishCommand(); }
	void acceptPrompt() { _writer.acceptPrompt(); }
	void advance() {
		apply(_writer.acceptContinue());
		drain();
	}
	void reset(uint16 columns, uint16 rows) {
		_columns = columns ? columns : 1;
		_rows = rows ? rows : 1;
		_writer.reset(_columns, _rows);
		_lines.clear();
		_lines.push_back(Common::String());
		_column = 0;
	}
	bool resize(uint16 columns, uint16 rows, uint16 pot) {
		const uint16 oldColumns = _columns, oldRows = _rows;
		_columns = columns ? columns : 1;
		_rows = rows ? rows : 1;
		_writer.setGeometry(_columns, _rows);
		if (reflow(uint32(_columns) * _rows / 2, pot))
			return true;
		_columns = oldColumns;
		_rows = oldRows;
		_writer.setGeometry(_columns, _rows);
		return false;
	}

	/** Rebuild a view from whole encoded fragments without recording output. */
	bool reflow(uint32 byteBudget, uint16 pot) {
		if (busy() && !waiting())
			return false;
		if (!_history.setReader(_history.selectReadIndex(byteBudget, pot)))
			return false;
		_lines.clear();
		_lines.push_back(Common::String());
		_column = 0;
		AmigaLegacyConsoleWriter replay(_columns, _rows, _history);
		Common::Array<byte> fragment;
		uint32 measured = 0, consumed = 0;
		while (consumed < AmigaConsoleHistory::kCapacity && _history.readLegacyFragment(fragment)) {
			Common::String text;
			for (byte value : fragment) {
				if (!value)
					break;
				text += char(value);
			}
			consumed += fragment.size();
			measured += text.size();
			replay.begin(text, false);
			while (replay.busy())
				apply(replay.next());
			if (replay.row() >= _rows || measured >= byteBudget)
				break;
		}
		_writer.adoptReplayPosition(replay.row(), replay.column());
		return true;
	}

	bool restoreHistory(const Common::Array<byte> &bytes, uint16 reader, uint16 writer, bool wrapped, uint16 pot = 65535) {
		AmigaLegacyConsolePage candidate(_columns, _rows);
		if (!candidate._history.restore(bytes, reader, writer, wrapped, false) ||
			!candidate.reflow(uint32(_columns) * _rows / 2, pot))
			return false;
		reset(_columns, _rows);
		_history = candidate._history;
		_lines = candidate._lines;
		_column = candidate._column;
		_writer.adoptReplayPosition(candidate._writer.row(), candidate._writer.column());
		return true;
	}

	bool waiting() const { return _writer.waiting(); }
	bool busy() const { return _writer.busy(); }
	const Common::Array<Common::String> &lines() const { return _lines; }
	const AmigaConsoleHistory &history() const { return _history; }

private:
	void drain() {
		while (_writer.busy() && !_writer.waiting())
			apply(_writer.next());
	}
	void nextLine() {
		if (_lines.size() == _rows) {
			for (uint i = 1; i < _lines.size(); ++i)
				_lines[i - 1] = _lines[i];
			_lines.back().clear();
		} else {
			_lines.push_back(Common::String());
		}
		_column = 0;
	}
	void apply(const AmigaLegacyConsoleWrite &write) {
		if (write.wait)
			return;
		if (write.clear) {
			_lines.clear();
			_lines.push_back(Common::String());
			_column = 0;
		}
		for (char value : write.text) {
			if (value == '\r') {
				_column = 0;
			} else if (value == '\n') {
				nextLine();
			} else {
				if (_column == uint32(_columns) + 1)
					nextLine();
				while (_lines.back().size() <= _column)
					_lines.back() += ' ';
				_lines.back()[_column++] = value;
			}
		}
	}

	uint16 _columns, _rows;
	uint32 _column = 0;
	AmigaConsoleHistory _history;
	AmigaLegacyConsoleWriter _writer;
	Common::Array<Common::String> _lines;
};

} // namespace MacVenture

#endif
