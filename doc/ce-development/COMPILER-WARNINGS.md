# Reviewed compiler warnings

The CE owner accepted the following four benign diagnostics on December 13,
2026 for Windows x64 MSVC Release, with 32-bit int/unsigned int and 64-bit
size_t/pointers. The clean canonical rebuild at source 4392e5c7929 passed with
these four warnings and zero errors. This is bounded native/compiler evidence,
not general vendor correctness or gameplay qualification.

## Accepted diagnostics

| Source under engines/snatcher/ | Line | Code | Expression | Justification |
|---|---:|---|---|---|
| nuked_opn2/ym3438.c | 248 | C4389 | op_offset[slot] == (chip->address & 0x107) | uint32_t table compared with int after uint16_t address promotion. The mask bounds the signed operand to 0..263; unsigned conversion preserves it exactly. |
| nuked_opn2/ym3438.c | 298 | C4389 | ch_offset[channel] == (chip->address & 0x103) | Same conversion; the signed masked operand is bounded to 0..259. No sign wrap or incorrect register match. |
| libchdr/src/libchdr_huffman.c | 135 | C4334 | sizeof(lookup_value) * (1 << maxbits) | The signed 32-bit shift converts to 64-bit size_t for allocation. Constructor widths above 24 are rejected; valid shifts fit exactly. |
| libchdr/src/libchdr_huffman.c | 541 | C4334 | &decoder->lookup[(1u << decoder->maxbits)] | Unsigned 32-bit shift used in 64-bit pointer arithmetic. It forms the correct one-past-table pointer within the same width bound. |

Nuked-OPN2 is pinned to
[335747d78cb0abbc3b55b004e62dad9763140115](https://github.com/nukeykt/Nuked-OPN2/tree/335747d78cb0abbc3b55b004e62dad9763140115).
The pin was still upstream HEAD at review. libchdr is pinned to v0.3.0,
[93d8c239ff0d4e8d7722985992649fce12d2463b](https://github.com/rtissera/libchdr/tree/93d8c239ff0d4e8d7722985992649fce12d2463b).
The same expressions remained in its upstream full-table implementation at
72db197125ab29f1ef3bec4066884ec0e10851c8. No applicable upstream correction was
identified. Neither implementation nor its licenses/attribution were modified.

All libchdr constructor call sites use fixed widths 6, 8 or 16. The theoretical
maximum 24 allocates 16,777,216 uint16_t entries (33,554,432 bytes). Negative
constructor widths are outside this acceptance; the vendor does not reject
them, but no current caller supplies one. A hypothetical 16-bit-int target is
also outside scope. This review does not establish malformed-input safety for
other expressions in the library.

Native checks covered every uint16_t address against all operator/channel
offsets, thirty actual register writes, allocation widths 0..24 and twenty-four
Huffman table/decode cases. Existing FM player, synth and synth-state contracts
passed. Inputs were synthetic and no original-game comparison is claimed.

## Classification and re-review

[COMPILER-WARNINGS.json](COMPILER-WARNINGS.json) identifies individual accepted
diagnostics by repository source, warning code, complete English message, line,
expression and build profile. It pins vendor revisions and LF-normalized SHA256
fingerprints of implementations, type declarations and relevant caller files.
LF normalization accommodates the existing Nuked CRLF import; it does not rewrite
the imported files or replace the original upstream hashes in UPSTREAM.json.

The classifier fails the warning gate for a new diagnostic or a changed source,
code, message, location or profile. Changed vendor pins or fingerprinted context
invalidate acceptance even if the warning text stays the same. Any observed
warning relying on invalidated acceptance is unreviewed. Investigate the actual
change and document renewed justification before updating the registry. Review
again if toolchain settings or a target's type model alter the established
integer-width/conversion assumptions. The recorded profile is not acceptance
for Debug, another architecture or another compiler family.

Warnings with no supported parser format fail closed. MSBuild source prefixes,
project suffixes and repeated summary emissions are normalized for reporting;
duplicate emissions remain counted separately in each diagnostic's metadata.
Warnings without source locations, including command-line/linker diagnostics,
cannot match these four source-specific records.

Absent records appear as `not_observed`, without failure or automatic registry
removal. On a full rebuild they may represent resolved warnings; on incremental
or partial builds the source may simply not have compiled. Invalidated records
are also reported even when absent; absence alone does not turn them into an
active warning failure. Investigate resolution before retiring an acceptance.

The canonical Windows build wrapper checks the current MSBuild log before
accepting success. The manual Windows Release candidate workflow checks before
packaging and leaves its log/report in the temporary workflow build workspace.
It does not upload raw compiler logs or classification reports as artifacts.
Lightweight automatic CI runs classifier regression tests, not a full build.
The existing manual Debug and layout workflows also classify their MSBuild logs.
Debug has no accepted diagnostic records; any warning there requires its own
review rather than borrowing the Release acceptance.
Analysis mode uses the same gate and may expose additional unreviewed analyzer
diagnostics. Specialized early-return component workflows and other toolchains
need their own log review; no automatic Windows acceptance is implied.

For a retained build log, run from the checkout root:

```
python -B devtools/ce/check_build_warnings.py --log BUILD_LOG --profile windows-msvc-x64-release --output LOCAL_REPORT.json
```

Reports may contain absolute build paths. Keep local reports private and review
hosted artifacts for publication boundaries. The registry and this summary are
independently authored public source/compiler findings. Do not publish private
research or fixtures as warning evidence.
