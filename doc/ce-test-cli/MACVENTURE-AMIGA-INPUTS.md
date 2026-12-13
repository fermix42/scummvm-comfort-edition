# Amiga MacVenture original game inputs

The engine reads supported original game files directly, including their original
Amiga interpreter executable, `resources` configuration and game-supplied
`fonts/topaz6/8`. Keep the original directory layout when copying the game files.
No preparation or conversion utility is required. The engine never writes derived
resources into the game directory.

Prepared installations are unsupported. Extracted replacement resources do not
substitute for the supported original game files.

Kickstart, Workbench, separately extracted operating-system resources and system
fonts are not required. CE includes a GPL-licensed classic Topaz remake rendered
by the shared Amiga font implementation and an independently drawn system arrow.
Game-specific busy pointers, command artwork, menu strings, certificate fields
and text tables are read from supported original interpreter versions in memory.

The public font source and its original license notice are in `LICENSES/Topaz.txt`.
The CE Classic Topaz 8 font and normal pointer are members of `macventure.dat`,
which must match the executable and is included in the complete CE distribution.
Keep it beside the executable or in the configured extra-data directory. Older
Macintosh-only bundles are rejected for Amiga games with replacement instructions.
The original game font and interpreter resources remain required; no system
resource download or extraction step is introduced. Unsupported or incomplete game inputs produce an actionable
error identifying the missing original game data.
