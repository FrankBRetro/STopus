# ST-Opus 1.1

New since 1.0:

- **STREX port, `STOPUS.1`**: scripts can drive the listers and the
  selection, run file commands without dialogs, get Hunt and Search
  results, run programs with `EXECUTE` and `SHELL` (which wait for the
  program and return its exit code and output), and change buttons and
  settings. `STREX\BACKUP.REX` and `STREX\UNZIPALL.REX` are examples.
  Needs STREX's `REXXD.PRG`; without it there is no port.
- **4 colour screens**: the in-between Opus colours are drawn as checker
  patterns of the AmigaOS 2.04 pens. 16 colours and more are unchanged.
- **Iconify**, natively where the AES has it, else as a small window. No
  size box any more, so no empty bar down the right on AES 4.0.
- The status line shows the time to the minute and is redrawn only when it
  changes.
