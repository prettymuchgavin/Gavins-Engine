# GAVINS ENGINE — The Complete Beginner's Handbook

Welcome to **GAVINS ENGINE**!  
This book will teach you everything you need to know to make your own 90s-style low-poly 3D games—even if you have never programmed before.

---

## Chapter 1: Tour of the Studio

### Welcome and projects

Open `gavins_engine.exe` to see the project dashboard. Pick a **New project** card to start from a template. Your first **Save** lets you choose a filename and suggests one that is available. **Save As** asks before replacing an existing file.

To continue a game, select it under **Recent projects** or **Cartridges**. Search by filename, or refresh the list after copying files into `cartridges/`. The Studio remembers up to eight opened or saved paths locally in `studio-recent.txt`. You can also drop a `.g3d` onto the dashboard or enter its path under **Open project**.

In the editor, **Projects** stops playback and returns to the dashboard. **Back to editor** keeps your work. An asterisk beside the title means you have unsaved changes. When switching projects or closing Studio, choose **Save**, **Save As**, **Discard**, or **Cancel**. Canceling Save As also cancels the switch or close.

### Project safety and shortcuts

| Shortcut | Action |
| --- | --- |
| **Ctrl+O** | Open a cartridge |
| **Ctrl+S / Ctrl+Shift+S** | Save / Save As |
| **F5 / Shift+F5** | Run or restart / Stop |
| **Ctrl+Z / Ctrl+Y** | Undo / redo a project edit outside text inputs |
| **Ctrl+,** | Open Studio preferences |

The toolbar arrows undo or redo project edits across tabs. While typing, the keyboard shortcuts operate on the active text field. Project history groups continuous edits such as dragging a handle, keeps up to 64 steps, and resets when switching projects. Undo stops playback. Changes to the viewport, selection and editor preferences are outside this history.

**Recovery.** Studio writes a separate recovery copy of changed work every three minutes by default, including new templates. The gear button lets you change the interval from 1 to 30 minutes or disable autosave. A recovery copy does not clear the asterisk. After an interruption, click **Recovery available** on the dashboard or open **History → Recovery copies**. Choose a copy, check the contents, then save it under a filename you choose. Work since the most recent autosave may be lost.

**Previous versions.** By default, replacing a cartridge preserves the previous file in `.studio/versions/`. Choose **History → Previous versions** to open one as an unsaved project. A normal save checks whether the file's modification time changed since you opened it. If warned, save to a different path to keep both copies.

Recovery files are in `.studio/recovery/`. Saving or discarding removes the current session's recovery copy. Older interrupted sessions and previous versions remain on disk until you remove them. They can include large audio files. These local copies share the project's storage, so keep a separate backup of important games. Preferences also control version backups, default code zoom and the scene grid.

### The Top Bar
- **Title box**: Rename your game here (for example, `MY AWESOME GAME`).
- **Projects** opens the dashboard with four templates:
  - **Blank Cartridge** — an empty starter world with one box.
  - **Platformer (`Cyber Crates 96`)** — 3rd-person jump-and-collect demo.
  - **90s FPS (`Neon Corridor 96`)** — first-person shooter with mouse look & raycasting.
  - **Hover Racer (`Vector Drift 96`)** — fast low-poly ship racer with gates.
- **Open... / Save / Save As...**: Load or save your game as a single `.g3d` cartridge file inside `cartridges/`.
- **Export .exe...**: Package your game into a standalone Windows `.exe` (with optional Steamworks SDK support!).
- **Playback controls** appear on the right of the tab bar. Choose green **Run** to play, yellow **Pause** to freeze the game, green **Resume** to continue, or red **Stop** to end the session.
- **Code zoom** appears above the Lua script. Use **−** and **+** to adjust the script from 50% to 300%. Click the percentage to reset to 100%.
- **Lua API reference** sits beside the script. Click **×** in its header to expand the script and console to full width. Click **Lua API reference** beside **Find** to reopen it. Drag the divider to resize the panels or click a section heading to collapse or expand it.
- **Status bar** shows messages, the cartridge filename and frame rate. Hover over the filename to see its path.

