param(
    [switch]$Clean
)

$ErrorActionPreference = "Stop"
$BuildDir = "build"
if ($Clean -and (Test-Path $BuildDir)) {
    Remove-Item -Recurse -Force $BuildDir
}
New-Item -ItemType Directory -Force -Path "$BuildDir/obj_raylib", "$BuildDir/obj_lua", "$BuildDir/obj_imgui", "$BuildDir/obj_app" | Out-Null

# 1. Build Raylib static library if missing
$RaylibLib = "$BuildDir/libraylib.a"
if (-not (Test-Path $RaylibLib)) {
    Write-Host "[1/4] Building Raylib..."
    $raylibSources = @(
        "third_party/raylib/src/rcore.c",
        "third_party/raylib/src/rshapes.c",
        "third_party/raylib/src/rtextures.c",
        "third_party/raylib/src/rtext.c",
        "third_party/raylib/src/rmodels.c",
        "third_party/raylib/src/utils.c",
        "third_party/raylib/src/raudio.c",
        "third_party/raylib/src/rglfw.c"
    )
    $objs = @()
    foreach ($src in $raylibSources) {
        $name = [System.IO.Path]::GetFileNameWithoutExtension($src)
        $obj = "$BuildDir/obj_raylib/$name.o"
        $objs += $obj
        & gcc -O2 -DPLATFORM_DESKTOP -D_GLFW_WIN32 -Ithird_party/raylib/src -Ithird_party/raylib/src/external/glfw/include -c $src -o $obj
        if ($LASTEXITCODE -ne 0) { throw "Failed compiling $src" }
    }
    & ar rcs $RaylibLib @objs
    if ($LASTEXITCODE -ne 0) { throw "Failed archiving libraylib.a" }
}

# 2. Build Lua 5.4 static library if missing
$LuaLib = "$BuildDir/liblua.a"
if (-not (Test-Path $LuaLib)) {
    Write-Host "[2/4] Building Lua 5.4..."
    $luaSources = Get-ChildItem "third_party/lua/*.c" | Where-Object {
        $_.Name -notin @("lua.c", "luac.c", "onelua.c")
    }
    $objs = @()
    foreach ($src in $luaSources) {
        $name = [System.IO.Path]::GetFileNameWithoutExtension($src.Name)
        $obj = "$BuildDir/obj_lua/$name.o"
        $objs += $obj
        & gcc -O2 -Ithird_party/lua -c $src.FullName -o $obj
        if ($LASTEXITCODE -ne 0) { throw "Failed compiling $($src.Name)" }
    }
    & ar rcs $LuaLib @objs
    if ($LASTEXITCODE -ne 0) { throw "Failed archiving liblua.a" }
}

# 3. Build ImGui + rlImGui static library if missing
$ImguiLib = "$BuildDir/libimgui.a"
if (-not (Test-Path $ImguiLib)) {
    Write-Host "[3/4] Building Dear ImGui + rlImGui..."
    $imguiSources = @(
        "third_party/imgui/imgui.cpp",
        "third_party/imgui/imgui_draw.cpp",
        "third_party/imgui/imgui_tables.cpp",
        "third_party/imgui/imgui_widgets.cpp",
        "third_party/rlImGui/rlImGui.cpp"
    )
    $objs = @()
    foreach ($src in $imguiSources) {
        $name = [System.IO.Path]::GetFileNameWithoutExtension($src)
        $obj = "$BuildDir/obj_imgui/$name.o"
        $objs += $obj
        & g++ -std=c++17 -O2 -Ithird_party/imgui -Ithird_party/rlImGui -Ithird_party/raylib/src -c $src -o $obj
        if ($LASTEXITCODE -ne 0) { throw "Failed compiling $src" }
    }
    & ar rcs $ImguiLib @objs
    if ($LASTEXITCODE -ne 0) { throw "Failed archiving libimgui.a" }
}

# 3b. Compile the .rc to embed the exe icon (gavin_engine.ico)
$IconRc = "gavin_engine.rc"
$IconObj = "$BuildDir/obj_app/gavin_engine_icon.o"
& windres --input=$IconRc -o $IconObj
if ($LASTEXITCODE -ne 0) { throw "Failed embedding icon" }

# 4. Build Gavin's Engine & Standalone Player Stub
Write-Host "[4/4] Building gavins_engine.exe and player_stub.exe..."
$sharedSources = @(
    "src/cartridge.cpp",
    "src/ps1_renderer.cpp",
    "src/sfx.cpp",
    "src/steam_bridge.cpp",
    "src/lua_runtime.cpp"
)

$sharedObjs = @()
foreach ($src in $sharedSources) {
    $name = [System.IO.Path]::GetFileNameWithoutExtension($src)
    $obj = "$BuildDir/obj_app/$name.o"
    $sharedObjs += $obj
    & g++ -std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers -Isrc -Ithird_party -Ithird_party/raylib/src -Ithird_party/lua -c $src -o $obj
    if ($LASTEXITCODE -ne 0) { throw "Failed compiling $src" }
}

& g++ -std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers -Isrc -Ithird_party -Ithird_party/raylib/src -Ithird_party/imgui -Ithird_party/rlImGui -Ithird_party/lua -c "src/main.cpp" -o "$BuildDir/obj_app/main.o"
if ($LASTEXITCODE -ne 0) { throw "Failed compiling src/main.cpp" }

& g++ -std=c++17 -O2 -Wall -Wextra -Isrc -c "src/project.cpp" -o "$BuildDir/obj_app/project.o"
if ($LASTEXITCODE -ne 0) { throw "Failed compiling src/project.cpp" }
& g++ -O2 -o gavins_engine.exe "$BuildDir/obj_app/main.o" "$BuildDir/obj_app/project.o" @sharedObjs $ImguiLib $LuaLib $RaylibLib -lopengl32 -lgdi32 -lwinmm -static-libgcc -static-libstdc++ $IconObj
if ($LASTEXITCODE -ne 0) { throw "Failed linking gavins_engine.exe" }

& g++ -std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers -Isrc -Ithird_party -Ithird_party/raylib/src -Ithird_party/lua -c "src/player_main.cpp" -o "$BuildDir/obj_app/player_main.o"
if ($LASTEXITCODE -ne 0) { throw "Failed compiling src/player_main.cpp" }

& g++ -O2 -o player_stub.exe "$BuildDir/obj_app/player_main.o" @sharedObjs $LuaLib $RaylibLib -lopengl32 -lgdi32 -lwinmm -static-libgcc -static-libstdc++ $IconObj
if ($LASTEXITCODE -ne 0) { throw "Failed linking player_stub.exe" }
Write-Host "Build succeeded: gavins_engine.exe, player_stub.exe"
