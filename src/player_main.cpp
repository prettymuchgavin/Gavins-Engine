#include "cartridge.hpp"
#include "lua_runtime.hpp"
#include "ps1_renderer.hpp"
#include "sfx.hpp"
#include "steam_bridge.hpp"
#include "raylib.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>

#ifdef _WIN32
extern "C" __declspec(dllimport) unsigned long __stdcall GetModuleFileNameA(void* hModule, char* lpFilename, unsigned long nSize);
#endif

static std::string GetSelfExePath(const char* argv0) {
#ifdef _WIN32
    char buf[1024]{};
    unsigned long len = GetModuleFileNameA(nullptr, buf, sizeof(buf) - 1);
    if (len > 0) return std::string(buf, len);
#endif
    return argv0 ? std::string(argv0) : "";
}

static bool TryLoadEmbeddedCartridge(const std::string& exePath, Cartridge& outCart) {
    if (exePath.empty()) return false;
    std::ifstream f(exePath, std::ios::binary | std::ios::ate);
    if (!f.is_open()) return false;

    std::streamoff fileSize = f.tellg();
    if (fileSize < 16) return false;

    f.seekg(fileSize - 16);
    uint64_t payloadSize = 0;
    char magic[8]{};
    f.read(reinterpret_cast<char*>(&payloadSize), sizeof(payloadSize));
    f.read(magic, sizeof(magic));

    if (std::memcmp(magic, "G3DCART1", 8) != 0) return false;
    if (payloadSize == 0 || static_cast<std::streamoff>(payloadSize + 16) > fileSize) return false;

    f.seekg(fileSize - 16 - static_cast<std::streamoff>(payloadSize));
    std::string jsonStr(payloadSize, '\0');
    f.read(jsonStr.data(), static_cast<std::streamsize>(payloadSize));

    std::string err;
    return LoadCartridgeFromString(jsonStr, outCart, err);
}

int main(int argc, char** argv) {
    Cartridge cart;
    bool loaded = TryLoadEmbeddedCartridge(GetSelfExePath(argc > 0 ? argv[0] : nullptr), cart);
    if (!loaded && argc > 1) {
        std::string err;
        loaded = LoadCartridge(argv[1], cart, err);
    }
    if (!loaded) {
        cart = CreateDefaultCartridge();
    }

    SteamBridge steam;
    bool needsRestart = false;
    std::string steamErr;
    steam.Init(cart.steamAppId, true, needsRestart, steamErr);
    if (needsRestart) {
        return 0;
    }

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(960, 720, cart.title.c_str());
    SetTargetFPS(60);

    PS1Renderer renderer;
    renderer.Init();

    RetroSFX sfx;
    sfx.Init();

    LuaRuntime runtime;
    runtime.Start(cart, &sfx, &steam);

    while (!WindowShouldClose()) {
        steam.RunCallbacks();
        float dt = std::min(GetFrameTime(), 0.05f);
        if (runtime.IsRunning()) {
            runtime.Update(dt);
            if (runtime.NeedsReload()) {
                runtime.Start(cart, &sfx, &steam);
            }
            runtime.Render(renderer);
        } else {
            renderer.BeginFrame(cart.fogColor, cart.fogStart, cart.fogEnd, cart.jitterAmount);
            const auto& logs = runtime.GetLogs();
            if (!logs.empty()) {
                DrawText(logs.back().c_str(), 8, 8, 10, RED);
            }
            renderer.EndFrame();
        }

        BeginDrawing();
        ClearBackground(BLACK);
        int winW = GetScreenWidth();
        int winH = GetScreenHeight();
        float scale = std::min(static_cast<float>(winW) / PS1Renderer::RENDER_W,
                               static_cast<float>(winH) / PS1Renderer::RENDER_H);
        float drawW = PS1Renderer::RENDER_W * scale;
        float drawH = PS1Renderer::RENDER_H * scale;
        Rectangle src{0.0f, 0.0f, static_cast<float>(PS1Renderer::RENDER_W), -static_cast<float>(PS1Renderer::RENDER_H)};
        Rectangle dst{(winW - drawW) * 0.5f, (winH - drawH) * 0.5f, drawW, drawH};
        DrawTexturePro(renderer.GetTarget().texture, src, dst, {0, 0}, 0.0f, WHITE);
        EndDrawing();
    }

    runtime.Stop();
    sfx.Shutdown();
    renderer.Shutdown();
    steam.Shutdown();
    CloseWindow();
    return 0;
}