### The 6 Studio Tabs
1. **CODE** — Write your game's Lua script, view the Console Output, and check the API Quick Reference.
2. **MODELS** — Build 3D models out of simple shapes and paint 16x16 pixel textures.
3. **ANIMATE** — Pose model parts, edit keyframes and preview named animation clips.
4. **SCENE** — Place models in your 3D world, set tags/collisions, and adjust PS1 fog & vertex jitter.
5. **AUDIO** — Import `.wav`, `.ogg`, `.mp3`, or `.flac` files and convert them into crispy 8-bit 90s PC sound.
6. **PLAY** — The `320x240` retro 3D game screen.

---

## Chapter 2: Creating 3D Models (`MODELS` Tab)

In GAVINS ENGINE, you don't need complicated 3D software like Blender. You build models by stacking simple shapes together (kitbashing), just like toy blocks!

### Managing models

Use the searchable thumbnail library on the left. **+ New** creates a box model. **Dup** copies the model and its texture. **Delete** is disabled for the last model and for models still assigned to scene objects. Adding or removing models during playback stops the game so that you can run it again with the updated library.

Type a unique name in **Model**. Studio updates scene references when you rename a model. Update any model names inside your Lua strings yourself.

**Import** accepts the path to a `.g3d` cartridge. Choose **Load**, then select the model you want. Imported models get a unique name. **Export** writes a new single-model `.g3d` file with editable parts and texture data. This file is a reusable asset and contains no game script or level. Importing a model does not run the source cartridge. Export to a new filename to avoid overwriting files.

### Geometry

Click a part in the 3D view or the part list. Ctrl+click selects additional parts. Use the inspector for the active part's name, position, rotation, scale and tint. The four shape buttons add a box, wedge, cylinder or pyramid.

| Control | Action |
| --- | --- |
| W / E / R | Move, rotate or scale the selected parts using the colored handles. Esc cancels a drag. |
| Magnet | Snap handle movement by the step shown in the inspector. Hold Shift to reverse snapping temporarily. |
| View menu | Choose Orbit or an orthographic Front, Side or Top view. |
| Right-drag / middle-drag / wheel | Orbit, pan or zoom. Orbit returns to perspective. |
| F / G | Frame the model or toggle the grid. Use the polygon icon for wireframe. |
| Ctrl+C / Ctrl+V | Copy the active part and paste a slightly offset copy, including into another model. |
| Ctrl+D | Duplicate the active part. |
| Mirror X | Add a reflected copy of the active part across X = 0. Place the original off-center first. The copy can be edited independently. |

### Texture

Open **Texture** to paint the model's shared 16×16 texture. Drawing enables **Use texture**. You can turn it off without losing your paint when you save. Part colors tint the texture, so use white parts to display the original colors.

- Drag **Brush** to paint with a 1–5 pixel brush. Choose a palette swatch or edit RGBA.
- **Fill** replaces connected pixels of the same color. **Pick** or right-click samples a color. **Erase** restores opaque white, the neutral tint.
- **Mirror X** and **Mirror Y** reflect strokes and fills horizontally and vertically. **Grid** toggles cell outlines.
- Orbit and zoom the live preview on the right. **Frame model** recenters it.
- **Import PNG** replaces the texture and resizes the image to 16×16 with nearest-neighbor sampling. **Export PNG** writes a new 16×16 RGBA file without the model tint.
- Use the project undo and redo controls for geometry, painting and texture imports.

---

### Animating a model in the Animate tab

For a working example, start a **new Platformer** project. Open **Animate**, select **bot → walk**, and press **Space**. The two feet move on separate tracks. Click **Run** to try the game. Walk with WASD, jump with Space and press X for an attack pose. The pose has no damage logic. Existing cartridges keep their saved models and scripts.

