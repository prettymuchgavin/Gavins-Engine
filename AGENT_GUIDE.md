# GAVINS ENGINE — Agent Handbook

**Read this if you are an AI agent (or a human developer) picking up this repository for the first time.**

This is the companion to `GUIDE.md`. `GUIDE.md` teaches humans the studio GUI. This document teaches
**agents** how to build a complete game with this engine: how the project is laid out, how to author the
game data as files instead of clicking through the GUI, the exact Lua API, and how to verify your work.

Everything here was verified against the source in `src/` (see *Verified against* at the bottom).

---

## 1. What this engine is

A **90s PlayStation-1-style 3D game engine** with:

| Piece | Technology | Where |
| :--- | :--- | :--- |
| Studio UI | Dear ImGui + rlImGui | `src/main.cpp` |
| Renderer | raylib, fixed **320x240** target, PS1 vertex jitter + distance fog | `src/ps1_renderer.cpp` |
| Scripting | **Lua 5.4** | `src/lua_runtime.cpp` |
| Game data | **Cartridges** = `.g3d` files (plain JSON) | `src/cartridge.cpp` |
| Audio | 8-bit mono PCM "PC DAC" resampler + synthesized SFX | `src/sfx.cpp` |
| Steam | Steamworks SDK 1.65 bridge (optional) | `src/steam_bridge.cpp` |
| Exported game | `player_stub.exe` + appended cartridge payload | `src/player_main.cpp` |

A game is therefore **three things**: a set of models, a set of scene objects, and a Lua script.

---

## 2. Repository map

```
gavins_engine/
├── src/
│   ├── main.cpp            # The Studio (ImGui). Also the export logic.
│   ├── lua_runtime.cpp     # The Lua API surface + entity/collision system.
│   ├── cartridge.cpp       # Cartridge (de)serialization + the 4 built-in templates.
│   ├── cartridge.hpp       # The data model: ModelDef, SceneObject, AudioClip, Cartridge.
│   ├── ps1_renderer.cpp    # 320x240 PS1-style renderer.
│   ├── sfx.cpp             # Retro SFX synthesis + audio-file import.
│   ├── steam_bridge.cpp    # Optional Steamworks wrapper.
│   └── player_main.cpp     # The exported-game player (reads its own .exe for the payload).
├── third_party/            # raylib, imgui, rlImGui, lua, nlohmann/json, steamworks_sdk_165
├── cartridges/             # *.g3d game files (JSON)
├── exports/                # Output folder for exported .exe games
├── saves/                  # Runtime save files (created by save_val)
├── build.ps1 / build.bat   # Build scripts (Windows + MSYS2/MinGW g++)
├── GUIDE.md                # The human beginner's handbook
└── AGENT_GUIDE.md          # ← you are here
```

---

## 3. Build & run

The build is plain `g++` (MSYS2/MinGW). `build.ps1` is the canonical entry point:

```bash
# From the repo root (Git Bash / MSYS2)
powershell -ExecutionPolicy Bypass -File ./build.ps1
```

It compiles `src/*.cpp`, archives `libraylib.a` / `liblua.a` / `libimgui.a` into `build/` (only if missing),
and links `gavins_engine.exe` + `player_stub.exe`. **Add `-Clean` to force a full rebuild.**

If you only changed `src/main.cpp`, the script relinks in seconds.

Launch:

```bash
./gavins_engine.exe
```

> The build defines **no `NDEBUG`**, so Dear ImGui's `IM_ASSERT`/`IM_ASSERT_USER_ERROR` are live.
> An ImGui misuse (bad style enum, overlapping items, deprecated API) will **abort the app**, not just warn.

---

## 4. Authoring a game without the GUI

**This is the single most important thing for an agent: you do not need to click anything.**

A cartridge (`.g3d`) is a **plain JSON file**. You can write one with any text editor or script.

### 4.1 The `.g3d` schema

