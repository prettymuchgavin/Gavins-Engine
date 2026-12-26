# GAVINS ENGINE

Welcome to GAVINS ENGINE! Build PS1-style 3D games on Windows with the built-in Studio. Edit scenes, models, textures, animations and Lua scripts, then export your game as a standalone executable.

## Build on Windows

Install Git and the MSYS2 MinGW toolchain. Make sure PowerShell can find `gcc`, `g++`, `ar` and `windres` on your PATH.

```powershell
git clone --recurse-submodules https://github.com/prettymuchgavin/Gavins-Engine.git
cd Gavins-Engine
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
.\gavins_engine.exe
```

If you already cloned the repository, run `git submodule update --init --recursive` from the project root before building.

Keep `player_stub.exe` alongside `gavins_engine.exe` for standalone exports.

## Create a game

Open a template from the Studio dashboard and save it as a new cartridge. Git ignores local cartridges, audio, saves and exports by default. Back up your game files separately.

See the [Studio guide](GUIDE.md) for editor controls and the [cartridge guide](AGENT_GUIDE.md) for Lua scripting.
