/* BACKUP.REX - copies the files that match a pattern from one folder to
   another with ST-Opus, checking first that they fit.
   Copyright (c) 2026 Francis C Bullen. MIT licence (see LICENSE.TXT).

     RX BACKUP C:\WORK D:\BACKUP *.C
     RX BACKUP C:\WORK D:\BACKUP *.* NEW

   Files already in the backup folder are left alone, unless the last word
   is NEW: then they are replaced.  Folders that match are copied with
   everything in them.                                                     */

stopus = 'C:\APPS\STOPUS\STOPUS.PRG'    /* started when it isn't running */

parse arg from to pattern mode .
if from = '' | to = '' then do
    say 'RX BACKUP from-folder to-folder [pattern] [NEW]'
    exit 5
end
if pattern = '' then pattern = '*.*'
options results
options failat 21
if ~start() then exit 20

address 'STOPUS.1'
'PATH LEFT "'from'"';  if rc > 0 then do; call why; exit 10; end
'PATH RIGHT "'to'"';   if rc > 0 then do; call why; exit 10; end
'SOURCE LEFT'
'NONE'
'SELECT' pattern
n = result
if n = 0 then do; say 'Nothing in' from 'matches' pattern; exit 5; end
'CHECKFIT'
parse var result need free fits .
if fits ~= 'FITS' then do
    say 'There is no room:' need % 1024'K is needed and' free'K is free in' to
    exit 10
end

'OVERWRITE'
was = result
if upper(mode) = 'NEW' then 'OVERWRITE ON'
else 'OVERWRITE OFF'
'MESSAGE Backing up' n 'item(s) to' to
'COPY'
code = rc
if code = 0 then say result 'of' n 'copied to' to
else call why
'OVERWRITE' was
exit code

/* is ST-Opus there? */
start:
    if show('P', 'STOPUS.1') then return 1
    address command 'RUN' stopus
    do 40 until show('P', 'STOPUS.1'); call delay 25; end
    if show('P', 'STOPUS.1') then return 1
    say 'ST-Opus could not be started: change its path at the top of BACKUP.REX,'
    say 'and check that REXXD is running.'
    return 0

why:
    'ERROR'
    say result
    return