```jsonc
{
  "format": "g3d_v1",              // optional marker
  "title": "MY GAME 96",           // used for the window title and the save-file name
  "fogColor": [0.08, 0.08, 0.14],  // RGB, 0..1
  "fogStart": 14.0,                // fog fully clear distance
  "fogEnd": 42.0,                  // fog fully opaque distance
  "jitterAmount": 1.0,             // PS1 vertex snap: 0 = smooth, 1 = classic
  "steamAppId": 480,               // 480 = Steam's Spacewar test app

  "models": [
    {
      "name": "bot",               // ← the name you pass to spawn() / use in the scene
      "useTexture": false,         // true = use the 16x16 pixel texture
      "pixels": [ /* 1024 bytes: 16*16 RGBA */ ],
      "primitives": [
        {
          "name": "body",
          "type": "box",           // "box" | "wedge" | "cylinder" | "pyramid"
          "pos":   [0, 0.5, 0],     // part offset inside the model
          "rot":   [0, 0, 0],       // degrees
          "scale": [1, 1, 1],
          "color": [180, 180, 220, 255]
        }
      ]
    }
  ],

  "scene": [
    {
      "name": "floor_1",            // editor label only
      "model": "floor",            // ← must match a model name
      "tag": "ground",             // ← how find_tag() finds it
      "pos":   [0, 0, 0],
      "rot":   [0, 0, 0],
      "scale": [1, 1, 1],
      "solid": true                // true = collides (move_and_slide / raycast hit it)
    }
  ],

  "audio": [
    {
      "name": "coin",              // ← the name you pass to sfx()
      "sampleRate": 11025,         // 8000 | 11025 | 22050
      "bits": 8,
      "autoPlayLoop": false,       // true = loops from the moment the game starts
      "pcm": [ /* base64-ish byte list, 8-bit unsigned mono */ ]
    }
  ],

  "luaCode": "function init()\nend\n"
}
```

Coordinate system: **Y is up**, X is right, Z is forward/back. Distances are in "world units"
(a human-sized character is roughly `1` unit wide, `1.8` units tall).

### 4.2 Generating a cartridge from a script

`python` (3.13) and `node` are both available in this environment. Example:

```bash
cd "C:/Users/gavin/OneDrive/Documents/gavins_engine"
python - <<'PY'
import json
cart = {
  "format": "g3d_v1",
  "title": "AGENT TEST 96",
  "fogColor": [0.05, 0.05, 0.10],
  "fogStart": 12.0, "fogEnd": 40.0, "jitterAmount": 1.0, "steamAppId": 480,
  "models": [
    {"name":"floor","useTexture":False,"primitives":[
      {"name":"slab","type":"box","pos":[0,-0.25,0],"rot":[0,0,0],
       "scale":[24,0.5,24],"color":[45,45,65,255]}]},
    {"name":"bot","useTexture":False,"primitives":[
      {"name":"core","type":"box","pos":[0,0.9,0],"rot":[0,0,0],
       "scale":[0.7,1.8,0.7],"color":[200,180,120,255]}]}
  ],
  "scene": [
    {"name":"floor","model":"floor","tag":"ground","pos":[0,0,0],"rot":[0,0,0],
     "scale":[1,1,1],"solid":True}
  ],
  "audio": [],
  "luaCode": open("game.lua").read()
}
open("cartridges/agent_test_96.g3d","w").write(json.dumps(cart, indent=2))
print("wrote cartridges/agent_test_96.g3d")
PY
```

### 4.3 Opening a project

Studio starts on the dashboard without opening or saving a cartridge. Put a new game in a unique file under `cartridges/` and select it in **Cartridges**. Use refresh if Studio was already open. You can also drop a `.g3d` onto the dashboard or enter its path in **Open project**.

The four template cards create unsaved projects. First Save asks for a path and suggests an unused filename. **Projects** stops playback and returns to the dashboard. **Back to editor** preserves the active project. Switching or closing with unsaved changes prompts to save, discard or cancel. **History** opens recovery files and previous versions as unsaved copies. Keep `.studio/` intact during maintenance.