To make a bobbing animation in your own project, try these steps.

1. Pick a model in **Animate**, click **+ New**, name the clip `bob`, and leave End and FPS at 24. Frame 0 holds the base pose.
2. Click the desired part's timeline row at frame 12. Drag the green Move arrow upward or increase the middle **Offset** value. Either edit adds a key automatically.
3. At frame 24 click **Key base pose**. Turn on **Loop**, choose **Smooth**, and press **Preview**. At 24 frames per second the motion takes one second.
4. Save the cartridge. To play the clip in your game, call `play_animation(id, "bob")` after creating the entity.

**Timeline controls.** Click or drag the ruler to scrub. Use the left and right arrows to step, or Ctrl+click the frame number to type it. Double-click a track to key its current pose. Drag a diamond to a free frame on the same track. Copy, paste or remove keys in the inspector. Move or remove later keys before shortening a clip. **Space** pauses or resumes the preview. The speed slider affects the preview only.

**Posing.** Pause the preview to edit. Pick a part in the preview or its track. Use W, E and R to move, rotate and scale. Offsets and angles are relative to the part's base transform. Scale is a multiplier. A rotation from 0 to 360 degrees makes a full turn. Linear moves evenly, Smooth eases into and out of each key, and Hold jumps between poses. The first and last poses are held outside the keyed interval. Match the ends for a seamless loop.

Clips belong to the model and travel with model exports. Each entity has independent playback. Animations affect the rendered parts and leave gameplay collision bounds unchanged. Deleting a part removes its track. Update Lua strings if you rename a clip.

## Chapter 3: Editing Your 3D World (`SCENE` Tab)

The **SCENE** tab is where you arrange your models into a level.

### Moving Around the Scene View
- **Right-drag** to orbit. The XYZ compass in the corner shows the current orientation.
- **Hold Right-Click + `W A S D` / `Q E`** to fly around your level like a freecam.
- **Scroll** to zoom.
- **F** frames the active object. The expand button hides or restores the side panels.

### Selecting and transforming objects

Left-click a model in the preview or choose its name in **Scene objects**. Click empty space to deselect. Use the search field to filter the list. The eye hides a model in the editor and the padlock prevents edits. These switches reset when you open a project and have no effect on gameplay or exports.

| Control | Action |
| --- | --- |
| **W** | Move along a world axis by dragging an arrow. Red is X, green is Y and blue is Z. |
| **E** | Rotate by dragging a colored ring. |
| **R** | Scale along a model axis by dragging a square handle. |
| **Esc** | Cancel the current handle drag. |
| **G** | Toggle the ground grid. |
| **Shift** | Temporarily reverse snapping during a drag. Toggle the magnet to keep snapping on. Adjust the step for each tool in the inspector. |
| **Ctrl+click** | Add or remove objects from the selection. The last selected object becomes active. |
| **Ctrl+D** | Duplicate the editable selection. |
| **Ctrl+Z / Ctrl+Y** | Undo or redo project changes including transforms, additions and deletions. |

Drag a handle to transform the editable selection together. Movement keeps the objects spaced apart. Rotation and scaling affect each object's own pivot. Inspector fields and Delete apply only to the active object. If a handle points directly toward the camera, orbit to expose it.

Use the cube button to show orange collision boxes for solid objects. These stay axis-aligned like the runtime collision system. The blue selection outline follows the model's rotation.

### Placing & Editing Objects
- **+ Add**: Places a new object into the scene (using your first model).
- **Dup**: Duplicates the selected object so you can quickly place rows of crates, walls, or coins.
- **Delete**: Removes the selected object.
- Select an object and edit its properties on the right:
  - **Name**: A label for you in the editor.
  - **Model**: Which 3D model this object uses.
  - **Tag**: A group name (like `"gem"`, `"enemy"`, or `"wall"`) so your Lua code can find all objects with that tag using `find_tag("gem")`.
  - **Solid**: When checked, `move_and_slide()` and `raycast()` will collide with this object. Uncheck it for things you walk through (like collectible coins or finish gates).
  - **Pos / Rot / Scale**: Position, rotation, and size in the world.

