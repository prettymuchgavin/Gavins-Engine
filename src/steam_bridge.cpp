#include "steam_bridge.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {
    using fn_InitFlat = int (*)(char* pOutErrMsg);
    using fn_Shutdown = void (*)();
    using fn_RunCallbacks = void (*)();
    using fn_RestartAppIfNecessary = bool (*)(uint32_t unOwnAppID);
    using fn_SteamFriends = void* (*)();
    using fn_GetPersonaName = const char* (*)(void* self);
    using fn_SteamUserStats = void* (*)();
    using fn_SetAchievement = bool (*)(void* self, const char* pchName);
    using fn_SetStatInt32 = bool (*)(void* self, const char* pchName, int32_t nData);
    using fn_StoreStats = bool (*)(void* self);

    fn_InitFlat pInitFlat = nullptr;
    fn_Shutdown pShutdown = nullptr;
    fn_RunCallbacks pRunCallbacks = nullptr;
    fn_RestartAppIfNecessary pRestartAppIfNecessary = nullptr;
    fn_SteamFriends pSteamFriends = nullptr;
    fn_GetPersonaName pGetPersonaName = nullptr;
    fn_SteamUserStats pSteamUserStats = nullptr;
    fn_SetAchievement pSetAchievement = nullptr;
    fn_SetStatInt32 pSetStatInt32 = nullptr;
    fn_StoreStats pStoreStats = nullptr;
}

SteamBridge::~SteamBridge() {
    Shutdown();
}

bool SteamBridge::Init(uint32_t appId, bool checkRestart, bool& outNeedsRestart, std::string& outError) {
    outNeedsRestart = false;
    Shutdown();

#ifdef _WIN32
    HMODULE mod = LoadLibraryA("steam_api64.dll");
    if (!mod) {
        outError = "steam_api64.dll not found";
        return false;
    }
    dll_ = mod;

    pInitFlat = reinterpret_cast<fn_InitFlat>(GetProcAddress(mod, "SteamAPI_InitFlat"));
    pShutdown = reinterpret_cast<fn_Shutdown>(GetProcAddress(mod, "SteamAPI_Shutdown"));
    pRunCallbacks = reinterpret_cast<fn_RunCallbacks>(GetProcAddress(mod, "SteamAPI_RunCallbacks"));
    pRestartAppIfNecessary = reinterpret_cast<fn_RestartAppIfNecessary>(GetProcAddress(mod, "SteamAPI_RestartAppIfNecessary"));
    pSteamFriends = reinterpret_cast<fn_SteamFriends>(GetProcAddress(mod, "SteamAPI_SteamFriends_v018"));
    pGetPersonaName = reinterpret_cast<fn_GetPersonaName>(GetProcAddress(mod, "SteamAPI_ISteamFriends_GetPersonaName"));
    pSteamUserStats = reinterpret_cast<fn_SteamUserStats>(GetProcAddress(mod, "SteamAPI_SteamUserStats_v013"));
    pSetAchievement = reinterpret_cast<fn_SetAchievement>(GetProcAddress(mod, "SteamAPI_ISteamUserStats_SetAchievement"));
    pSetStatInt32 = reinterpret_cast<fn_SetStatInt32>(GetProcAddress(mod, "SteamAPI_ISteamUserStats_SetStatInt32"));
    pStoreStats = reinterpret_cast<fn_StoreStats>(GetProcAddress(mod, "SteamAPI_ISteamUserStats_StoreStats"));

    if (!pInitFlat || !pShutdown || !pRunCallbacks) {
        outError = "Missing SteamAPI flat symbols in steam_api64.dll";
        FreeLibrary(mod);
        dll_ = nullptr;
        return false;
    }

    if (checkRestart && appId > 0 && pRestartAppIfNecessary) {
        if (pRestartAppIfNecessary(appId)) {
            outNeedsRestart = true;
            return false;
        }
    }

    char errMsg[1024]{};
    int res = pInitFlat(errMsg);
    if (res != 0) {
        outError = errMsg[0] ? std::string(errMsg) : ("SteamAPI_InitFlat failed with code " + std::to_string(res));
        return false;
    }

    ready_ = true;
    return true;
#else
    (void)appId;
    (void)checkRestart;
    outError = "Steamworks bridge only implemented on Windows";
    return false;
#endif
}

void SteamBridge::RunCallbacks() {
    if (ready_ && pRunCallbacks) {
        pRunCallbacks();
    }
}

void SteamBridge::Shutdown() {
    if (ready_ && pShutdown) {
        pShutdown();
    }
    ready_ = false;
#ifdef _WIN32
    if (dll_) {
        FreeLibrary(static_cast<HMODULE>(dll_));
        dll_ = nullptr;
    }
#endif
}

std::string SteamBridge::GetPersonaName() const {
    if (!ready_ || !pSteamFriends || !pGetPersonaName) return "Player";
    void* friends = pSteamFriends();
    if (!friends) return "Player";
    const char* name = pGetPersonaName(friends);
    return name ? std::string(name) : "Player";
}

bool SteamBridge::UnlockAchievement(const std::string& achievementId) {
    if (!ready_ || !pSteamUserStats || !pSetAchievement || !pStoreStats) return false;
    void* stats = pSteamUserStats();
    if (!stats) return false;
    if (!pSetAchievement(stats, achievementId.c_str())) return false;
    return pStoreStats(stats);
}

bool SteamBridge::SetStatInt(const std::string& statName, int value) {
    if (!ready_ || !pSteamUserStats || !pSetStatInt32 || !pStoreStats) return false;
    void* stats = pSteamUserStats();
    if (!stats) return false;
    if (!pSetStatInt32(stats, statName.c_str(), static_cast<int32_t>(value))) return false;
    return pStoreStats(stats);
}