---

## 5. The Lua API (verified reference)

All functions are **globals** in the cartridge's Lua chunk. `update(dt)` and `draw()` are optional;
`init()` is optional. Missing callbacks are simply not called.

### 5.1 Lifecycle

| Callback | When | Notes |
| :--- | :--- | :--- |
| `init()` | Once, when the user presses RUN | Spawn entities, set globals, load saves, `lock_mouse(true)` |
| `update(dt)` | Every frame, before `draw()` | Movement, input, physics, collisions, spawning |
| `draw()` | Every frame, immediately after `update()` | 2D HUD text (`text()`) |

`dt` is seconds since the last frame (~`0.0167` at 60 FPS). **Multiply every speed by `dt`.**

### 5.2 Entities

| Call | Returns | Exact behaviour |
| :--- | :--- | :--- |
| `spawn(model, x, y, z [, tag [, solid]])` | `id` | `tag` defaults to `""`. **`solid` defaults to `true`** — pass `false` for pickups/triggers. |
| `destroy(id)` | — | Marks the entity dead; it is purged at the end of the frame. |
| `find_tag(tag)` | table of ids | All **alive** entities with that tag (scene objects *and* spawned ones). |
| `pos(id, x, y, z)` / `get_pos(id)` | — / `x,y,z` | Teleport / read position. |
| `rot(id, rx, ry, rz)` / `get_rot(id)` | — / `rx,ry,rz` | Rotation in **degrees**. |
| `scale(id, sx, sy, sz)` | — | Resize. |
| `move(id, dx, dy, dz)` | — | Nudge **without** collision. |
| `solid(id, bool)` | — | Toggle collision at runtime. |
| `move_and_slide(id, dx, dy, dz)` | `grounded, hit_vertical` | Both returns are **booleans** (the second is "did the vertical axis collide", *not* a Y coordinate). Stops against **solid** entities, axis by axis (X, then Y, then Z). |
| `overlap(idA, idB)` | boolean | AABB-vs-AABB test. |
| `raycast(ox,oy,oz, dx,dy,dz [, maxDist=100])` | `hit, dist, id` | Direction is normalized internally. Only **solid** entities are hit. `id` is `0` when nothing was hit. |

### Model animation

Each model can have an optional `clips` array. Clip names must be unique per model. Each entry contains `name`, `frames` (last frame, 1–3600), `fps` (1–120), `loop`, `easing` (0 linear, 1 smooth, 2 hold), and `keys`. Each key has a zero-based primitive index `part`, an integer `frame` from 0 through the last frame, and three arrays of three numbers each. `offset` and `angles` add to the base position and rotation in degrees. `stretch` multiplies the base scale. Keep keys associated with their parts when editing models.

Call `play_animation(id, name [, loop, restart])` to play a clip. Repeated requests for the same name preserve playback unless restart is true. Use `set_animation_speed(id, factor)`, `current_animation(id)`, `animation_playing(id)` and `stop_animation(id)`. The renderer samples the track without changing entity collision bounds.

### 5.3 Camera, world & rendering

| Call | Notes |
| :--- | :--- |
| `cam(x, y, z, tx, ty, tz)` | Camera position + look-at target. Field of view is fixed at 55°. |
| `fog(r, g, b, start, end)` | 0..1 RGB + distances. Overrides the cartridge's fog for the running game. |
| `jitter(amount)` | PS1 vertex snap, `0` = smooth … `1` = classic. |
| `billboard(x, y, z [, size=1, r=255, g=255, b=255])` | Camera-facing coloured quad in 3D. |
| `billboard_tex(model, x, y, z [, size=1])` | Camera-facing quad textured with that model's 16x16 texture. |
| `text(str, x, y [, r=255, g=255, b=255])` | 2D HUD text on the 320x240 screen. `x`/`y` are **pixels**, origin top-left. |

> `text()` and `billboard()` are **per-frame buffers**: they are cleared at the start of every frame,
> so call them on *every* frame or the sprite/text disappears. `billboard()` may be called from
> `update()` or `draw()` — both run before the frame is rendered.