### World & PS1 Retro Effects
At the bottom of the right panel:
- **Fog Color / Fog Start / Fog End**: Controls the 90s distance fog that fades far-away objects into the background. Fog Start ranges `0.0`–`100.0`, Fog End ranges `0.0`–`200.0`.
- **PS1 Jitter**: Controls the classic PlayStation 1 vertex-snapping wobble (`0.0` = smooth, `1.0` = classic PS1).

---

## Chapter 4: Programming Basics (Lua from Zero!)

### Editing Lua in Studio

In **Code**, line numbers stay beside your script as you scroll. The header shows the line and column of the caret. Lua keywords appear in purple, engine calls in cyan, strings in green, numbers in orange and comments in gray. Move the caret next to a bracket to highlight its partner.

| Shortcut | What it does |
| --- | --- |
| **Enter** | Copies the current indentation and adds two spaces after common block openers such as `then`, `do` and `function init()`. Remove the extra spaces yourself when closing a block. |
| **Ctrl+Space** | Completes an engine function name. Try typing `move_a` first. Repeat to cycle matching names, then press Right to accept the selected ending. |
| **Ctrl+F** | Opens Find. Enter searches forward for exact, case-sensitive text. Shift+Enter searches backward. |
| **F3 / Shift+F3** | Moves to the next or previous match while Find is open. Search wraps around. |
| **Ctrl+H** | Opens the replacement field. Use **Replace match** to change one occurrence at a time. |
| **Ctrl+Z / Ctrl+Y** | Undoes or redoes edits during the current editing session. |
| **Esc** | Closes Find and leaves script editing without reverting the script. |

If **Run** reports a Lua error with a line number, Studio returns to **Code** and marks that line in red. Click the error in the console to jump back to it. Editing the script clears the highlight. Run again to check the fix.

The engine uses **Lua**, one of the easiest programming languages ever made. You write your code in the **CODE** tab.

### 1. Variables (Remembering Things)
A variable is just a named box that holds a value:
```lua
score = 0
speed = 6.5
player_name = "Gavin"
is_alive = true
```
- Use `local` inside functions when a variable is only needed temporarily: `local mx = 0`.
- Comments start with `--`. The engine ignores them—they are notes for you!

### 2. Making Decisions (`if / then / end`)
```lua
if score >= 10 then
  text("YOU WIN!", 100, 100, 255, 255, 80)
end
```
You can also use `and`, `or`, `not`, and `else`:
```lua
if key("SPACE") and grounded then
  vy = 8.5
end
```

### 3. Repeating Things (Loops)
If you have a list (a **table**) of objects, you can loop over every one of them:
```lua
for i, gem_id in ipairs(gems) do
  rot(gem_id, 0, time() * 120, 0)
end
```

### 4. The 3 Magic Game Functions
Every game in GAVINS ENGINE uses up to three special functions:

```lua
function init()
  -- Runs ONCE when you click RUN.
  -- Put setup code here: spawn the player, set starting score, etc.
end

function update(dt)
  -- Runs EVERY FRAME (usually 60 times per second).
  -- Put movement, controls, physics, and collision checks here.
end

function draw()
  -- Runs right after update(dt) every frame.
  -- Put 2D HUD text like score or health here.
end
```

#### What is `dt`?
`dt` stands for **Delta Time**—the fraction of a second since the last frame (around `0.0167` at 60 FPS).  
Always multiply movement speeds by `dt`:
```lua
move(player, 5 * dt, 0, 0) -- Moves 5 units per second on ANY computer!
```

---

## Chapter 5: Moving Objects, Cameras, & Collisions

