#!/bin/sh
# Copyright (c) 2026 Francis C Bullen. MIT licence (see LICENSE.TXT).
# ST-Opus's STREX port: tests/PORT.REX against build/sthost, with STREX's
# own host RX and REXXD.
#   sh tests/RUN.SH build/sthost ../STREX/build
H=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
T=$(cd "$(dirname "$0")" && pwd)
if [ ! -x "$2/rx" ] || [ ! -x "$2/rexxd" ]; then
    echo "port: not tested, no $2/rx and rexxd (make in STREX)"; exit 0
fi
B=$(cd "$2" && pwd)
W=$(mktemp -d /tmp/stopus.XXXXXX)
RD=; SH=
trap 'kill $RD $SH 2>/dev/null; chmod -R u+w "$W"; rm -rf "$W"' EXIT
STREX_DIR=$W/s; STOPUS_ROOT=$W/root; TMPDIR='C:\TMP'; export STREX_DIR STOPUS_ROOT TMPDIR
unset TEMP
mkdir -p "$W/s" "$W/root/C/SRC/SUB" "$W/root/C/DST" "$W/root/C/BIN" "$W/root/C/TMP"
printf 'hello\n' > "$W/root/C/SRC/A.TXT"
printf 'one\nfind the needle\nthree\n' > "$W/root/C/SRC/B.TXT"
printf 'a doc\n' > "$W/root/C/SRC/SUB/C.DOC"
printf '#!/bin/sh\necho "$@"\n' > "$W/root/C/BIN/ECHO.TTP"
printf '#!/bin/sh\necho oops\nexit 3\n' > "$W/root/C/BIN/FAIL.TTP"
printf '#!/bin/sh\nexec /bin/sh "$@"\n' > "$W/root/C/BIN/SH"
chmod +x "$W/root/C/BIN/"*
cd "$W" || exit 1                   # anything written by host paths lands here
"$B/rexxd" & RD=$!
n=0; while [ ! -S "$W/s/REXXD" ] && [ $n -lt 50 ]; do sleep 0.1; n=$((n+1)); done
"$H" 'C:\SRC' 'C:\DST' > "$W/name" 2> "$W/err" & SH=$!
n=0; while [ ! -s "$W/name" ] && [ $n -lt 50 ]; do sleep 0.1; n=$((n+1)); done
"$B/rx" "$T/PORT.REX" > "$W/out" 2>&1 < /dev/null
n=0; while kill -0 $SH 2>/dev/null && [ $n -lt 30 ]; do sleep 0.1; n=$((n+1)); done
if grep -q UNEXPECTED "$W/err"; then cat "$W/err"; echo "FAIL: a dialog or alert came up"; exit 1; fi
if kill -0 $SH 2>/dev/null; then echo "FAIL: QUIT didn't end it"; exit 1; fi
if diff "$T/PORT.EXP" "$W/out"; then echo "port: passed"; else echo "FAIL: port"; exit 1; fi

# the scripts in STREX/, against a new ST-Opus
mkdir -p "$W/root/C/BAK" "$W/root/C/ZIPS" "$W/root/C/OUT"
printf 'zip 1\n' > "$W/root/C/ZIPS/GAMES.ZIP"
printf 'zip 2\n' > "$W/root/C/ZIPS/TOOLS.ZIP"
printf 'old\n' > "$W/root/C/BAK/A.TXT"
# a stand-in UNZIP: -o zip -d folder; leaves a note in the folder
printf '#!/bin/sh\nz=$(echo "$2" | sed "s|^C:|$STOPUS_ROOT/C|")\nd=$(echo "$4" | sed "s|^C:|$STOPUS_ROOT/C|")\ncp "$z" "$d/NOTE.TXT" && echo "inflating: NOTE.TXT"\n' > "$W/root/C/BIN/UNZIP.TTP"
chmod +x "$W/root/C/BIN/UNZIP.TTP"
: > "$W/name"
"$H" 'C:\' 'C:\' > "$W/name" 2> "$W/err" & SH=$!
n=0; while [ ! -s "$W/name" ] && [ $n -lt 50 ]; do sleep 0.1; n=$((n+1)); done
S=$T/../STREX
{
"$B/rx" "$S/BACKUP.REX" 'C:\SRC' 'C:\BAK' '*.TXT'; echo "rc $?"
"$B/rx" "$S/BACKUP.REX" 'C:\SRC' 'C:\BAK' '*.TXT' NEW; echo "rc $?"
"$B/rx" "$S/BACKUP.REX" 'C:\SRC' 'C:\BAK' '*.XYZ'; echo "rc $?"
"$B/rx" "$S/UNZIPALL.REX" 'C:\ZIPS' 'C:\OUT' 'C:\BIN\UNZIP.TTP'; echo "rc $?"
cat "$W/root/C/BAK/A.TXT" "$W/root/C/OUT/GAMES/NOTE.TXT" "$W/root/C/OUT/TOOLS/NOTE.TXT"
} > "$W/out" 2>&1 < /dev/null
if grep -q UNEXPECTED "$W/err"; then cat "$W/err"; echo "FAIL: a dialog or alert came up"; exit 1; fi
if diff "$T/SCRIPTS.EXP" "$W/out"; then echo "scripts: passed"; else echo "FAIL: scripts"; exit 1; fi

# long file names: C: takes them, D: is an 8.3 TOS drive
mkdir -p "$W/root/C/LONG/Old Photos" "$W/root/D"
printf 'first\n' > "$W/root/C/LONG/My first long file name.txt"
printf 'short\n' > "$W/root/C/LONG/short.txt"
printf '<p>\n' > "$W/root/C/LONG/page.html"
printf 'jpg\n' > "$W/root/C/LONG/Old Photos/Beach 1987.jpg"
printf '#!/bin/sh\nfor a in "$@"; do printf "[%%s] " "$a"; done; echo\n' > "$W/root/C/BIN/ARGS.TTP"
chmod +x "$W/root/C/BIN/ARGS.TTP"
kill $SH 2>/dev/null; wait $SH 2>/dev/null   # the scripts' ST-Opus: the port must be STOPUS.1
STOPUS_SHORT=D; export STOPUS_SHORT
: > "$W/name"
"$H" 'C:\\' 'C:\\' > "$W/name" 2> "$W/err" & SH=$!
n=0; while [ ! -s "$W/name" ] && [ $n -lt 50 ]; do sleep 0.1; n=$((n+1)); done
"$B/rx" "$T/LONG.REX" > "$W/out" 2>&1 < /dev/null
ls "$W/root/D" >> "$W/out"
if grep -q UNEXPECTED "$W/err"; then cat "$W/err"; echo "FAIL: a dialog or alert came up"; exit 1; fi
if diff "$T/LONG.EXP" "$W/out"; then echo "long names: passed"; else echo "FAIL: long names"; exit 1; fi
