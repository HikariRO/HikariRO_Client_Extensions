# HikariRO Daily Attendance

Test with the emulator branch `hro_daily_rewards_test` and this extension
branch `hro_daily_rewards_ui`. The two revisions are intended to be deployed
together for the full feature set. An older daily-attendance DLL still opens
catalogues but does not display reward binding or rental metadata.

## Build and installation

Compile the actual x86 source in `HRO_Fishing_UI` using Visual Studio Build
Tools with the Desktop development with C++ workload:

```bat
HRO_Fishing_UI\build_x86.bat
```

Back up the installed `ddraw.dll` and install the new root-level
`ddraw.dll` beside `raghikari.exe` once. Do not copy any data files or modify
the EXE, GRF, Lua/LUB, or DATA.ini. The existing DLL's Fishing HUD, Album,
Card Album, Cooking Recipe Book and Storage filters remain in the same build.

The original Attendance Check menu button requests UI type 5 in packet
0x0A68. The emulator exclusively owns the monthly configuration and sends
the catalogue as private 0x008e messages. The DLL opens a separate owned
Win32 window only after a complete catalogue (1–31 entries) arrives. It does
not call the stock Attendance window or open during login. The 526x384
base layout uses compact pale-blue beveled controls, an eight-column grid
and classic small game typography; it adapts to a smaller game window.
Once its icons are loaded, it repaints only on catalogue/claim changes,
selection, resize or normal Windows repaint requests.

- Existing official slot BMPs `check_attendance/bt_slot_a.bmp` and
  `bt_slot_b.bmp` are loaded from loose data or the client's DATA.ini GRFs.
- Official item icons resolve through installed itemInfo and GRFs with an
  AegisName fallback. Nothing is copied into the extension repository.
- Missing/unsupported graphics degrade to text and a placeholder, without
  affecting entitlement or item delivery.
- The current client, 20250604, uses the plain two-byte native 0x0AEF claim
  packet; the server explicitly rejects custom obfuscated configurations.
  This does not replay packets or type a chat command. Future client builds
  need compatibility testing.
- The Attendance popup uses the same layered/topmost rendering approach as
  the existing albums and recipe book, without stealing the game's focus.
  Transient foreground loss does not hide it; a verified switch to another
  app hides it after 250 ms. Closing it manually remains distinct from hiding
  during Alt-Tab. Duplicate catalogue serials are ignored. The HUD also
  maintains TOPMOST placement while the game has focus, independent of
  window geometry and visibility, without activating or repainting on every
  Z-order update. It does not raise over a different foreground application.
- A claim response never reopens a closed window. Timeout/reload/day rollover
  requires reopening with the native button, rather than retrying blindly.
- Existing stock packet filtering is unchanged; the daily parser independently
  reassembles private records, including fragmented headers and payloads.
  Complete daily packets and identifiable fragments are removed from chat.
  A fragment split before the distinctive marker can be recognized is kept
  byte-for-byte to avoid damaging unrelated game traffic.

### Verified test builds

The branch's GitHub Actions workflow compiles the x86 DLL with the
`ddraw_version.rc` resource (HikariRO, product name and version; build channel
is prerelease). Building locally includes the same resource. Increment the
resource version when releasing a new extension version; the SHA-256 and Git
commit identify each individual build.

The workflow runs the protocol tests and scans the actual built DLL with an
updated Microsoft Defender. It records the hash, build metadata and provenance
attestation. An independent Linux job verifies the same hash and attestation,
updates ClamAV's official signatures, and scans that exact file. A detection,
scan error, invalid hash or failed attestation prevents the official artifact
from being published. The intermediate `candidate-NOT-FOR-USE` artifact is not
a distribution; it is deleted after the checks (or expires after one day if
cleanup is interrupted).

Only use the final `HikariRO-Attendance-ddraw-x86` artifact after reviewing its
successful workflow. It includes `ddraw.dll`, `SHA256SUMS.txt`,
`BUILD-INFO.txt`, and the two scan reports. For example, on Windows use
`Get-FileHash .\ddraw.dll -Algorithm SHA256` to compare with the manifest.
With an authenticated GitHub CLI, verify its provenance using:

```sh
gh attestation verify ddraw.dll --repo HikariRO/HikariRO_Client_Extensions --signer-workflow HikariRO/HikariRO_Client_Extensions/.github/workflows/build-daily-rewards-x86.yml
```

The version resource and provenance attestation are **not** Authenticode code
signing; neither they nor clean antivirus results guarantee that Chrome will
remove a download warning or that a file is free of all threats. See
[Chrome download warning review](chrome_download_review.md) for the incident
report and publisher-side next steps. Keep Safe Browsing enabled.

