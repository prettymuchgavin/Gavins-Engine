#pragma once
#include "cartridge.hpp"
#include <string>
#include <vector>

class RetroSFX {
public:
    void Init();
    void Shutdown();

    void LoadCustomClips(const std::vector<AudioClip>& clips);
    void ClearCustomClips();
    void UpdateLoops();
    void StopAll();
    void PlayPreset(const std::string& preset, float freqOverride = 0.0f, float durOverride = 0.0f);
    void PreviewClip(const AudioClip& clip);

    static bool ImportAudioFile(const std::string& filePath, int targetSampleRate, AudioClip& outClip, std::string& outError);
};