### 5.4 Input

| Call | Notes |
| :--- | :--- |
| `key(name)` | Held this frame. |
| `key_pressed(name)` | True only on the frame the key went down. |
| `mouse_down(btn)` / `mouse_pressed(btn)` | `"left"`, `"right"`, `"middle"` (aliases `"r"`, `"m"`; an unrecognised name falls back to *left*). |
| `mouse_delta()` | `dx, dy` movement since the last frame. |
| `lock_mouse(bool)` | Hides + grabs the cursor. **ESC always unlocks** (handled by the engine). |
| `gamepad_axis(name)` | `-1..1`; `"lx"`, `"ly"`, `"rx"`, `"ry"`, `"lt"`, `"rt"`. Has a **0.15 dead-zone** (smaller values read as `0.0`). |
| `gamepad_btn(name)` | `"a"`, `"b"`, `"x"`, `"y"`, `"start"`, `"lb"`, `"rb"`, `"up"`, `"down"`, `"left"`, `"right"`. |

**Valid `key()` names** (case-insensitive): `W A S D Q E R F Z X C`, `UP DOWN LEFT RIGHT`,
`SPACE`, `SHIFT`, `CTRL`, `ENTER`, plus any single letter `A`–`Z` or digit `0`–`9`.
Anything else returns "no key" and always evaluates to `false`.

### 5.5 Audio, saves, misc

| Call | Notes |
| :--- | :--- |
| `sfx(name [, freq, dur])` | Built-ins: `"jump"`, `"coin"`, `"hit"`, `"shoot"`. An **imported clip name** plays that clip. Any other name plays a pitched `"coin"` (default freq 440). |
| `save_val(key, value)` / `load_val(key, default)` | Persisted to `saves/<title-slug>.sav`. Title slug = lowercase, spaces/`_`/`-` → `_`. |
| `time()` | Seconds elapsed since the game started. |
| `reload()` | Restart the cartridge from scratch (re-runs `init()`). |
| `print(...)` | Writes to the Studio's Console Output panel. |
| `steam_ready()` / `steam_name()` | Steam status / player profile name. |
| `steam_unlock(achievement_id)` / `steam_stat(name, int_value)` | Steamworks. |

---

## 6. The frame contract (what actually happens each tick)

```
Update(dt):
    hudTexts.clear(); billboards.clear()      -- per-frame buffers reset
    call update(dt)                           -- your code
    call draw()                               -- your code
    purge entities destroyed this frame
Render():
    draw fogged, jittered 3D scene + billboards, then HUD text, into a 320x240 target
```

Consequences:

* `text()` inside `update()` also works, but `draw()` is the idiomatic place for HUD.
* **A runtime error in `update()` or `draw()` stops the game.** The engine logs
  `[Lua Error] <message>` to the Console Output panel and shuts the runtime down.
  Always check the console after a change.
* A **syntax error** in the cartridge's Lua is logged as `[Compile Error] <message>` and the game
  never starts.

---

## 7. Recipes

All snippets below are verified against the engine's own templates (`src/cartridge.cpp`).

### 7.1 Third-person character controller (the default template style)

```lua
function init()
  player = spawn("bot", 0, 1, 0)
  vy = 0
  grounded = false
  score = 0
end

function update(dt)
  local mx, mz = 0, 0
  if key("W") then mz = mz - 6 end
  if key("S") then mz = mz + 6 end
  if key("A") then mx = mx - 6 end
  if key("D") then mx = mx + 6 end

  if key_pressed("SPACE") and grounded then
    vy = 8
    sfx("jump")
  end

  vy = vy - 20 * dt                       -- gravity
  grounded = move_and_slide(player, mx * dt, vy * dt, mz * dt)
  if grounded and vy < 0 then vy = 0 end -- stop falling

  local px, py, pz = get_pos(player)
  cam(px, py + 5, pz + 8, px, py + 0.5, pz)
end

function draw()
  text("SCORE: " .. score, 8, 8, 255, 230, 80)
end
```

