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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef MACVENTURE_COVERAGE_H
#define MACVENTURE_COVERAGE_H

#include "common/array.h"
#include "common/hashmap.h"
#include "common/util.h"

namespace MacVenture {

/** Bounded execution observations for the opt-in native test controller only. */
class ScriptCoverage {
public:
	enum {
		kScriptLimit = 65536,
		kOffsetLimit = 65536,
		kScriptCountLimit = 4096,
		kBranchCountLimit = 16384
	};
	struct Branch {
		byte opcode;
		uint32 fallthrough;
		int32 target;
		uint32 takenCount;
		uint32 fallthroughCount;
	};
	typedef Common::HashMap<uint32, Common::Array<byte>> OffsetMap;
	typedef Common::HashMap<uint32, Branch> BranchMap;
	explicit ScriptCoverage(uint32 budget = 1024 * 1024, uint32 branchBudget = 1024 * 1024) : _budget(MIN<uint32>(budget, 1024 * 1024)), _bytes(0),
																							  _branchBudget(MIN<uint32>(branchBudget, 1024 * 1024)), _branchBytes(0),
																							  _instructions(0), _truncated(false), _branchesTruncated(false) {
		for (uint i = 0; i < 256; ++i)
			_opcodes[i] = 0;
	}
	void record(uint32 script, uint32 offset, byte opcode) {
		if (_instructions < (uint64(1) << 63) - 1)
			++_instructions;
		if (_opcodes[opcode] != 0xFFFFFFFFU)
			++_opcodes[opcode];
		if (script >= kScriptLimit || offset >= kOffsetLimit ||
			(!_offsets.contains(script) && _offsets.size() >= kScriptCountLimit)) {
			_truncated = true;
			return;
		}
		const uint32 length = offset / 8 + 1;
		Common::Array<byte> &bitmap = _offsets[script];
		const uint32 oldLength = bitmap.size();
		if (length > oldLength) {
			const uint32 growth = length - oldLength;
			if (growth > _budget - _bytes) {
				_truncated = true;
				return;
			}
			bitmap.resize(length);
			for (uint32 i = oldLength; i < length; ++i)
				bitmap[i] = 0;
			_bytes += growth;
		}
		bitmap[offset / 8] |= byte(1U << (offset & 7));
	}
	/** Record the actual decision, including when both destinations coincide.
	 * Failed operand/condition reads and failed taken branches must be excluded
	 * by the execution path. The target of an untaken branch is not validated
	 * by this observation and is not evidence that it can execute.
	 */
	void recordBranch(uint32 script, uint32 offset, byte opcode, uint32 fallthrough, int16 delta, bool taken) {
		if (script >= kScriptLimit || offset >= kOffsetLimit || fallthrough > kOffsetLimit ||
			opcode < 0xb0 || opcode > 0xb5) {
			_branchesTruncated = true;
			return;
		}
		const uint32 key = (script << 16) | offset;
		const int32 target = int32(fallthrough) + delta;
		if (!_branches.contains(key)) {
			const uint32 charge = sizeof(Branch) + sizeof(uint32);
			if (_branches.size() >= kBranchCountLimit || charge > _branchBudget - _branchBytes) {
				_branchesTruncated = true;
				return;
			}
			const Branch entry = {opcode, fallthrough, target, 0, 0};
			_branches[key] = entry;
			_branchBytes += charge;
		}
		Branch &entry = _branches[key];
		if (entry.opcode != opcode || entry.fallthrough != fallthrough || entry.target != target) {
			_branchesTruncated = true;
			return;
		}
		uint32 &count = taken ? entry.takenCount : entry.fallthroughCount;
		if (count != 0xffffffffU)
			++count;
	}
	const OffsetMap &offsets() const { return _offsets; }
	const BranchMap &branches() const { return _branches; }
	uint32 opcodeCount(byte opcode) const { return _opcodes[opcode]; }
	uint64 instructions() const { return _instructions; }
	uint32 bytes() const { return _bytes; }
	uint32 branchBytes() const { return _branchBytes; }
	bool dispatchTruncated() const { return _truncated; }
	bool branchesTruncated() const { return _branchesTruncated; }
	bool truncated() const { return _truncated || _branchesTruncated; }

private:
	uint32 _budget;
	uint32 _bytes;
	uint32 _branchBudget;
	uint32 _branchBytes;
	uint64 _instructions;
	uint32 _opcodes[256];
	OffsetMap _offsets;
	BranchMap _branches;
	bool _truncated;
	bool _branchesTruncated;
};

} // End of namespace MacVenture

#endif
