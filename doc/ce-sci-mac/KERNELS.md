# Kernel dispatch coverage

All 114 original table targets were recovered from each supplied interpreter.
The SCI0 names below are the corresponding shared ScummVM layout, not a claim
that the semantics/signatures of all 114 original functions have been executed.
Only Graph operation 2 has the bounded original execution receipt in this audit.
Call counts are static sites in first-map-entry Hoyle scripts, not runtime counts.

| Slot | SCI0 layout identity | CE-selected SCI01 name | Hoyle call sites | Original 0.022 target | Original 0.024 target |
|---|---|---|---:|---|---|
| `00` | Load | Load | 138 | CODE11:`5b40` | CODE11:`5b60` |
| `01` | UnLoad | UnLoad | 5 | CODE11:`5b76` | CODE11:`5b96` |
| `02` | ScriptID | ScriptID | 54 | CODE11:`7230` | CODE11:`7250` |
| `03` | DisposeScript | DisposeScript | 51 | CODE11:`719e` | CODE11:`71be` |
| `04` | Clone | Clone | 10 | CODE11:`7108` | CODE11:`7128` |
| `05` | DisposeClone | DisposeClone | 3 | CODE11:`7178` | CODE11:`7198` |
| `06` | IsObject | IsObject | 17 | CODE11:`7476` | CODE11:`7496` |
| `07` | RespondsTo | RespondsTo | 0 | CODE11:`74a0` | CODE11:`74c0` |
| `08` | DrawPic | DrawPic | 1 | CODE11:`5cac` | CODE11:`5ccc` |
| `09` | Show | Show | 0 | CODE11:`5dbe` | CODE11:`5dde` |
| `0a` | PicNotValid | PicNotValid | 1 | CODE11:`5da8` | CODE11:`5dc8` |
| `0b` | Animate | Animate | 5 | CODE11:`5e5a` | CODE11:`5e7a` |
| `0c` | SetNowSeen | SetNowSeen | 0 | CODE11:`655e` | CODE11:`657e` |
| `0d` | NumLoops | NumLoops | 0 | CODE11:`64be` | CODE11:`64de` |
| `0e` | NumCels | NumCels | 1 | CODE11:`6506` | CODE11:`6526` |
| `0f` | CelWide | CelWide | 5 | CODE11:`65e0` | CODE11:`6600` |
| `10` | CelHigh | CelHigh | 6 | CODE11:`661e` | CODE11:`663e` |
| `11` | DrawCel | DrawCel | 3 | CODE11:`6a5e` | CODE11:`6a7e` |
| `12` | AddToPic | AddToPic | 0 | CODE11:`6b2c` | CODE11:`6b4c` |
| `13` | NewWindow | NewWindow | 1 | CODE11:`68de` | CODE11:`68fe` |
| `14` | GetPort | GetPort | 2 | CODE11:`6878` | CODE11:`6898` |
| `15` | SetPort | SetPort | 2 | CODE11:`68a0` | CODE11:`68c0` |
| `16` | DisposeWindow | DisposeWindow | 1 | CODE11:`6952` | CODE11:`6972` |
| `17` | DrawControl | DrawControl | 1 | CODE11:`6978` | CODE11:`6998` |
| `18` | HiliteControl | HiliteControl | 2 | CODE11:`699e` | CODE11:`69be` |
| `19` | EditControl | EditControl | 6 | CODE11:`69c4` | CODE11:`69e4` |
| `1a` | TextSize | TextSize | 5 | CODE11:`5dfc` | CODE11:`5e1c` |
| `1b` | Display | Display | 10 | CODE11:`607c` | CODE11:`609c` |
| `1c` | GetEvent | GetEvent | 2 | CODE11:`63b2` | CODE11:`63d2` |
| `1d` | GlobalToLocal | GlobalToLocal | 4 | CODE11:`69fe` | CODE11:`6a1e` |
| `1e` | LocalToGlobal | LocalToGlobal | 0 | CODE11:`6a2e` | CODE11:`6a4e` |
| `1f` | MapKeyToDir | MapKeyToDir | 2 | CODE11:`25c8` | CODE11:`25c8` |
| `20` | DrawMenuBar | DrawMenuBar | 2 | CODE11:`6830` | CODE11:`6850` |
| `21` | MenuSelect | MenuSelect | 1 | CODE11:`684e` | CODE11:`686e` |
| `22` | AddMenu | AddMenu | 12 | CODE1:`e7ca` | CODE1:`e7ec` |
| `23` | DrawStatus | DrawStatus | 1 | CODE11:`6376` | CODE11:`6396` |
| `24` | Parse | Parse | 0 | CODE11:`6416` | CODE11:`6436` |
| `25` | Said | Said | 1 | CODE11:`6450` | CODE11:`6470` |
| `26` | SetSynonyms | SetSynonyms | 0 | CODE13:`6324` | CODE13:`631a` |
| `27` | HaveMouse | HaveMouse | 9 | CODE11:`639c` | CODE11:`63bc` |
| `28` | SetCursor | SetCursor | 14 | CODE11:`5ba0` | CODE11:`5bc0` |
| `29` | FOpen | SaveGame | 4 | CODE11:`6b58` | CODE11:`6b78` |
| `2a` | FPuts | RestoreGame | 2 | CODE11:`6c10` | CODE11:`6c30` |
| `2b` | FGets | RestartGame | 12 | CODE11:`6c54` | CODE11:`6c74` |
| `2c` | FClose | GameIsRestarting | 4 | CODE11:`6c96` | CODE11:`6cb6` |
| `2d` | SaveGame | DoSound | 0 | CODE11:`4ad2` | CODE11:`4af2` |
| `2e` | RestoreGame | NewList | 0 | CODE11:`4e2a` | CODE11:`4e4a` |
| `2f` | RestartGame | DisposeList | 1 | CODE1:`c298` | CODE1:`c298` |
| `30` | GameIsRestarting | NewNode | 6 | CODE1:`c2e0` | CODE1:`c2e0` |
| `31` | DoSound | FirstNode | 19 | CODE1:`d18e` | CODE1:`d1b0` |
| `32` | NewList | LastNode | 3 | CODE11:`6d10` | CODE11:`6d30` |
| `33` | DisposeList | EmptyList | 1 | CODE11:`6d4a` | CODE11:`6d6a` |
| `34` | NewNode | NextNode | 4 | CODE11:`6da8` | CODE11:`6dc8` |
| `35` | FirstNode | PrevNode | 6 | CODE11:`6de2` | CODE11:`6e02` |
| `36` | LastNode | NodeValue | 1 | CODE11:`6e16` | CODE11:`6e36` |
| `37` | EmptyList | AddAfter | 1 | CODE11:`6e4c` | CODE11:`6e6c` |
| `38` | NextNode | AddToFront | 6 | CODE11:`6e86` | CODE11:`6ea6` |
| `39` | PrevNode | AddToEnd | 1 | CODE11:`6eb6` | CODE11:`6ed6` |
| `3a` | NodeValue | FindKey | 8 | CODE11:`6ee8` | CODE11:`6f08` |
| `3b` | AddAfter | DeleteKey | 1 | CODE11:`6f0e` | CODE11:`6f2e` |
| `3c` | AddToFront | Random | 1 | CODE11:`6f52` | CODE11:`6f72` |
| `3d` | AddToEnd | Abs | 2 | CODE11:`6f8c` | CODE11:`6fac` |
| `3e` | FindKey | Sqrt | 2 | CODE11:`6fc6` | CODE11:`6fe6` |
| `3f` | DeleteKey | GetAngle | 1 | CODE11:`6ff8` | CODE11:`7018` |
| `40` | Random | GetDistance | 77 | CODE11:`6cb4` | CODE11:`6cd4` |
| `41` | Abs | Wait | 23 | CODE11:`708e` | CODE11:`70ae` |
| `42` | Sqrt | GetTime | 0 | CODE11:`70b0` | CODE11:`70d0` |
| `43` | GetAngle | StrEnd | 4 | CODE11:`5e9e` | CODE11:`5ebe` |
| `44` | GetDistance | StrCat | 2 | CODE11:`5ee8` | CODE11:`5f08` |
| `45` | Wait | StrCmp | 12 | CODE11:`7272` | CODE11:`7292` |
| `46` | GetTime | StrLen | 10 | CODE11:`648a` | CODE11:`64aa` |
| `47` | StrEnd | StrCpy | 0 | CODE11:`75f2` | CODE11:`7612` |
| `48` | StrCat | Format | 93 | CODE11:`7630` | CODE11:`7650` |
| `49` | StrCmp | GetFarText | 1 | CODE11:`74d2` | CODE11:`74f2` |
| `4a` | StrLen | ReadNumber | 6 | CODE11:`754c` | CODE11:`756c` |
| `4b` | StrCpy | BaseSetter | 6 | CODE11:`7576` | CODE11:`7596` |
| `4c` | Format | DirLoop | 108 | CODE11:`72cc` | CODE11:`72ec` |
| `4d` | GetFarText | CanBeHere | 1 | CODE11:`39f4` | CODE11:`3a14` |
| `4e` | ReadNumber | OnControl | 11 | CODE11:`70de` | CODE11:`70fe` |
| `4f` | BaseSetter | InitBresen | 2 | CODE1:`b422` | CODE1:`b422` |
| `50` | DirLoop | DoBresen | 1 | CODE1:`b4f0` | CODE1:`b4f0` |
| `51` | CanBeHere | Platform | 0 | CODE11:`665c` | CODE11:`667c` |
| `52` | OnControl | SetJump | 0 | CODE11:`67a4` | CODE11:`67c4` |
| `53` | InitBresen | SetDebug | 1 | CODE1:`b5de` | CODE1:`b5de` |
| `54` | DoBresen | InspectObj | 1 | CODE1:`b8f8` | CODE1:`b8f8` |
| `55` | DoAvoider | ShowSends | 0 | CODE1:`bbc8` | CODE1:`bbc8` |
| `56` | SetJump | ShowObjs | 1 | CODE1:`bf78` | CODE1:`bf78` |
| `57` | SetDebug | ShowFree | 1 | CODE13:`0cd2` | CODE13:`0cc8` |
| `58` | InspectObj | MemoryInfo | 0 | CODE13:`1f5a` | CODE13:`1f50` |
| `59` | ShowSends | StackUsage | 0 | CODE13:`1930` | CODE13:`1926` |
| `5a` | ShowObjs | Profiler | 0 | CODE11:`7670` | CODE11:`7690` |
| `5b` | ShowFree | GetMenu | 0 | CODE13:`1e4a` | CODE13:`1e40` |
| `5c` | MemoryInfo | SetMenu | 4 | CODE11:`71bc` | CODE11:`71dc` |
| `5d` | StackUsage | GetSaveFiles | 0 | CODE13:`2b3a` | CODE13:`2b30` |
| `5e` | Profiler | GetCWD | 0 | CODE13:`2a54` | CODE13:`2a4a` |
| `5f` | GetMenu | CheckFreeSpace | 0 | CODE1:`efc8` | CODE1:`efea` |
| `60` | SetMenu | ValidPath | 37 | CODE1:`ee30` | CODE1:`ee52` |
| `61` | GetSaveFiles | CoordPri | 0 | CODE11:`5858` | CODE11:`5878` |
| `62` | GetCWD | StrAt | 0 | CODE11:`76ba` | CODE11:`76da` |
| `63` | CheckFreeSpace | DeviceInfo | 0 | CODE13:`6450` | CODE13:`6446` |
| `64` | ValidPath | GetSaveDir | 0 | CODE13:`64be` | CODE13:`64b4` |
| `65` | CoordPri | CheckSaveGame | 0 | CODE11:`76e6` | CODE11:`7706` |
| `66` | StrAt | ShakeScreen | 5 | CODE11:`7708` | CODE11:`7728` |
| `67` | DeviceInfo | FlushResources | 0 | CODE13:`6570` | CODE13:`6566` |
| `68` | GetSaveDir | SinMult | 0 | CODE11:`52dc` | CODE11:`52fc` |
| `69` | CheckSaveGame | CosMult | 0 | CODE11:`52fa` | CODE11:`531a` |
| `6a` | ShakeScreen | SinDiv | 0 | CODE11:`7758` | CODE11:`7778` |
| `6b` | FlushResources | CosDiv | 1 | CODE11:`7794` | CODE11:`77b4` |
| `6c` | SinMult | Graph | 0 | CODE11:`5f98` | CODE11:`5fb8` |
| `6d` | CosMult | Joystick | 0 | CODE11:`5fd2` | CODE11:`5ff2` |
| `6e` | SinDiv | ShiftScreen | 0 | CODE11:`600c` | CODE11:`602c` |
| `6f` | CosDiv | Palette | 0 | CODE11:`6044` | CODE11:`6064` |
| `70` | Graph | MemorySegment | 30 | CODE1:`809a` | CODE1:`809a` |
| `71` | Joystick | Intersections | 0 | CODE11:`2734` | CODE11:`2734` |

See [GRAPH-CONTRACT.md](GRAPH-CONTRACT.md) for every identified original
Graph branch, native signatures, return/lifetime evidence and remaining gaps.

The Hoyle 2 0.021 comparison now recovers all 114 targets as well; these are
recorded as `original_021_target` in [kernels.json](kernels.json). Its Graph
entry is CODE1:8092. See [HOYLE2.md](HOYLE2.md) for native and reference results.
