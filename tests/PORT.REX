/* tests/PORT.REX - ST-Opus's STREX port, every command, against
   build/sthost (tests/RUN.SH sets up the folders it uses).
   Copyright (c) 2026 Francis C Bullen. MIT licence (see LICENSE.TXT). */
address 'STOPUS.1'
options results
options failat 21
nl = '0a'x

call c 'VERSION'
call c 'HELP'; say '  ->' words(translate(last, ' ', nl)) 'commands'
call c 'SOURCE'
call c 'SOURCE RIGHT'
call c 'SOURCE LEFT'
call c 'PATH'
call c 'PATH DEST'
call c 'FILES'
call c 'DIRS'
call c 'ENTRIES'
call c 'FILES *.TXT'
call q 'INFO A.TXT'; say '  ->' word(last, 1) word(last, 4) word(last, 5)
call c 'INFO NOPE.TXT'
call q 'FREE' ; say '  -> a number:' datatype(last, 'W')

say '-- selecting'
call c 'SELECT *.TXT'
call c 'SELECTED'
call c 'NONE'
call c 'ALL'
call c 'TOGGLE'
call c 'COPY'
call c 'ERROR'

say '-- copy, overwrite'
call c 'SELECT *.TXT'
call c 'COPY'
call c 'FILES DEST'
call c 'SELECT A.TXT'
call c 'COPY'
call c 'ERROR'
call c 'OVERWRITE'
call c 'OVERWRITE ON'
call c 'SELECT A.TXT'
call c 'COPY'
call c 'OVERWRITE OFF'

say '-- makedir, rename, clone, protect, move, delete'
call c 'MAKEDIR NEW'
call c 'DIRS'
call c 'MAKEDIR NEW'
call c 'RENAME B.TXT C.TXT'
call c 'FILES'
call c 'CLONE A.TXT D.TXT'
call c 'CLONE A.TXT D.TXT'
call c 'SELECT D.TXT'
call c 'PROTECT ON'
call q 'INFO D.TXT'; say '  ->' word(last, 4)
call c 'SELECT D.TXT'
call c 'PROTECT OFF'
call q 'INFO D.TXT'; say '  ->' word(last, 4)
call c 'SELECT D.TXT'
call c 'MOVE'
call c 'FILES'
call c 'FILES RIGHT'
call c 'SOURCE RIGHT'
call c 'SELECT D.TXT'
call c 'DELETE'
call c 'FILES'
call c 'SOURCE LEFT'
call c 'SELECT NEW'
call c 'DELETE'
call c 'DIRS'

say '-- folders'
call c 'SELECT SUB'
call c 'GETSIZES'
call q 'CHECKFIT'; say '  ->' word(last, 1) word(last, 3)
call c 'COPY'
call c 'PATH RIGHT C:\DST\SUB'
call c 'FILES RIGHT'
call c 'PARENT RIGHT'
call c 'ROOT RIGHT'
call c 'PATH RIGHT "C:\DST"'
call c 'PATH LEFT C:\NOWHERE'
call c 'ERROR'
call c 'PATH LEFT'
call c 'SWAP'
call c 'PATH LEFT'
call c 'SWAP'
call c 'RESCAN BOTH'

say '-- finding'
call c 'NONE'
call c 'HUNT *.DOC'
call c 'HUNT *.XYZ'
call c 'SEARCH needle'
call c 'SELECT C.TXT'
call c 'SEARCH needle'

say '-- running'
call c 'EXECUTE C:\BIN\ECHO.TTP hello world'
call c 'EXECUTE C:\BIN\FAIL.TTP'
call c 'ERROR'
call c 'EXECUTE C:\BIN\NOPE.TTP'
call c 'ERROR'
call c 'SELECT A.TXT'
call c 'EXECUTE C:\BIN\ECHO.TTP {o} in {s}'
call c 'SHELL echo one; echo two'
call c 'BUTTON 9 9'
call c 'BUTTON 6 4'
call c 'BUTTON 1 1'
call c 'SELECTED'
call c 'BUTTON 2 1'

say '-- settings'
call c 'FILTER *.TXT'
call c 'FILES'
call c 'FILTER OFF'
call c 'FILES'
call c 'OUTPUT'
call c 'OUTPUT FILE'
call c 'OUTPUT WINDOW'
call c 'OUTPUT LOUD'
call c 'MESSAGE all done'
call c 'SELECT *.TXT'
call c 'DESELECT C.TXT'
call c 'SELECTED'
call c 'DATESTAMP'
call c 'SELECT A.TXT'
call c 'HIDE ON'
call c 'SELECT A.TXT'
call c 'PRINT'
call c 'ERROR'
call c 'NONE'
call c 'RESCAN LEFT'
call c 'HEXREAD A.TXT'
call c 'ICONIFY'
call c 'UNICONIFY'
call c 'TOFRONT'
call c 'SAVECONFIG C:\T.INF'
call c 'LOADCONFIG C:\T.INF'
call c 'READ A.TXT'
call c 'NOPE'
call c 'QUIT'
exit 0

/* the same, without showing RESULT (it has today's date, or free space) */
q:
    parse arg cmd
    drop result
    interpret "'"cmd"'"
    r = rc
    last = ''
    if symbol('RESULT') = 'VAR' then last = result
    say left(cmd, 34) r
    return

/* run a command and show RC and RESULT (lines joined with |) */
c:
    parse arg cmd
    drop result
    interpret "'"cmd"'"
    r = rc
    if symbol('RESULT') = 'VAR' then do
        last = result
        say left(cmd, 34) r '['translate(last, '|', nl)']'
    end
    else do
        last = ''
        say left(cmd, 34) r
    end
    return
