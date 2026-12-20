# rules for anyone working here

- never modify a `.cnv` or other game script in the original game folders or the shipped data, and no
  patching of script content at runtime in the game. throwaway copies used for testing may be edited
  (`tools/winetrace/startat.py`, scene setups).
- the bundles carry the source scripts unmodified: `<game>_cnv.bin` holds them decoded, the same lines
  as the source file, and `tests/shell/cnvpack_source_test.py` fails on any difference.
- every newton and inertia function that is used is ported 1:1: branches, behaviour, quirks, bugs and
  parameter types (exact integer and float widths, signedness, x87 precision, struct layouts), also
  branches no replay reaches. shapes no script creates are not ported, and calling one fails visibly.
- the whole engine is held to the same standard against both `bloomoo.dll`s: every class, script method,
  property, filter, signal and name the parser knows, branch by branch, per game in the `_rikn` and
  `_rikwa` split.
- comparisons with the original run under wine with the game's own `msvcr80`, `msvcp80` and `msvcm80` forced
  native (`tools/winetrace/run_wine.sh`), and the `loaddll` trace is checked: wine's builtin crt is not
  the original's.
- `RiKN-Original`, `RiKN-Patched`, `RiKwA-Original` and `RiKwA-Patched` next to this repository are
  read only.
- one engine for every game of the series (six planned: rikn, rikwa, riwc and more), no duplicated code.
  each game's `bloomoo.dll` is its own version: functions can be the same, differ, be added or be missing.
  compare every function against the other games' dlls (`tools/ghidra/dllpair.py`, then REA). identical
  code is shared; where a game's dll differs the logic splits so each game matches its own dll exactly,
  and the `.cpp` files split too, with the game as suffix (`_rikn`, `_rikwa`, `_riwc`, ...).
- the other dlls a game ships (riwc: `Sekai.dll`, `World.dll`, its `sndDLL.dll`) are decompiled and ported
  too, every function 1:1; what no script of that game reaches is marked "unreachable in <game>" with the
  xrefs as proof. only newton and inertia leave unused functions unported.
- never guess: every function is decompiled with the REA ghidra mcp before it is written.
- parity is 1:1 and complete: branches, behaviour, every bug and every crash, unless the owner says
  otherwise. the web fps improvements stay.
- riwc's base is `RiWC-Patched` (its dll, `Wehikul.exe` and data), as rikwa's is `RiKwA-Patched`.
- a new game's port starts only after every open todo is done. `RiWC-Original` and `RiWC-Patched` are
  read only, like the other game folders.
