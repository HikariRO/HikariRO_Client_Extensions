# HikariRO Client Extensions

Custom client-side extensions used by HikariRO.

## Current baseline

The initial source baseline is **HRO_Fishing_UI_Filter_HRO_Prefix_v8.1** (2026-09-14). It contains the current Fishing HUD / Fishing Album, Card Album, Cooking Recipe Book and the HRO custom-storage control-traffic filtering used by the client extension.

The repository intentionally tracks source code and build scripts, not compiled `ddraw.dll` binaries or Ragnarok Online client data.

## Layout

- `HRO_Fishing_UI/` - active ddraw proxy/extension source, miniz dependency, and x86 build script.
- `tests/` - portable Attendance Check protocol tests.
- `docs/` - implementation and test notes.

## Build

Install Visual Studio Build Tools with **Desktop development with C++**, then run:

```bat
HRO_Fishing_UI\build_x86.bat
```

The resulting `ddraw.dll` is generated in the repository root and is ignored by Git.

The Cooking Recipe Book is opened by the map-server through `HROCOOK` control records. Categories and recipes are populated from `db/import/hro_cooking_db.yml`; no recipe list is embedded in the DLL.

## Daily Attendance Check

The original Attendance Check button opens the extension calendar through private HRODAILY records from the map-server. The server YAML owns 1–31 rewards; existing local slot/item graphics are used without adding data assets. See [daily attendance](docs/daily_attendance.md) for deployment/testing.

## Development rule

`main` represents the last accepted client-extension baseline. Experimental fixes should be developed on separate branches and merged only after in-game testing.

## Item Move Sync (experimental)

The paired `hro_item_move_sync` branches synchronize the effective static
item_db trade restrictions to the game's native restriction table. See
[Item Move Sync documentation](docs/item_move_sync.md) for deployment,
cache and native reload limits.
