# HikariRO Equipment Enhancement — experimental renderer

Paired test branches: emulator `hro_endgame_equipment_qol`, extensions
`hro_equipment_enhancement_ui`. The client extension resource version is
27.3.7.0. The installed 20250604 client and its existing itemInfo / GRFs
provide item icons. No EXE, GRF, Lua/LUB or item DB changes are required.

## Architecture

The custom Enchant/Lapine entry points keep the existing script workflow,
inventory indices and server-side validation. A server-configured renderer in
`src/custom/hro_equipment_dialog.inc` substitutes only the outbound
presentation of the central functions. Ordinary NPC dialogs, native
Enchantment/Lapine handlers and the existing Attendance, Fishing, albums
and Recipe Book systems are unchanged. The extension cannot decide the
equipment, materials, random result or price; it sends the existing native
NPC select/next/close response when the user explicitly clicks a control.
Classic pre-menu Next prompts are collapsed into one visual selection screen.
This is a sequence of visual screens, not a reconstruction of the native
window or a new engine. The client does not drag game inventory objects.

No equipment handshake is sent at login. The prior synthetic chat
acknowledgement was implicated in a live unsupported-packet disconnect.
The server selects the default globally in `conf/import/battle_conf.txt`:
`hro_equipment_visual_ui: yes` enables the visual window;
`no` retains classic confirmation menus. There is no player command.
The first valid B record from the server opens the visual session.
Distribute DLL 27.3.7.0 or newer before enabling the visual setting.
Legacy H probes are ignored by the DLL, with no outgoing acknowledgement.
The renderer is locally disabled on disconnect and the server excludes
unsupported packet versions or nonzero packet-obfuscation keys.

Private 0x008e frames start with `HROEQUIP|` and end with `;`. Fields are
bounded and text is hexadecimal encoded to prevent delimiter collisions.
B starts a scoped session, L/T are text with optional item icon, I maps
rows to icons, A/R/E stage and publish a complete menu/action, K clears
details, X ends the visual flow. Obsolete H probes are ignored. Native responses:
0x00b8 (NPC ID and displayed ordinal, 255 cancel), 0x00b9 next, 0x0146 close.
The session and step must still match on click; duplicate clicks are blocked.
Incomplete catalogue/action frames are not submitted. Published visual menus do
not expire merely because the player is reading them. The paired map-server
keeps the native NPC timeout protection active for ordinary NPCs, exempting
only the exact live visual menu. An unanswered submitted action still fails
locally after eight seconds; no failed or stale action is replayed. A bounded per-socket receive filter retains fragmented candidates until the
private signature and terminator are validated. Private records never reach
normal chat in synchronous recv/WSARecv; rejected prefixes and ordinary bytes
are delivered in order. Overlapped receives continue to pass through unchanged. The window does not infer a player's entitlement.

The current implementation uses an independent owned Win32 window with a
compact scrollable equipment/choice view and details pane. Literal iconless
Cancel rows are hidden; the titlebar X is the sole cancellation control.
The footer contains only the main action. A binary Confirm/Cancel or Apply/Cancel menu is presented as
one direct confirmation button, keeping the server-provided ordinal. All
other choices (including page navigation) keep their original ordinals.
Result panels use a smaller size and details use wrapped-text heights.

The unified renderer is enabled by the server-wide configuration. A shared YAML preview is retained for
Lapine devices. Fixed Lapines, random enchants and resets publish
per-choice metadata via `@HROEQ3:BEGIN`, `@HROEQ3:ROW:<ordinal>`,
`@HROEQ3:ENDROW` and `@HROEQ3:END`, in the existing L/T transport.
Selecting a row only changes local details, including the actual costs,
result or pool, and current enchantment/next level where relevant. Apply
submits the original ordinal exactly once. Page navigation is nonmutating.
Missing or invalid matching preview data disables Apply. Guaranteed
enchants and both upgrade modes publish grouped metadata using
`@HROEQ4:BEGIN`, `@HROEQ4:ROW:<ordinal>:<inventory-key>`,
`@HROEQ4:ENDROW` and `@HROEQ4:END`. Each row starts with its actual
equipment identity; the left pane selects one inventory instance and
the right pane lists only that instance's enchantments or upgrade slots.
Selection is local; switching equipment clears the result selection.
The lower right pane shows the chosen result/cost. Apply requires an
explicit result selection and submits the original ordinal. A grouped
page contains at most 32 operations; groups are kept together when
possible. Older DLLs cannot apply grouped previews.
The custom enchantment entry point closes the native NPC dialog and
waits for its acknowledgement before starting a fresh controller event.
Official windows and crafting menus remain unchanged.
The owned non-topmost equipment window stays visible while the game is
visible, even when focus moves to another application; minimizing hides
it with the game. It does not force itself above other applications.
Normal random previews expose YAML outcome names, not inferred probability
weights. The shared YAML preview summarizes beyond 24 distinct ranges;
per-choice enchant result previews summarize beyond 42 names. This is a
display limit only, not a change to the actual rules.

