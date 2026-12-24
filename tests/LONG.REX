/* tests/LONG.REX - long file names, against build/sthost: C: takes long
   names, D: is a TOS drive with 8.3 names (tests/RUN.SH sets them up).
   Copyright (c) 2026 Francis C Bullen. MIT licence (see LICENSE.TXT). */
address 'STOPUS.1'
options results
options failat 21
nl = '0a'x

call c 'PATH LEFT C:\LONG'
call c 'PATH RIGHT D:\'
call c 'SOURCE LEFT'
call c 'FILES'
call c 'DIRS'
call c 'FILES *.html'
call q 'INFO My first long file name.txt'; say '  ->' word(last, 1) word(last, words(last))
say '-- to the 8.3 drive'
call c 'SELECT My first long file name.txt'
call c 'COPY'
call c 'ERROR'
call c 'SELECT short.txt'
call c 'COPY'
call c 'FILES RIGHT'
call c 'SELECT Old Photos'
call c 'COPY'
call c 'ERROR'
say '-- making long names'
call c 'MAKEDIR A long folder name'
call c 'RENAME "My first long file name.txt" "My first long file name, changed.txt"'
call c 'CLONE page.html "page copy.html"'
call c 'FILES'
call c 'SOURCE RIGHT'
call c 'MAKEDIR A long folder name'
call c 'ERROR'
call c 'MAKEDIR NEWDIR'
call c 'RENAME short.txt "a long name.txt"'
call c 'ERROR'
call c 'SOURCE LEFT'
say '-- long names to programs'
call c 'SELECT My first long file name, changed.txt'
call c 'EXECUTE C:\BIN\ARGS.TTP {f}'
call c 'SELECT page.html'
call c 'SELECT page copy.html'
call c 'EXECUTE C:\BIN\ARGS.TTP {O}'
call c 'HUNT *.txt'
call c 'QUIT'
exit 0

/* the same, without showing RESULT (it has today's date) */
q:
    parse arg cmd
    drop result
    interpret "'"cmd"'"
    r = rc
    last = ''
    if symbol('RESULT') = 'VAR' then last = result
    say left(cmd, 44) r
    return

c:
    parse arg cmd
    drop result
    interpret "'"cmd"'"
    r = rc
    if symbol('RESULT') = 'VAR' then do
        last = result
        say left(cmd, 44) r '['translate(last, '|', nl)']'
    end
    else do
        last = ''
        say left(cmd, 44) r
    end
    return
