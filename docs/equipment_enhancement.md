# HikariRO Equipment Enhancement — experimental renderer

Paired test branches: emulator `hro_endgame_equipment_qol`, extensions
`hro_equipment_enhancement_ui`. The client extension resource version is
27.3.3.0. The installed 20250604 client and its existing itemInfo / GRFs
provide item icons. No EXE, GRF, Lua/LUB or item DB changes are required.

## Architecture

The custom Enchant/Lapine entry points keep the existing script workflow,
inventory indices and server-side validation. An opt-in renderer in
`src/custom/hro_equipment_dialog.inc` substitutes only the outbound
presentation of the central functions. Ordinary NPC dialogs, native
Enchantment/Lapine handlers and the existing Attendance, Fishing, albums
and Recipe Book systems are unchanged. The extension cannot decide the
equipment, materials, random result or price; it sends the existing native
NPC select/next/close response when the user explicitly clicks a control.
Classic pre-menu Next prompts are collapsed into one visual selection screen.
This is a sequence of visual screens, not a reconstruction of the native
window or a new engine. The client does not drag game inventory objects.

For this regression-test build, no equipment handshake is sent at login.
The prior synthetic chat acknowledgement was implicated in a live
unsupported-packet disconnect. The player explicitly enables the renderer
with the native in-game command `@hroequipui on` after installing the matching
DLL. The first valid B record from the server opens the visual session.
Older DLLs should leave the classic interface enabled. `@hroequipui off`
restores classic menus; each login defaults to classic. Legacy H probes
are ignored by the DLL, with no outgoing acknowledgement. The renderer is
locally disabled on disconnect and the server excludes unsupported packet
versions or nonzero packet-obfuscation keys.

Private 0x008e frames start with `HROEQUIP|` and end with `;`. Fields are
bounded and text is hexadecimal encoded to prevent delimiter collisions.
B starts a scoped session, L/T are text with optional item icon, I maps
rows to icons, A/R/E stage and publish a complete menu/action, K clears
details, X ends the visual flow. Obsolete H probes are ignored. Native responses:
0x00b8 (NPC ID and displayed ordinal, 255 cancel), 0x00b9 next, 0x0146 close.
The session and step must still match on click; duplicate clicks are blocked.
Incomplete catalogue/action frames are not submitted. An offer expires on the
client after 45 seconds (the current server's secure NPC menu timeout is 60
seconds). No failed or stale action is replayed. A fragmented marker that
cannot safely be removed may remain visible in game chat rather than damage
unrelated traffic. The window does not infer a player's entitlement.

The current implementation uses an independent owned Win32 window with a
compact scrollable equipment/choice view and details pane. Literal iconless
Cancel rows are hidden; the titlebar X is the sole cancellation control.
The footer contains only the main action. A binary Confirm/Cancel or Apply/Cancel menu is presented as
one direct confirmation button, keeping the server-provided ordinal. All
other choices (including page navigation) keep their original ordinals.
Result panels use a smaller size and details use wrapped-text heights.

The single-window YAML Lapine test is enabled with `@hroequipui on preview`.
The script advertises direct Apply rows and a common read-only YAML preview
using reserved, hex-encoded L/T sentinels. Equipment selection is local,
shows the server's actual possible result ranges and consumes nothing.
Only Apply sends the original server ordinal; the script revalidates the
original identity/rules token and executes its existing transaction. Page
navigation does not apply an item. The old `@hroequipui on` flow remains
available for older test DLLs. Missing preview metadata disables Apply.
Fixed Lapines and multi-stage enchantment menus retain their existing flow.
No automatic packet is sent at login, during selection or after Apply. It uses existing local
icons and readable fallbacks, not the native client enchant/Lapine LUA. The legacy confirmation shows current options and configured ranges from
the actual group. Inline mode deliberately shows the shared possible ranges,
not the representative equipment's old options. Entries beyond the first
24 distinct possibilities are summarized. Probabilities are not inferred from relative weights.

## Deploy and test

1. If the presentation builtins from the previous test build are already
   compiled, update the emulator test branch and reload scripts; no new
   C++ compilation is required. Otherwise build and restart the map server.
2. Build the x86 DLL with `HRO_Fishing_UI/build_x86.bat`, or use the verified
   GitHub Actions artifact `HikariRO-Equipment-ddraw-x86` when the entire
   build/attestation/Defender/ClamAV workflow succeeds. Back up the previous
   DLL and replace it beside raghikari.exe with the game closed.
3. Relog and wait at least ten seconds. Confirm no disconnect, no
   automatic visual window, and normal inventory/Attendance use. Check
   the existing item or NPC in classic mode first. Type `@hroequipui on preview` with DLL 27.3.3.0 while not interacting with
   an NPC, then reopen the YAML Lapine item to test the single-window flow.
   Use `@hroequipui on` to test the previous visual flow. `@hroequipui off` restores classic menus for
   this login. If a graphical offer has timed out, wait for the server NPC
   timeout or relog before reopening.
4. Test Infinity Star Essence 108675: menu, page changes, item identity,
   current options, range list, cards, refine/grade, cancel, repeat use,
   confirm once, changed inventory, and success/failure messages.
5. Test fixed Depth artifacts, accessories and Shadow Magic Books via
   their existing NPCs; eligible legacy quick-use devices defer to the
   same confirmation when the visual interface is explicitly enabled. The
   Depth/Shadow access restrictions in the quick-use script are unchanged.
6. Test guaranteed, random, reset, random-upgrade and guaranteed-upgrade
   enchantment modes (including Garden and Signet). Check the same materials,
   chances, slots and result validation as the classic renderer.
7. Test a classic client without the new DLL, official enchant/Lapine
   windows, cancellation, reload, logout, warp, death, double click, slow or
   incomplete records, scroll, drag, small game window, Alt-Tab, simultaneous
   unrelated traffic and existing Attendance/Card/Fishing/Cooking/Storage UI.
8. Do not merge either test branch until live in-game results are accepted.

Portable test:
`gcc -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function tests/equipment_protocol_test.c -o equipment_test && ./equipment_test`.
This validates record parsing, ignored legacy probes, split frames, invalid
steps, icon associations and native action packet layout. It does not prove
Windows hook behavior or a full map-server build.
