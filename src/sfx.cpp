#include "sfx.hpp"
#include "raylib.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;

static Sound BuildToneSound(float startFreq, float endFreq, float durationSec, int waveType, float volume) {
    const int sampleRate = 22050;
    int sampleCount = static_cast<int>(sampleRate * durationSec);
    if (sampleCount < 64) sampleCount = 64;

    std::vector<int16_t> samples(sampleCount);
    float phase = 0.0f;
    for (int i = 0; i < sampleCount; ++i) {
        float t = static_cast<float>(i) / sampleCount;
        float freq = startFreq + (endFreq - startFreq) * t;
        float env = 1.0f - t;
        phase += freq / sampleRate;
        if (phase >= 1.0f) phase -= 1.0f;

        float v = 0.0f;
        if (waveType == 0) {
            v = (phase < 0.5f) ? 1.0f : -1.0f;
        } else if (waveType == 1) {
            v = 1.0f - 4.0f * std::fabs(phase - 0.5f);
        } else {
            v = (static_cast<float>(std::rand()) / RAND_MAX) * 2.0f - 1.0f;
        }
        samples[i] = static_cast<int16_t>(v * env * volume * 32767.0f);
    }

    Wave w{};
    w.frameCount = static_cast<unsigned int>(sampleCount);
    w.sampleRate = sampleRate;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = samples.data();

    return LoadSoundFromWave(w);
}

static Sound g_sfxJump{}, g_sfxCoin{}, g_sfxHit{}, g_sfxShoot{};
static Sound g_previewSound{};
static bool g_hasPreview = false;
static bool g_sfxInit = false;
static std::unordered_map<std::string, Sound> g_customSounds;
static std::vector<std::string> g_loopingClips;

static Sound SoundFromAudioClip(const AudioClip& clip) {
    if (clip.pcm.empty()) return Sound{};
    Wave w{};
    w.frameCount = static_cast<unsigned int>(clip.pcm.size());
    w.sampleRate = static_cast<unsigned int>(std::max(4000, clip.sampleRate));
    w.sampleSize = 8;
    w.channels = 1;
    w.data = const_cast<uint8_t*>(clip.pcm.data());
    return LoadSoundFromWave(w);
}

void RetroSFX::Init() {
    if (!IsAudioDeviceReady()) {
        InitAudioDevice();
    }
    if (IsAudioDeviceReady()) {
        g_sfxJump = BuildToneSound(220.0f, 620.0f, 0.14f, 0, 0.25f);
        g_sfxCoin = BuildToneSound(660.0f, 1320.0f, 0.12f, 0, 0.22f);
        g_sfxHit = BuildToneSound(160.0f, 55.0f, 0.18f, 2, 0.30f);
        g_sfxShoot = BuildToneSound(880.0f, 200.0f, 0.11f, 0, 0.22f);
        g_sfxInit = true;
    }
}

void RetroSFX::ClearCustomClips() {
    g_loopingClips.clear();
    for (auto& kv : g_customSounds) {
        StopSound(kv.second);
        UnloadSound(kv.second);
    }
    g_customSounds.clear();
}

void RetroSFX::LoadCustomClips(const std::vector<AudioClip>& clips) {
    ClearCustomClips();
    if (!g_sfxInit) return;
    for (const auto& c : clips) {
        if (!c.pcm.empty() && !c.name.empty()) {
            Sound s = SoundFromAudioClip(c);
            g_customSounds[c.name] = s;
            if (c.autoPlayLoop) {
                g_loopingClips.push_back(c.name);
                PlaySound(s);
            }
        }
    }
}

void RetroSFX::UpdateLoops() {
    if (!g_sfxInit) return;
    for (const auto& name : g_loopingClips) {
        auto it = g_customSounds.find(name);
        if (it != g_customSounds.end() && !IsSoundPlaying(it->second)) {
            PlaySound(it->second);
        }
    }
}

void RetroSFX::StopAll() {
    g_loopingClips.clear();
    for (auto& kv : g_customSounds) {
        StopSound(kv.second);
    }
}

void RetroSFX::Shutdown() {
    ClearCustomClips();
    if (g_hasPreview) {
        UnloadSound(g_previewSound);
        g_hasPreview = false;
    }
    if (g_sfxInit) {
        UnloadSound(g_sfxJump);
        UnloadSound(g_sfxCoin);
        UnloadSound(g_sfxHit);
        UnloadSound(g_sfxShoot);
        g_sfxInit = false;
    }
    if (IsAudioDeviceReady()) {
        CloseAudioDevice();
    }
}

void RetroSFX::PlayPreset(const std::string& preset, float freqOverride, float durOverride) {
    if (!g_sfxInit) return;
    auto it = g_customSounds.find(preset);
    if (it != g_customSounds.end()) {
        PlaySound(it->second);
        return;
    }
    if (preset == "jump") PlaySound(g_sfxJump);
    else if (preset == "coin") PlaySound(g_sfxCoin);
    else if (preset == "hit") PlaySound(g_sfxHit);
    else if (preset == "shoot") PlaySound(g_sfxShoot);
    else {
        float f = (freqOverride > 0.0f) ? freqOverride : 440.0f;
        (void)durOverride;
        SetSoundPitch(g_sfxCoin, f / 660.0f);
        PlaySound(g_sfxCoin);
        SetSoundPitch(g_sfxCoin, 1.0f);
    }
}

void RetroSFX::PreviewClip(const AudioClip& clip) {
    if (!g_sfxInit || clip.pcm.empty()) return;
    if (g_hasPreview) {
        StopSound(g_previewSound);
        UnloadSound(g_previewSound);
        g_hasPreview = false;
    }
    g_previewSound = SoundFromAudioClip(clip);
    g_hasPreview = true;
    PlaySound(g_previewSound);
}

bool RetroSFX::ImportAudioFile(const std::string& filePath, int targetSampleRate, AudioClip& outClip, std::string& outError) {
    if (!fs::exists(filePath)) {
        outError = "File not found: " + filePath;
        return false;
    }
    Wave w = LoadWave(filePath.c_str());
    if (w.frameCount == 0 || w.data == nullptr) {
        outError = "Unsupported or invalid audio file (use .wav, .ogg, .mp3, or .flac)";
        return false;
    }

    int rate = std::clamp(targetSampleRate, 6000, 22050);
    WaveFormat(&w, rate, 8, 1);

    outClip.name = fs::path(filePath).stem().string();
    outClip.sampleRate = rate;
    outClip.bits = 8;
    outClip.pcm.resize(w.frameCount);

    const uint8_t* raw = static_cast<const uint8_t*>(w.data);
    for (unsigned int i = 0; i < w.frameCount; ++i) {
        uint8_t s = raw[i];
        if (rate <= 11025) {
            s = static_cast<uint8_t>(s & 0xFE);
        }
        outClip.pcm[i] = s;
    }

    UnloadWave(w);
    return true;
}
