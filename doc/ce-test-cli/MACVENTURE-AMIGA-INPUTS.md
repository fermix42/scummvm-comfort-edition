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
The font and pointer are compiled into CE, so they require no extra download or
installation step. Unsupported or incomplete game inputs produce an actionable
error identifying the missing original game data.
