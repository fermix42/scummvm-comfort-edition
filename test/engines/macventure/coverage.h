/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cxxtest/TestSuite.h>

#include "engines/macventure/coverage.h"

class MacVentureCoverageTestSuite : public CxxTest::TestSuite {
public:
	void test_dispatch_counts_and_offsets_are_independent() {
		MacVenture::ScriptCoverage coverage;
		coverage.record(1, 0, 0x80);
		coverage.record(1, 9, 0xA0);
		coverage.record(1, 9, 0xA0);
		TS_ASSERT_EQUALS(coverage.instructions(), 3U);
		TS_ASSERT_EQUALS(coverage.opcodeCount(0x80), 1U);
		TS_ASSERT_EQUALS(coverage.opcodeCount(0xA0), 2U);
		TS_ASSERT_EQUALS(coverage.bytes(), 2U);
		TS_ASSERT_EQUALS(coverage.offsets().getVal(1)[0], 1);
		TS_ASSERT_EQUALS(coverage.offsets().getVal(1)[1], 2);
		TS_ASSERT(!coverage.truncated());
	}
	void test_bitmap_budget_clips_observation_without_stopping_counts() {
		MacVenture::ScriptCoverage coverage(2);
		coverage.record(1, 15, 0x80);
		coverage.record(2, 16, 0x80);
		coverage.record(2048, 0, 0x80);
		coverage.record(1, 65536, 0x80);
		TS_ASSERT_EQUALS(coverage.bytes(), 2U);
		TS_ASSERT_EQUALS(coverage.instructions(), 4U);
		TS_ASSERT_EQUALS(coverage.opcodeCount(0x80), 4U);
		TS_ASSERT(coverage.offsets().getVal(2).empty());
		TS_ASSERT(coverage.truncated());
	}
	void test_sparse_growth_has_no_unexecuted_bits() {
		MacVenture::ScriptCoverage coverage;
		coverage.record(2, 63, 0x81);
		const auto &bitmap = coverage.offsets().getVal(2);
		TS_ASSERT_EQUALS(bitmap.size(), 8U);
		for (uint i = 0; i < 7; ++i)
			TS_ASSERT_EQUALS(bitmap[i], 0);
		TS_ASSERT_EQUALS(bitmap[7], 0x80);
	}
	void test_script_ids_beyond_2048_are_observed() {
		MacVenture::ScriptCoverage coverage;
		coverage.record(2470, 0, 0xb3);
		TS_ASSERT_EQUALS(coverage.offsets().getVal(2470)[0], 1);
		TS_ASSERT(!coverage.truncated());
		coverage.record(65536, 0, 0xb3);
		TS_ASSERT(coverage.dispatchTruncated());
		TS_ASSERT_EQUALS(coverage.offsets().size(), 1U);
	}
	void test_coincident_destinations_retain_both_decisions() {
		MacVenture::ScriptCoverage coverage;
		coverage.recordBranch(2470, 12, 0xb3, 14, 0, true);
		coverage.recordBranch(2470, 12, 0xb3, 14, 0, false);
		const auto &branch = coverage.branches().getVal((2470U << 16) | 12);
		TS_ASSERT_EQUALS(branch.target, 14);
		TS_ASSERT_EQUALS(branch.fallthrough, 14U);
		TS_ASSERT_EQUALS(branch.takenCount, 1U);
		TS_ASSERT_EQUALS(branch.fallthroughCount, 1U);
		TS_ASSERT(!coverage.truncated());
	}
	void test_branch_budget_does_not_stop_existing_site_counts() {
		const uint32 charge = sizeof(MacVenture::ScriptCoverage::Branch) + sizeof(uint32);
		MacVenture::ScriptCoverage coverage(1024, charge);
		coverage.recordBranch(1, 10, 0xb2, 13, -10, true);
		coverage.recordBranch(1, 20, 0xb2, 23, 5, false);
		coverage.recordBranch(1, 10, 0xb2, 13, -10, false);
		TS_ASSERT_EQUALS(coverage.branchBytes(), charge);
		TS_ASSERT_EQUALS(coverage.branches().size(), 1U);
		const auto &branch = coverage.branches().getVal((1U << 16) | 10);
		TS_ASSERT_EQUALS(branch.target, 3);
		TS_ASSERT_EQUALS(branch.takenCount, 1U);
		TS_ASSERT_EQUALS(branch.fallthroughCount, 1U);
		TS_ASSERT(coverage.branchesTruncated());
		TS_ASSERT(!coverage.dispatchTruncated());
	}
	void test_inconsistent_site_metadata_is_not_merged() {
		MacVenture::ScriptCoverage coverage;
		coverage.recordBranch(1, 0, 0xb2, 3, -4, false);
		coverage.recordBranch(1, 0, 0xb2, 3, 4, true);
		const auto &branch = coverage.branches().getVal(1U << 16);
		TS_ASSERT_EQUALS(branch.target, -1);
		TS_ASSERT_EQUALS(branch.takenCount, 0U);
		TS_ASSERT_EQUALS(branch.fallthroughCount, 1U);
		TS_ASSERT(coverage.branchesTruncated());
	}
	void test_script_entry_cap_bounds_sparse_metadata() {
		MacVenture::ScriptCoverage coverage;
		for (uint32 id = 0; id < MacVenture::ScriptCoverage::kScriptCountLimit + 1; ++id)
			coverage.record(id, 0, 0xb0);
		TS_ASSERT_EQUALS(coverage.offsets().size(), uint(MacVenture::ScriptCoverage::kScriptCountLimit));
		TS_ASSERT(coverage.dispatchTruncated());
	}
};
