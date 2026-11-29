# Recognized Macintosh SCI variants

The detector has 33 Macintosh entries across 31 game IDs. This inventory is
derived from the CE detection table, format/version dispatch and official
2026.4.0 compatibility pages fetched during the audit. Family labels are
source-derived grouping, not execution-based identification of every variant.
Exact interpreter revision is unknown unless explicitly established below.

Shared requirements: **E0** = SCI0-style volumes/scripts, 480x300 maps, Mac0
audio and early kernel profile; **E1** = SCI1 resource/script path, optional
native fonts and Mac1 audio; **E11** = Mac resource forks/compression, SCI1.1
endian rules, fonts/cursors and, for KQ6/Freddy, icon bars; **E32** = later
Mac forks, SCI2.1 VM/kernels, palette/video/save differences. Only E0 is the
implementation scope of this audit. Full requested metadata are retained in
[titles.json](titles.json).

Local means a named Macintosh member was found in a checked package, not
that it has been detected or qualified. Searches were bounded to the active
eXo package directory and the supplied investigation material; archives in
other locations may contain more data. Later data were indexed, not tested.

| Game / variant | Family; original revision | Detector flags | Official Mac status | Local evidence / actual verification |
|---|---|---|---|---|
| `castlebrain` | SCI1 late resource/VM family; not established (E1) | `ADGF_NO_FLAGS` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:castlebrain/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `freddypharkas` | SCI1.1 Mac-fork family; not established (E11) | `ADGF_MACRESFORK` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:freddypharkas/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `gk1` | SCI2.1 early Mac (not DOS SCI2); not established (E32) | `ADGF_MACRESFORK` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:gk1/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `gk2` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:gk2/) | not located in checked packages; not executed in this audit |
| `hoyle1` | Early Mac SCI0-derived; 480x300; 0.022, original Hyl1 resource (E0) | `ADGF_NO_FLAGS` | [omitted from supported platforms](https://www.scummvm.org/compatibility/2026.4.0/sci:hoyle1/) | supplied SIT verified; graphics failure and wrong dispatch reproduced; original leaf probed |
| `hoyle2` | Early Mac SCI0-derived; 480x300; 0.021, original Hyl2 resource (E0) | `ADGF_NO_FLAGS` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:hoyle2/) | Supplied SIT exact detection match; original leaf probes; native SCI0-late enum, title/input/quit tested; presentation unqualified ([addendum](HOYLE2.md)) |
| `hoyle4` | SCI1.1 Mac-fork family; not established (E11) | `ADGF_MACRESFORK` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:hoyle4/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `hoyle5` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:hoyle5/) | not located in checked packages; not executed in this audit |
| `hoyle5solitaire` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [omitted from supported platforms](https://www.scummvm.org/compatibility/2026.4.0/sci:hoyle5solitaire/) | not located in checked packages; not executed in this audit |
| `kq5` | SCI1 late resource/VM family; not established (E1) | `ADGF_NO_FLAGS` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:kq5/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `kq6` | SCI1.1 Mac-fork family; not established (E11) | `ADGF_MACRESFORK` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:kq6/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `kq7` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:kq7/) | not located in checked packages; not executed in this audit |
| `lighthouse` | Late SCI2.1 Mac; not DOS SCI3; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:lighthouse/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `lsl1sci SCI` | SCI1 late resource/VM family; not established (E1) | `ADGF_NO_FLAGS` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:lsl1sci/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `lsl5` | SCI1 late resource/VM family; not established (E1) | `ADGF_NO_FLAGS` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:lsl5/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `lsl6` | SCI1.1 Mac-fork family; not established (E11) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:lsl6/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `lsl6hires Hi-res (entry at line 3969)` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:lsl6hires/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `lsl6hires Hi-res (entry at line 3981)` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:lsl6hires/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `lsl7` | Late SCI2.1 Mac; not DOS SCI3; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:lsl7/) | not located in checked packages; not executed in this audit |
| `mothergoosehires` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:mothergoosehires/) | not located in checked packages; not executed in this audit |
| `phantasmagoria` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:phantasmagoria/) | not located in checked packages; not executed in this audit |
| `pq4` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:pq4/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `pqswat` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:pqswat/) | not located in checked packages; not executed in this audit |
| `qfg1vga VGA` | SCI1.1 Mac-fork family; not established (E11) | `ADGF_MACRESFORK` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:qfg1vga/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `rama` | Late SCI2.1 Mac; not DOS SCI3; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:rama/) | not located in checked packages; not executed in this audit |
| `shivers` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:shivers/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `slater` | SCI1.1 Mac-fork family; not established (E11) | `ADGF_MACRESFORK` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:slater/) | not located in checked packages; not executed in this audit |
| `sq1sci SCI` | SCI1 late resource/VM family; not established (E1) | `ADGF_NO_FLAGS` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:sq1sci/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `sq3 (three volumes)` | Early Mac SCI0-derived; 480x300; not established (E0) | `ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:sq3/) | three-volume variant not located; not executed |
| `sq3 (four volumes)` | Early Mac SCI0-derived; 480x300; 0.024; game VERSION 0.016 is different (E0) | `ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:sq3/) | four-volume exact detection match; resource/script scan; original leaf probes; candidate intro/quit only |
| `sq4` | SCI1 late resource/VM family; not established (E1) | `ADGF_NO_FLAGS` | [listed supported](https://www.scummvm.org/compatibility/2026.4.0/sci:sq4/) | Macintosh members indexed; exact detector match unverified; not executed in this audit |
| `sq6` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:sq6/) | not located in checked packages; not executed in this audit |
| `torin` | SCI2.1 family; precise revision unverified here; not established (E32) | `ADGF_MACRESFORK | ADGF_UNSTABLE` | [explicitly unsupported](https://www.scummvm.org/compatibility/2026.4.0/sci:torin/) | not located in checked packages; not executed in this audit |

## Interpretation limits

Hoyle 1 has no unstable/unsupported flag, while the official page omits Mac.
Hoyle 2 is listed supported; the new bounded local comparison is in HOYLE2.md. SQ3 is both
flagged unstable and explicitly unsupported. These differences must survive
any support-flag cleanup. Detection status, public compatibility and measured
behavior are separate facts.

Numerical vendor revisions for later titles are not reconstructed from PC
versions. Mac GK1 uses the early SCI2.1 path despite its DOS sibling using
SCI2; Mac Lighthouse/LSL7/RAMA retain split SCI2.1 resources despite DOS SCI3.
The LSL6 low/high-resolution entries require different families. Do not
extend a Hoyle 1 kernel fix to any of these titles solely by platform.

The machine-readable inventory also preserves every detection-entry comment,
GUI options, official notes, local availability limit and shared requirement.
For example KQ5 native font mapping remains a documented separate TODO, and
later native-font improvements can be newer than compatibility-page notes.