## Deploy and test

1. Update the emulator test branch, build and restart the map server.
   The normal-random enchantment preview exports its outcome names from
   the loaded YAML; its execution/token semantics are unchanged.
2. Build the x86 DLL with `HRO_Fishing_UI/build_x86.bat`, or use the verified
   GitHub Actions artifact `HikariRO-Equipment-ddraw-x86` when the entire
   build/attestation/Defender/ClamAV workflow succeeds. Back up the previous
   DLL and replace it beside raghikari.exe with the game closed.
3. Relog and wait at least ten seconds. Confirm no disconnect, no
   automatic visual window, and normal inventory/Attendance use. Verify
   `hro_equipment_visual_ui: yes` on the test server, then open a custom
   item or enchantment NPC without any command. Set the global option
   to no and reload the battle configuration or restart the map server
   to test classic confirmation. Do not enable visual mode with older
   DLLs. If a submitted action receives no response, dismiss the failure and
   relog if the server still has an attached NPC script.
4. Test Infinity Star Essence 108675: menu, page changes, item identity,
   current options, range list, cards, refine/grade, cancel, repeat use,
   confirm once, changed inventory, and success/failure messages.
5. Test fixed Depth artifacts, accessories and Shadow Magic Books via
   their existing NPCs; eligible legacy quick-use devices always defer to
   the same confirmation, even when classic menus are selected. Check
   invalid equipment, no consumption before confirmation, and cancel. The
   Depth/Shadow NPC restrictions in the quick-use script are unchanged.
6. Test guaranteed, random, reset, random-upgrade and guaranteed-upgrade
   enchantment modes (including Garden and Signet). Close the native NPC
   introduction and confirm the independent window opens without a blank
   dialog. Check equipment on the left, its options on the right, two
   identical equipment copies, switching targets, no mutation before Apply,
   and the same costs/chances/slots as the classic renderer. Test clicking
   another application while the game stays visible and returning after
   minimizing/restoring.
7. Click or right-click visible equipment, enchantment, result and material
   icons, including after scrolling. The existing item-information viewer
   reads the installed itemInfo description and artwork; it is not the native
   inventory-instance tooltip and does not invent card/refine/random-option
   metadata. Row selection remains local. The viewer follows the equipment
   window, does not take focus, and closes with the current menu. Leave the
   window open for at least 65 seconds, then Apply or cancel; check the same
   native ordinal and no traffic or item consumption before Apply.
8. Test a classic client without the new DLL, official enchant/Lapine
   windows, cancellation, reload, logout, warp, death, double click, slow or
   incomplete records, scroll, drag, small game window, Alt-Tab, simultaneous
   unrelated traffic and existing Attendance/Card/Fishing/Cooking/Storage UI.
9. Do not merge either test branch until live in-game results are accepted.

Portable test:
`gcc -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function tests/equipment_protocol_test.c -o equipment_test && ./equipment_test`.
This validates record parsing, ignored legacy probes, fragmented private frame
suppression (including one-byte receives and malformed prefixes), invalid
steps, icon associations, grouped equipment/choice isolation and native action packet layout. It does not prove
Windows hook behavior or a full map-server build.

### Shared item information and Attendance (27.3.8.0)

- The item viewer shows the real item ID, and reads the literal database names, URLs and enable flags from installed `SystemEN/itemInfo.lua`. Official/server-specific and custom entries use the configured database. The extension never executes Lua; only validated explicit HTTP(S) links open on a user click. Navigation links keep their existing clipboard behavior.
- Attendance and its item viewer are owned non-topmost windows, remain visible when the game loses focus, and hide when the game is minimized or closed.
- Attendance resolves icons into a bounded batch, scans each GRF directory once per batch in DATA.ini order, and loads images on a worker; the UI publishes results together and retains unchanged icons on reopen. Missing assets still use placeholders.
- Equipment window titles are simply Enchant and Lapine.

