# GAVINS ENGINE maintenance

These instructions apply throughout this folder. For engine fixes and updates, read the relevant sections of `GUIDE.md` for the user workflow and `AGENT_GUIDE.md` for cartridge authoring, Lua behavior and verification. Check the implementation before relying on either guide.

## Locate the change

- `src/main.cpp` owns Studio, editor controls, file dialogs and executable export.
- `src/project.*` handles Studio saves, preferences, recovery, versions and project-wide undo. Include new cartridge fields in snapshot capture and comparison. Preserve `.studio/` and test recovery in an isolated working directory.
- `src/scene_editor.hpp` handles scene selection, camera controls, transform handles and transform history. Keep editor visibility and locks separate from cartridge data. Test picking and dragging at multiple window sizes and verify saved transforms on reload.
- `src/model_editor.hpp` owns the model library, geometry views and asset exchange. `src/pixel_editor.hpp` edits 16×16 RGBA pixels. Check pick rays in all views, project undo, PNG exchange, and persistence with the texture disabled.
- `src/animation_editor.hpp` owns the Animate tab. `src/motion.hpp` samples part tracks in Studio and the runtime. Keep track indices aligned with primitives, and check clip persistence, independent entity playback and standalone export.
- `src/lua_editor.hpp` owns Lua highlighting, completion, search and error navigation. Keep the completion list in sync with `LuaRuntime::RegisterAPI`. The display layer reads Dear ImGui 1.92 child window and input state. Check scrolling, selection, zoom and project switches when updating ImGui.
- `src/player_main.cpp` starts standalone games and reads the embedded cartridge.
- `src/cartridge.hpp` and `src/cartridge.cpp` define the data model, JSON loading and saving, and built-in games.
- `src/lua_runtime.*` handles Lua bindings, lifecycle, entities, input and collisions.
- `src/ps1_renderer.*`, `src/sfx.*` and `src/steam_bridge.*` handle rendering, audio and Steam respectively.

Trace the reported behavior through the affected code paths. Reproduce the issue when possible and keep the fix focused. Check both Studio and the player for changes to shared code. Follow existing C++17 conventions. Leave vendored dependencies in `third_party/` alone unless the task requires changing them.

## Protect existing work

- Preserve user edits, cartridges, saves, exports and editor settings. Check for version control before relying on rollback. Use disposable copies and unique paths for tests, including save data.
- Studio starts on the project dashboard in `src/dashboard.hpp`. Templates have no save path until first Save. Test opening, saving and switching in a disposable working directory to preserve user cartridges and the local `studio-recent.txt` history.
- Keep existing `.g3d` files and Lua scripts working. Give new fields backward-compatible defaults and check both loading and saving. Keep export packaging and the player's `G3DCART1` reader in sync.

## Build from the project root

Use Windows PowerShell with MSYS2 MinGW tools on PATH. The standard build command is

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

`build.bat` wraps the same script. It builds `gavins_engine.exe` and `player_stub.exe`. Check both links succeed. The script lists source files explicitly, so register new compilation units there. It caches static libraries in `build/`. Use `-Clean` when those libraries need rebuilding, after checking that `build/` contains only disposable output. This switch removes the entire directory.

## Verify and report

1. After engine code changes, rebuild and repeat the original reproduction steps. Check a related working case for regressions. Inspect Studio's Console Output for Lua errors and watch for ImGui assertions.
2. For shared runtime changes, run the same test game in Studio and with `.\player_stub.exe .\cartridges\<test-name>.g3d`. Confirm the intended game loads. The player can silently fall back to the default template if loading fails.
3. For persistence changes, open an older cartridge, save a copy and reopen it. For export changes, export to a fresh directory and launch the resulting executable to check the embedded game.
4. Update the relevant guides when controls, Lua APIs, formats or workflows change. Report what changed, what passed, and any checks that could not be run. Documentation-only changes do not require a rebuild.

After changes to project storage or history, run the isolated regression tests after building.

```powershell
g++ -std=c++17 -Isrc tests/project_safety.cpp build/obj_app/project.o build/obj_app/cartridge.o -static-libgcc -static-libstdc++ -o build/project-tests.exe
if ($LASTEXITCODE -eq 0) { .\build\project-tests.exe }
```
