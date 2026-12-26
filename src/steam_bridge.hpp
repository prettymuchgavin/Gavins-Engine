#pragma once
#include <cstdint>
#include <string>

class SteamBridge {
public:
    ~SteamBridge();

    // Returns false if steam_api64.dll is missing or Steam is not running.
    // Sets outNeedsRestart = true if SteamAPI_RestartAppIfNecessary requested a relaunch via Steam.
    bool Init(uint32_t appId, bool checkRestart, bool& outNeedsRestart, std::string& outError);
    void RunCallbacks();
    void Shutdown();

    bool IsReady() const { return ready_; }
    std::string GetPersonaName() const;
    bool UnlockAchievement(const std::string& achievementId);
    bool SetStatInt(const std::string& statName, int value);

private:
    void* dll_ = nullptr;
    bool ready_ = false;
};