### Compatibility catalogue (27.3.9.0)

The normal enhancement screen retains its existing rows and Apply behavior.
The **Compatible equipment** button opens a local, scrollable, read-only view;
Back restores the same action and selection. If no eligible inventory item
exists, the server's ordinary close-only result opens this list directly.
Clicking any catalogue row or icon opens the shared item-information viewer.
The player's actual actionable rows remain solely in the NPC menu.

Optional G/C records declare a bounded catalogue of up to 512 unique item IDs,
the no-eligible flag, inventory status and a short reason/name. They never
carry selection ordinals. Incomplete/malformed/stale records do not change
the menu; older DLLs ignore them. The data persists across page navigation
within the session, and successful result panels remain compact. Icons are
loaded using the existing bounded bitmap batch reader for visible uncached
rows. All catalogue inspection and Back interactions are local, without
additional server requests.

### Item information stacking (27.3.10.0)

The shared item viewer verifies its actual source owner and z-order every
HUD update. On show or repeated inspection it is raised within the game;
if covered by its source, it is placed directly above that source without
activating it or making it globally topmost. When the game is in the
background, unrelated foreground windows retain their stacking order.
When neither side has enough space, the default position minimizes overlap;
manual dragging, minimize/restore and closing the source remain unchanged.
The integration fixture checks actual z-order on overlapping catalogue
windows, repeated/changed inspection, source raises and Attendance focus
changes. This is a DLL-only correction with no server/protocol changes.

## 27.3.11.0: item-instance inspection

The existing item-information viewer now shows the authoritative card-slot
count, socket contents, current refine/grade and random options for an exact
equipment menu row. Card slots use blue borders and existing socket
enchantments beyond the physical card slots use amber borders. The
scrollable description starts with the actual instance data, followed by
the installed itemInfo description. The catalogue and result/material
icons show base item information only, so two copies of the same ID cannot
be confused. Special metadata is not interpreted as card IDs.

Optional S/V/W records provide read-only metadata; missing, malformed,
mismatched and incomplete snapshots are ignored without changing menu
ordinals. Snapshot names/options are rendered as literal text, never URL
or navigation markup. The existing native NPC action packets are unchanged.
The fixed Lapine selector also supports consultation of unowned devices:
the server supplies their compatibility list but no Apply action.

## 27.3.12.0: all socket positions and nested item information

The equipment item's information always draws all four stored socket
positions. Physical card slots have blue borders, existing non-card socket
enhancements have amber borders, and unused non-card positions have a grey
placeholder; this does not assert that a particular empty field is
enchantable. Empty slots cannot be selected. The actual slot data and
card-slot count come from the already published instance snapshot.

Left- or right-clicking an occupied socket icon (or its description line)
opens that item's local itemInfo description. Back restores the exact
parent equipment snapshot, including its scroll position, in the same
owned window. Closing the window or switching the source equipment
discards the parent. There are no new packets or map-server changes.
The Windows integration regression exercises empty slots, card and
enchantment inspection, description links, Back, and zero outgoing traffic.


## 27.3.13.0: on-demand compatible equipment details

A server advertising F|1 after a complete compatibility catalogue enables
the new read-only consultation. Click an equipment name to open a two-pane
catalogue and paged requirements/results view (compact clients show the
details in a single pane). Click its icon or right-click for itemInfo. Back
returns to the list and the original published application is unchanged.
The no-eligible-equipment catalogue is also available for browsing.

The request is a dedicated fixed-length 22-byte HRO packet (0x0cfe),
containing session serial, existing step, target ID, page and request ID;
only the matching server capability allows it. Q/D/U/Z responses are staged
separately, with bounded lines and exact request/session matching. A late,
incomplete or invalid page cannot publish a partially decoded detail or
alter the native menu action; a timed-out consultation can be retried
manually. Application, cancellation and close still use their original
native NPC packets. There is no polling or automatic retry and no local
copy of YAML rules. The Windows startup test covers name consultation,
right-click, result icon inspection and unchanged close-only behavior.
