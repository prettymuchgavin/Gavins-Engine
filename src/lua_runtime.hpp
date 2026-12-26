#pragma once
#include "cartridge.hpp"
#include "ps1_renderer.hpp"
#include "sfx.hpp"
#include "steam_bridge.hpp"
#include "raylib.h"
#include <string>
#include <unordered_map>
#include <vector>

struct lua_State;

struct RuntimeEntity {
    int id = 0;
    std::string modelName;
    std::string tag;
    Vector3 pos{0, 0, 0};
    Vector3 rot{0, 0, 0};
    Vector3 scale{1, 1, 1};
    bool solid = true;
    bool alive = true;
    std::string animation;
    float frame=0, speed=1;
    bool looping=false, playing=false;
};

struct HudTextCmd {
    std::string text;
    int x = 0;
    int y = 0;
    Color color = WHITE;
};

struct BillboardCmd {
    std::string modelName; // empty = solid colored sprite
    Vector3 pos{0, 0, 0};
    float size = 1.0f;
    Color tint = WHITE;
};

class LuaRuntime {
public:
    ~LuaRuntime();

    bool Start(const Cartridge& cart, RetroSFX* sfx, SteamBridge* steam = nullptr);
    void Stop();
    void Update(float dt);
    void Render(PS1Renderer& renderer);

    bool IsRunning() const { return running_; }
    bool IsPaused() const { return paused_; }
    void TogglePause();
    bool NeedsReload() const { return reloadRequested_; }
    const std::vector<std::string>& GetLogs() const { return logs_; }
    void ClearLogs() { logs_.clear(); }
    void Log(const std::string& msg);

    // Helpers used by Lua C bindings
    int SpawnEntity(const std::string& model, float x, float y, float z, const std::string& tag = "", bool solid = true);
    RuntimeEntity* FindEntity(int id);
    const MotionClip* Clip(const RuntimeEntity& entity,const std::string& name) const;
    AABB GetEntityWorldAABB(const RuntimeEntity& e) const;
    const std::vector<RuntimeEntity>& GetEntities() const { return entities_; }
    RetroSFX* GetSFX() const { return sfx_; }
    SteamBridge* GetSteam() const { return steam_; }
    float GetElapsed() const { return elapsed_; }
    void RequestReload() { reloadRequested_ = true; }
    void SetMouseLocked(bool locked);
    const std::string& GetSavePath() const { return saveFilePath_; }

    Camera3D camera{};
    float fogColor[3] = {0.07f, 0.06f, 0.14f};
    float fogStart = 12.0f;
    float fogEnd = 36.0f;
    float jitterAmount = 1.0f;
    bool mouseLocked = false;
    std::vector<HudTextCmd> hudTexts;
    std::vector<BillboardCmd> billboards;

private:
    lua_State* L_ = nullptr;
    bool running_ = false;
    bool paused_ = false;
    bool reloadRequested_ = false;
    Vector2 cursorBeforeLock_{};
    float elapsed_ = 0.0f;
    int nextId_ = 1;

    const Cartridge* cart_ = nullptr;
    RetroSFX* sfx_ = nullptr;
    SteamBridge* steam_ = nullptr;
    std::vector<RuntimeEntity> entities_;
    std::unordered_map<std::string, const ModelDef*> modelLookup_;
    std::unordered_map<std::string, AABB> localAABBs_;
    std::vector<std::string> logs_;
    std::string saveFilePath_;

    void RegisterAPI();
    bool CallGlobalFunc(const char* name, int nargs = 0);
};
