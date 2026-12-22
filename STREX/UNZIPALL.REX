/* UNZIPALL.REX - unpacks every .ZIP in a folder into a folder of its own,
   with ST-Opus running UNZIP for each.
   Copyright (c) 2026 Francis C Bullen. MIT licence (see LICENSE.TXT).

     RX UNZIPALL C:\DOWNLOAD D:\UNPACKED
     RX UNZIPALL C:\DOWNLOAD D:\UNPACKED C:\BIN\UNZIP.TTP

   GAMES.ZIP goes into D:\UNPACKED\GAMES.  UNZIP is found on $PATH unless
   the third word says where it is.  What UNZIP prints is shown under each
   file's name.                                                             */

stopus = 'C:\APPS\STOPUS\STOPUS.PRG'    /* started when it isn't running */

parse arg from to unzip .
if from = '' | to = '' then do
    say 'RX UNZIPALL zip-folder unpack-folder [unzip-program]'
    exit 5
end
if unzip = '' then unzip = 'UNZIP'
options results
options failat 21
if ~start() then exit 20

address 'STOPUS.1'
'PATH LEFT "'from'"';  if rc > 0 then do; call why; exit 10; end
'PATH RIGHT "'to'"';   if rc > 0 then do; call why; exit 10; end
'FILES LEFT *.ZIP'
zips = result
if zips = '' then do; say 'No .ZIP files in' from; exit 5; end
'PATH LEFT'; from = result              /* both end in \ now */
'PATH RIGHT'; to = result

done = 0; failed = 0
do while zips ~= ''
    parse var zips name '0a'x zips
    dir = left(name, lastpos('.', name) - 1)
    'SOURCE RIGHT'
    'DIRS RIGHT' dir
    if result = '' then 'MAKEDIR' dir
    'SOURCE LEFT'
    'MESSAGE Unpacking' name
    'EXECUTE' unzip '-o "'from || name'" -d "'to || dir'"'
    if rc = 0 then do
        say name '->' to || dir
        out = result
        do while out ~= ''
            parse var out line '0a'x out
            say '   ' line
        end
        done = done + 1
    end
    else do
        say name': UNZIP failed (code' rc')'
        failed = failed + 1
    end
end
'RESCAN RIGHT'
say done 'unpacked,' failed 'failed'
if failed > 0 then exit 5
exit 0

/* is ST-Opus there? */
start:
    if show('P', 'STOPUS.1') then return 1
    address command 'RUN' stopus
    do 40 until show('P', 'STOPUS.1'); call delay 25; end
    if show('P', 'STOPUS.1') then return 1
    say 'ST-Opus could not be started: change its path at the top of UNZIPALL.REX,'
    say 'and check that REXXD is running.'
    return 0

why:
    'ERROR'
    say result
    return