### 7.2 First-person controller with mouse look and shooting

```lua
function init()
  px, py, pz = 0, 1.5, 8
  yaw, pitch = 0, 0
  lock_mouse(true)
end

function update(dt)
  if mouse_pressed("left") then lock_mouse(true) end   -- re-lock after ESC
  local dx, dy = mouse_delta()
  yaw   = yaw - dx * 0.003
  pitch = math.max(-1.1, math.min(1.1, pitch - dy * 0.003))

  local fx, fz = math.sin(yaw), -math.cos(yaw)   -- forward
  local rx, rz = math.cos(yaw),  math.sin(yaw)   -- right
  local mx, mz = 0, 0
  if key("W") then mx = mx + fx; mz = mz + fz end
  if key("S") then mx = mx - fx; mz = mz - fz end
  if key("D") then mx = mx + rx; mz = mz + rz end
  if key("A") then mx = mx - rx; mz = mz - rz end
  px = px + mx * 7.0 * dt
  pz = pz + mz * 7.0 * dt

  local dirx = math.sin(yaw)   * math.cos(pitch)
  local diry = math.sin(pitch)
  local dirz = -math.cos(yaw)  * math.cos(pitch)

  if mouse_pressed("left") or key_pressed("SPACE") then
    sfx("shoot")
    local hit, dist, hid = raycast(px, py, pz, dirx, diry, dirz, 40)
    if hit then
      for _, eid in ipairs(find_tag("enemy")) do
        if eid == hid then destroy(eid); score = score + 100; sfx("hit") end
      end
    end
  end

  cam(px, py, pz, px + dirx, py + diry, pz + dirz)
end
```

### 7.3 Pickups

```lua
coins = find_tag("coin")          -- in init(), after the scene exists

for i = #coins, 1, -1 do           -- iterate backwards: safe while destroying
  local c = coins[i]
  rot(c, 0, time() * 180, 0)      -- spin
  if overlap(player, c) then
    destroy(c)
    table.remove(coins, i)
    score = score + 1
    sfx("coin")
  end
end
```

### 7.4 High score persistence

```lua
best = load_val("best_score", 0)
...
if score > best then
  best = score
  save_val("best_score", best)
end
```

### 7.5 Particles / sparks (billboards)

```lua
sparks = {}
table.insert(sparks, {x = hx, y = hy, z = hz, t = 0.25})
...
for i = #sparks, 1, -1 do
  local s = sparks[i]
  s.t = s.t - dt
  if s.t <= 0 then table.remove(sparks, i)
  else billboard(s.x, s.y, s.z, s.t * 3.0, 255, 220, 80) end
end
```

---

## 8. Gotchas that will bite you

1. **`spawn()` defaults to `solid = true`.** A spawned pickup will block the player. Pass `false`.
2. **`move_and_slide` returns two booleans** (`grounded, hit_vertical`), not a Y coordinate.
3. **`find_tag()` only returns *alive* entities** — destroyed ids disappear from the table, but your
   local copy of the table still holds them. Remove ids from your own list too, or iterate backwards.
4. **`text()`/`billboard()` are cleared every frame.** Call them every frame.
5. **The HUD is 320x240 pixels.** `text("SCORE: 0", 8, 8, ...)` — coordinates beyond 320x240 are off-screen.
6. **`raycast()` only hits solid entities.** Enemies you want to shoot must be solid (or use `overlap`).
7. **Fog and jitter can hide things.** `fogEnd` too small makes distant geometry vanish.
8. **Select the intended cartridge** from the dashboard before editing. Templates start fresh (see §4.3).
9. **Lua errors stop the game.** Check the Console Output panel after every change.
10. **The game runs at a fixed 320x240** — keep sprite/text sizes chunky on purpose.

---

## 9. Verification loop

Do all three; the third is what actually proves the game works.

### 9.1 Syntax-check the Lua (fast, no GUI)

