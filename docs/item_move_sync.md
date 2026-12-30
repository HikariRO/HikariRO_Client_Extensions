# HikariRO Item Move Sync — 27.2.6.0 test

Use the paired emulator branch `hro_item_move_sync` (PACKETVER 20250604).
Install the x86 DLL beside `raghikari.exe`. No new EXE patches, Lua edits,
custom overlay, chat command or API. Do not modify DATA.ini. Use the existing
WARP profile with DataFolderFirst, which is present in HikariRO v1 and
hikariro v2 profiles; verify the deployed EXE actually has it enabled.

The extension reuses the already installed network hooks. It checks the
existing supported PE timestamp/image-size fingerprint and recognizes the
exact 23-byte plain map login (0x0436) and 2-byte LoadEndAck (0x007d) only
after successful native sends. It never writes/replays data on that game
socket. A single background worker connects to the same IPv4 map peer on a
new short-lived socket, using an 8-second total network deadline. No remote
endpoint or auth token is written to disk, displayed or logged. The read-only
request uses the existing map login token to tie the request to an active
session; no new credential or API key. Credentials in the capture are
cleared at close or replacement. No new executable memory hooks, offsets or
calls to an undocumented viewer ABI are introduced.

The native table `data/itemmoveinfov5.txt` is the persistent cache. Its first
line is a recognized native comment, followed by canonical numeric rows
in the original native order. On changed revision only, a complete bounded
response is validated, written to a unique temporary file, re-read, verified
and atomically replaced. An original non-extension loose file is copied once
to `data/itemmoveinfov5.hro-original.txt`. A corrupt, inaccessible or
incomplete response never replaces the previous file. A missing/invalid
local file advertises revision zero. The server replies with no catalogue
when its revision matches. Maximum count is 65,536 and the wire record is
five bytes. Existing server-side restrictions remain authoritative.

**Native display limit:** the client may cache its own file parser at startup.
The extension does not guess an undocumented reload function. After initial
sync (or a DB change), fully close and relaunch the client to guarantee it
has another chance to read the new native file. Live reloading within the
same process is not verified/implemented. If the active WARP profile does
not prioritize loose data, the native GRF copy may still override this file.
No additional UI is introduced.

First sync shortly after map load, unchanged check every five minutes only
while an authenticated map connection is present. For a network/unsupported
server error one retry occurs after 30 seconds; two failures suspend until
next map login. An explicit retry response waits 30 seconds. Disconnect
clears session credentials and stops polling. No resource work on item
hover; no new game-frame timer. The server builds the snapshot only on
item DB initialization/reload. An unchanged check is 56 application bytes
plus TCP/IP overhead. The eight bits represent base static restrictions,
not item-instance Bound/Rental, GM override, spouse exceptions or other
contextual restrictions.

## QA before promotion

- First login: no new window, chat noise, client startup delay or changes to
  the game socket. Confirm valid native cache file and optional backup.
- Relaunch and inspect ID 5373, custom/high IDs, no-restriction item. Compare
  with the effective server DB. Test native tooltip with actual item instances.
- Relog unchanged, verify no file rewrite and a small network response.
- Change a test item and reload DB, check file revision after relog or up to
  five minutes. Fully relaunch and verify the native tooltip.
- Disconnect or switch character during transfer; previous good file stays
  available. Test incomplete/incorrect revisions, locked/readonly path,
  original file backup, two game clients, and an older unsupported server.
- Regression-test attendance, card/fishing albums, cooking, storage and
  normal native trading. Verify actual network, CPU and peak memory on VPS.
- Use only the successful existing Windows x86 verified artifact pipeline;
  this branch adds portable cache tests and a Windows loopback test for actual TCP, native file replacement, backup, unchanged revision and malformed responses without removing scans.

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror tests/item_move_sync_test.c -o /tmp/item_move_sync_test
/tmp/item_move_sync_test
```

Rollback: close game, restore old DLL and backed-up original file, or
remove the generated file if the original was only in GRF.