### Finding & Spawning Objects
- **`id = spawn(model, x, y, z, [tag, solid])`**  
  Creates a new object in the world and gives you back its `id` number.
  ```lua
  player = spawn("bot", 0, 1, 0)
  ```
- **`destroy(id)`**  
  Removes an object from the game (great for collected coins or defeated enemies).
- **`list = find_tag(tag)`**  
  Returns a table of all object IDs from your **SCENE** that have that tag:
  ```lua
  gems = find_tag("gem")
  ```

### Moving, Rotating, & Scaling
- **`pos(id, x, y, z)`** — Teleports an object to exact coordinates.
- **`x, y, z = get_pos(id)`** — Reads an object's current position.
- **`rot(id, rx, ry, rz)`** — Sets rotation in degrees (`ry` spins left/right).
- **`rx, ry, rz = get_rot(id)`** — Reads current rotation.
- **`scale(id, sx, sy, sz)`** — Resizes an object.
- **`move(id, dx, dy, dz)`** — Nudges an object by `(dx, dy, dz)` without checking collisions.

### Smooth Collisions (`move_and_slide`)
For players and characters that shouldn't walk through walls or fall through floors, use `move_and_slide`:
```lua
local grounded, hit_y = move_and_slide(player, vx * dt, vy * dt, vz * dt)
if grounded and vy < 0 then
  vy = 0
end
```
- `move_and_slide` automatically stops the object against anything marked **Solid** in the **SCENE** (or spawned as solid).
- `grounded` is `true` when the object is standing on top of a solid surface!

### Checking Overlaps & Raycasts
- **`overlap(idA, idB)`** — Returns `true` if two objects' bounding boxes are touching. Perfect for picking up coins or hitting hazards:
  ```lua
  if overlap(player, coin) then
    destroy(coin)
    sfx("coin")
  end
  ```
- **`hit, dist, hit_id = raycast(ox, oy, oz, dx, dy, dz, max_dist)`** — Shoots an invisible laser from `(ox, oy, oz)` in direction `(dx, dy, dz)`. Great for shooting guns or checking line-of-sight!

### Camera, HUD Text, & 2D Billboard Sprites
- **`cam(x, y, z, tx, ty, tz)`** — Places the camera at `(x, y, z)` looking at target `(tx, ty, tz)`.
  ```lua
  local px, py, pz = get_pos(player)
  cam(px, py + 5, pz + 8, px, py + 1, pz) -- Classic 3rd-person follow cam!
  ```
- **`text(str, x, y, r, g, b)`** — Draws retro HUD text on the `320x240` screen (call inside `draw()`).
- **`billboard(x, y, z, size, r, g, b)`** — Draws a camera-facing colored sprite/particle in 3D space (call inside `update(dt)`).
- **`billboard_tex(model_name, x, y, z, size)`** — Draws a camera-facing 2D sprite using any model's 16x16 pixel texture!

---

## Chapter 6: Controls (Keyboard, Mouse, & Gamepad)

### Keyboard
- **`key("W")`** — Returns `true` while the key is held down (use for walking/driving).
- **`key_pressed("SPACE")`** — Returns `true` only on the single frame the key is pressed (use for jumping, shooting, or restarting).
- Common key names: `"W"`, `"A"`, `"S"`, `"D"`, `"UP"`, `"DOWN"`, `"LEFT"`, `"RIGHT"`, `"SPACE"`, `"SHIFT"`, `"R"`, `"E"`, `"ENTER"`.

### Mouse Look (For First-Person Games)
- **`lock_mouse(true)`** — Hides and locks the cursor to the game window (press `ESC` to unlock).
- **`dx, dy = mouse_delta()`** — How far the mouse moved this frame.
- **`mouse_down("left")`** / **`mouse_pressed("left")`** — Check `"left"`, `"right"`, or `"middle"` mouse buttons.