Build a standalone Lua interpreter from the vendored sources once:

```bash
cd "C:/Users/gavin/OneDrive/Documents/gavins_engine"
gcc -O2 -Ithird_party/lua \
    $(ls third_party/lua/*.c | grep -vE '(lua|onelua|ltests)\.c$') \
    third_party/lua/lua.c -o lua_check.exe -lm
```

Then check any script (or the `luaCode` field of a cartridge) without launching the engine:

```bash
./lua_check.exe -e "assert(loadfile('game.lua')) print('syntax OK')"
```

Extract the script out of a cartridge first:

```bash
python -c "import json;print(json.load(open('cartridges/my_game_96.g3d'))['luaCode'])" > game.lua
```

### 9.2 Build the engine

```bash
powershell -ExecutionPolicy Bypass -File ./build.ps1
```

### 9.3 Launch, play, and read the console

The Studio's **CODE tab → Console Output** panel shows `[Lua Error] …`, `[Compile Error] …` and
`[Engine] Started: <title>` lines. These are the authoritative signal that your Lua loaded.

### 9.4 Screenshot the running engine (Windows)

```powershell
# bring the window forward and capture it
$p  = Get-Process gavins_engine | Select-Object -First 1
$h  = $p.MainWindowHandle
# ... SetForegroundWindow($h) / GetWindowRect($h) ...
# then Graphics.CopyFromScreen(...) -> png
```

(The window title is `GAVINS ENGINE - Retro 3D Studio`.)

---

## 10. Shipping checklist

- [ ] Models have unique names; scene objects reference them by those names.
- [ ] Scene objects that block movement have `"solid": true`; pickups/triggers are `false`.
- [ ] Scene objects that Lua must find have a **tag** (`ground`, `enemy`, `coin`, …).
- [ ] `init()` spawns the player and caches `find_tag()` results.
- [ ] All movement is multiplied by `dt`.
- [ ] `draw()` shows the HUD (score, health, objective).
- [ ] High score uses `save_val`/`load_val`.
- [ ] Audio clips are named and referenced by exactly the same string in `sfx()`.
- [ ] Console Output is clean (no `[Lua Error]`).
- [ ] **Export .exe...** → choose a path under `exports/<slug>/<slug>.exe`.
      * Non-Steam: uncheck *Export for Steam*.
      * Steam: check it, set the App ID (`480` = Spacewar for local testing), and leave
        *Write steam_appid.txt* **on** for local testing, **off** for depot upload.
- [ ] The exported `.exe` is `player_stub.exe` + the cartridge JSON appended with a
      `G3DCART1` trailer — it is fully self-contained (plus `steam_api64.dll` for Steam builds).

---

## 11. Built-in templates to crib from

`src/cartridge.cpp` contains four complete, working games. Read them — they are the best
specification of the API:

| Template | Where | What it demonstrates |
| :--- | :--- | :--- |
| Blank Cartridge | `src/dashboard.hpp` (New project) | Minimal skeleton |
| Platformer — *Cyber Crates 96* | `CreateDefaultCartridge()` | Third-person controller, `move_and_slide`, gravity, pickups |
| 90s FPS — *Neon Corridor 96* | `CreateFpsTemplateCartridge()` | Mouse look, `raycast`, enemies by tag, sparks, high score |
| Hover Racer — *Vector Drift 96* | `CreateRacerTemplateCartridge()` | Vehicle physics, gates, loops |

---

## Verified against

* `src/lua_runtime.cpp` — every binding and its exact return values
* `src/cartridge.hpp` / `src/cartridge.cpp` — the data model and `.g3d` JSON schema
* `src/main.cpp` — startup behaviour, the `.g3d` payload export format, the Studio workflow
* `src/player_main.cpp` — how the exported game reads its own cartridge
* `third_party/imgui/imgui.h` — ImGui 1.92 API (relevant when editing `src/main.cpp`)

Engine: ImGui 1.92 · Lua 5.4.7 · raylib 5.5