### Wire format

Each private message has the exact prefix `HRODAILY|` and terminator `;`.
Fields are pipe-delimited:

- B: serial, server date (YYYYMMDD), cycle end, claimed, configured count,
  eligible count, can claim (0/1).
- R: serial, consecutive day (1-based), numeric item ID, amount, display
  name, AegisName fallback.
- M: serial, consecutive day (1-based), bound type (0 None, 1 Account,
  2 Guild, 3 Party, 4 Character), rental duration in minutes (0 permanent).
  Sent after each R. A legacy catalogue without M is accepted, but if any
  M is supplied the entire metadata set must be valid and complete.
- E: serial. Publish only a complete unique catalogue.
- S: serial, claimed count, can claim, result (1 collected, 2 inventory,
  3 reopen, 4 progress save failure).
- X: serial. Close when the server invalidates the offer.

The DLL never decides which reward is granted; no date, day, item, amount,
or account ID is sent with the native claim.

### Item preview (right-click)

The 20250604 client does not expose a documented item-preview or navigation
API in the extension's existing DirectDraw/network integration. Calling
undocumented EXE addresses or injecting a fabricated inventory item would
risk crashes and incorrect instance data, so this build retains the separate
HikariRO preview instead of guessing at the native viewer's ABI.

The preview reads the existing English itemInfo source in read-only mode,
preserving recognized color codes, blank lines, line separators and visible
NAVI labels. It does not execute Lua. Right-click uses the item's collection
BMP if installed, falling back to its inventory icon at native size. The
preview retains its independent drag/scroll/foreground behavior and keeps
server-configured binding and rental duration visible above the description.
The base item's weight and other details are rendered when present in the
local description. For account/character bound or rental rewards it also
shows the normal-player no-drop/no-trade restriction (GM permissions can
override it). It does not invent the native viewer's additional
instance-specific move restrictions. If the rich reader cannot parse a local
description, the previous text lookup remains available.

Valid NAVI labels are colored/underlined. Clicking a label copies the
validated map and coordinates as plain text and shows the destination.
It does **not** open the game's native Navigation window or send a command.
Malformed navigation targets are rendered without an active link. Unknown
markup, compiled-only itemInfo and native-only details are not guaranteed
to render identically; no client files must be added or edited.

### QA checklist

- Login/relog: no window opens; optional chat reminder only.
- Original menu icon: all configured rewards show, with actual item icons,
  names, quantities and status; reopen after close. Test all 31 cells and
  the compact Claim/Close hit areas, including scaled-down game windows.
- Claim once, click repeatedly, change characters: exactly one account reward
  per server day; count persists across server restart.
- Right-click an item to see its local description and server-configured
  binding and duration (e.g. Binding: Account; Rental: 7 days). Permanent
  rewards show Duration: Permanent. The information stays visible when
  scrolling; the duration is the configured rental length, not a countdown.
  Test a legacy server without metadata and confirm that no binding/duration
  is inferred. Drag both windows and verify the information window remains
  above the calendar.
- Right-click an unclaimed Small Mana Potion: check collection artwork, colored
  Weight line, paragraph spacing, separators, and NPC labels without raw INFO
  tags. Click a valid NPC label and verify the clipboard contains its map and
  coordinates; the preview must not start navigation or send chat. Test long
  descriptions, no collection BMP, no local description, and rental rewards.
- Full inventory/weight: no reward or progress consumed; retry when free.
- Reload YAML while open: claim rejected, reopen for fresh catalogue.
- Test 28, 29, 30 and 31 configured consecutive days; short months disable
  out-of-month slots, February leap-year handling is server-authoritative.
- Leave the window open for at least 30 seconds; move/click inside it and
  back in the game. Check that the popup stays in front of the game even
  when the game receives mouse input, and that it does not flicker or steal
  focus.
- Test warp/death/NPC interaction, switching characters, minimizing,
  alt-tab and small windowed game resolution. After pressing X, Alt-Tab back
  to the game and confirm it stays closed until the menu button is pressed.
- Smoke-test existing fishing, card, cooking and storage features.
- Confirm the DLL build and test in the actual 20250604 client; portable
  parser tests alone cannot prove Win32 rendering or packet-hook behavior.

Portable protocol tests (Linux/GCC):

```sh
gcc -std=c11 -O2 -Wall -Wextra -Werror tests/daily_protocol_test.c -o daily_protocol_test
./daily_protocol_test
gcc -std=c11 -O2 -Wall -Wextra -Werror tests/item_preview_test.c -o item_preview_test
./item_preview_test
```