### Gamepad / Controller
- **`gamepad_axis("lx")`** — Returns `-1.0` to `1.0` for `"lx"`, `"ly"`, `"rx"`, `"ry"`, `"lt"`, `"rt"`.
- **`gamepad_btn("a")`** — Returns `true` if held (`"a"`, `"b"`, `"x"`, `"y"`, `"start"`, `"lb"`, `"rb"`, `"up"`, `"down"`, `"left"`, `"right"`).

---

## Chapter 7: Crispy 90s Sound & Music (`AUDIO` Tab)

### Built-in Retro Sound Effects
You can play instant synthesized retro sounds anywhere in Lua with zero setup:
```lua
sfx("jump")
sfx("coin")
sfx("hit")
sfx("shoot")
```

### Importing Your Own Audio Files (Low-Quality 90s PC Style)
1. Open the **AUDIO** tab (or **drag and drop** any `.wav`, `.ogg`, `.mp3`, or `.flac` file onto the engine window!).
2. Choose your **PC DAC Quality (8-bit Mono)**:
   - **8000 Hz (Extra Crispy)** — super crunchy early-90s PC speaker/DAC grit.
   - **11025 Hz (Classic 90s PC)** — classic Sound Blaster style (default).
   - **22050 Hz (Late 90s)** — slightly cleaner, still retro 8-bit.
3. Click **Play** to preview the sound.
4. Rename it if you want, then play it in Lua using its name:
   ```lua
   sfx("my_sound")
   ```

### Adding Background Music Without Any Code!
Want a song or ambient loop to play automatically when your game starts?
- Just check **Auto-Play (Loop)** next to your clip in the **AUDIO** tab! It will start and loop automatically whenever your game runs—no Lua code needed.

---

## Chapter 8: Saving High Scores & Progress

You can save and load numbers, text, or true/false values on the player's PC:
```lua
-- Load saved high score (defaults to 0 if no save exists yet)
best = load_val("best_score", 0)

-- When the player beats the record:
if score > best then
  best = score
  save_val("best_score", best)
end
```
Saves are stored automatically in `saves/<your_game_title>.sav`.

---

## Chapter 9: Exporting Your Game (`.exe` & Steam)

When your game is ready to share with friends or upload to Steam:
1. Click **Export .exe...** in the top bar.
2. Choose the output path (for example `exports/my_game/my_game.exe`).
3. **For a standard standalone Windows game:**
   - Uncheck **Export for Steam** and click **Export**.
   - You get a single self-contained `.exe` with all your code, models, scene, and crispy audio packed inside!
