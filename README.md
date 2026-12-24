# ST-Opus

A Directory Opus 4 style dual-lister file manager for Atari ST GEM.
Runs on TOS 1.x - 4.x and is friendly to MultiTOS / MiNT with N.AES or XaAES, and MagiC.

- Two text-only file listers: the one with the red title is the source, the other the destination
- A 6 x 7 bank of configurable buttons plus drive buttons, each with a left- and right-mouse function
- Buttons run built-in commands (Copy, Move, Delete, Hunt, Search, Read, Hex Read, Check Fit...),
  TOS programs, GEM applications or shell command lines, with `{f} {F} {o} {O} {s} {d} {r}` codes
- Prefs menu to edit buttons, choose where command output goes (window, file, console or nowhere)
  and set options; settings are saved to `STOPUS.INF`
- Under MiNT, programs run in the background with their output collected in a window
- Long file names under MiNT/SpriNT (up to 127 characters); 8.3 names on plain TOS and TOS drives,
  and no long names are ever forced onto an 8.3 drive
- Colour in 256+ and 16 colours, the AmigaOS 2.04 palette in ST medium (with patterns for the
  in-between shades), black and white in ST high
- A [STREX](https://github.com/FrankBRetro/STREX) port, `STOPUS.1`, so scripts can drive the listers,
  copy, move, delete, hunt, search and run programs; `STREX/` has two example scripts

See [STOPUS.TXT](STOPUS.TXT) for the full manual.

## Building

Needs the m68k-atari-mint cross tools with MiNTLib and GEMlib:

    make                      # STOPUS.PRG for any 68000 machine
    make CPU=-m68020-60       # 68020+ (TT / Falcon) build
    make install              # STOPUS/ folder ready to copy to the Atari
    make test                 # tests the STREX port on this machine (needs STREX's host
                              # build in ../STREX)

## Licence

MIT - see [LICENSE.TXT](LICENSE.TXT). Copyright (c) 2026 Francis C Bullen.

ST-Opus uses MiNTLib and GEMlib under their own licences. It is an independent program
inspired by the look of Directory Opus 4 for the Amiga and contains no Directory Opus code;
"Directory Opus" is a trademark of its owner.