4. **For a Steam-compatible build:**
   - Check **Export for Steam (Steamworks SDK)**.
   - Enter your **Steam App ID** (leave `480` to test locally with Steam's Spacewar test app).
   - Keep **Write `steam_appid.txt`** checked for local testing (uncheck it for your final Steamworks depot upload).
   - Click **Export**. The engine copies `steam_api64.dll` right next to your `.exe`.
   - In Lua, you can use:
     - `steam_ready()` — `true` if connected to Steam.
     - `steam_name()` — the player's Steam profile name.
     - `steam_unlock("ACH_ID")` — unlocks a Steam achievement.
     - `steam_stat("STAT_NAME", 10)` — updates an integer Steam stat.

---

## Chapter 10: Mini-Project — Build a Coin Collector from Scratch

Try building this tiny game yourself to practice everything!

1. Choose **Blank Cartridge** on the project dashboard.
2. Go to **MODELS**:
   - Create a model named `coin` with a yellow **+Cyl** (scale `0.6, 0.2, 0.6`, rot `90, 0, 0`).
   - Create a model named `floor` with a dark-blue **+Box** (scale `16, 0.5, 16`, pos `0, -0.25, 0`).
3. Go to **SCENE**:
   - Set the existing object to model `floor`, tag `ground`, pos `0, 0, 0`, **Solid** checked.
   - Click **+ Add** 3 times, set each to model `coin`, tag `coin`, **Solid** unchecked, and spread them around (`-3, 1, -2`, `3, 1, -2`, `0, 1, 3`).
4. Go to **CODE** and paste:
   ```lua
   function init()
     player = spawn("box", 0, 1, 0)
     coins = find_tag("coin")
     score = 0
     vy = 0
     grounded = false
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
     vy = vy - 20 * dt
     grounded = move_and_slide(player, mx * dt, vy * dt, mz * dt)
     if grounded and vy < 0 then vy = 0 end

     for i = #coins, 1, -1 do
       local c = coins[i]
       rot(c, 0, time() * 180, 0)
       if overlap(player, c) then
         destroy(c)
         table.remove(coins, i)
         score = score + 1
         sfx("coin")
       end
     end

     local px, py, pz = get_pos(player)
     cam(px, py + 5, pz + 8, px, py + 0.5, pz)
   end

   function draw()
     text("COINS: " .. score, 8, 8, 255, 230, 80)
   end
   ```
5. Click **RUN** and play!

---

## Appendix: Complete Lua API Cheat Sheet

| Function | What It Does |
| :--- | :--- |
| `init()` / `update(dt)` / `draw()` | Lifecycle callbacks |
| `spawn(model, x, y, z, [tag, solid])` | Spawn a model, returns `id` |
| `play_animation(id, name [, loop, restart])` | Returns false for a missing entity or clip. Uses the clip's loop setting by default. Pass true for restart to replay the same clip from frame 0. |
| `set_animation_speed(id, speed)` | Sets the entity's playback multiplier from 0 to 16. Zero freezes the pose. |
| `current_animation(id)` | Returns the selected name or nil. A finished one-shot holds its final pose. |
| `animation_playing(id)` | True while a clip is advancing. |
| `stop_animation(id)` | Clears the clip and returns to the base pose. |
| `destroy(id)` | Remove an entity |
| `find_tag(tag)` | Returns list of entity IDs with `tag` |
| `pos(id, x, y, z)` / `get_pos(id)` | Set or get position |
| `rot(id, rx, ry, rz)` / `get_rot(id)` | Set or get rotation (degrees) |
| `scale(id, sx, sy, sz)` | Set scale |
| `move(id, dx, dy, dz)` | Move without collision |
| `solid(id, bool)` | Enable/disable solid collision |
| `move_and_slide(id, vx, vy, vz)` | Move with AABB collision; returns `grounded, hit_y` |
| `overlap(idA, idB)` | Returns `true` if AABBs touch |
| `raycast(ox,oy,oz, dx,dy,dz, max)` | Returns `hit, dist, id` |
| `cam(x, y, z, tx, ty, tz)` | Position & aim camera |
| `fog(r, g, b, start, end)` | Set fog color (0..1) and distances |
| `jitter(amount)` | Set PS1 vertex snap (`0` = off, `1` = classic) |
| `billboard(x, y, z, size, r, g, b)` | Draw colored 2D sprite in 3D |
| `billboard_tex(model, x, y, z, size)` | Draw model's 16x16 texture as 2D sprite |
| `text(str, x, y, r, g, b)` | Draw 2D HUD text |
| `key(name)` / `key_pressed(name)` | Keyboard held / just pressed |
| `lock_mouse(bool)` / `mouse_delta()` | Lock cursor & get `dx, dy` |
| `mouse_down(btn)` / `mouse_pressed(btn)` | Mouse buttons (`"left"`, `"right"`, `"middle"`) |
| `gamepad_axis(a)` / `gamepad_btn(b)` | Gamepad sticks & buttons |
| `sfx(name, [freq, dur])` | Play imported clip or `"jump"`, `"coin"`, `"hit"`, `"shoot"` |
| `save_val(k, v)` / `load_val(k, def)` | Save & load persistent values |
| `steam_ready()` / `steam_name()` | Steamworks status & persona name |
| `steam_unlock(ach)` / `steam_stat(s, v)` | Steam achievements & integer stats |
| `time()` / `reload()` / `print(...)` | Elapsed seconds, restart cart, console log |
