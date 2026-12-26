#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <array>

enum class PrimitiveType {
    Box = 0,
    Wedge = 1,
    Cylinder = 2,
    Pyramid = 3
};

struct ModelPrimitive {
    std::string name = "part";
    PrimitiveType type = PrimitiveType::Box;
    float pos[3] = {0.0f, 0.0f, 0.0f};
    float rot[3] = {0.0f, 0.0f, 0.0f};   // degrees
    float scale[3] = {1.0f, 1.0f, 1.0f};
    uint8_t color[4] = {200, 200, 200, 255};
};

struct PartKey {
    int frame=0;
    std::array<float,3> offset{}, angles{}, stretch{1,1,1};
    bool operator==(const PartKey& b) const {
        return frame==b.frame && offset==b.offset && angles==b.angles && stretch==b.stretch;
    }
};

struct MotionClip {
    std::string name;
    int frames=24, fps=24, easing=0;
    bool loop=true;
    std::vector<std::vector<PartKey>> tracks;
    bool operator==(const MotionClip& b) const {
        return name==b.name && frames==b.frames && fps==b.fps && loop==b.loop &&
               easing==b.easing && tracks==b.tracks;
    }
};

struct ModelDef {
    std::string name = "new_model";
    std::vector<ModelPrimitive> primitives;
    bool useTexture = false;
    // 16x16 RGBA pixel texture (1024 bytes)
    std::vector<uint8_t> pixels = std::vector<uint8_t>(16 * 16 * 4, 255);
    std::vector<MotionClip> clips;
};

struct SceneObject {
    std::string name = "object";
    std::string modelName = "crate";
    std::string tag = "";
    float pos[3] = {0.0f, 0.0f, 0.0f};
    float rot[3] = {0.0f, 0.0f, 0.0f};
    float scale[3] = {1.0f, 1.0f, 1.0f};
    bool solid = true;
};

struct AudioClip {
    std::string name = "sound";
    int sampleRate = 11025; // 8000, 11025, or 22050 Hz
    int bits = 8;           // 8-bit unsigned PCM for crispy 90s PC sound
    bool autoPlayLoop = false;
    std::vector<uint8_t> pcm;
};

struct Cartridge {
    std::string title = "UNTITLED 96";
    std::string luaCode;
    float fogColor[3] = {0.08f, 0.08f, 0.14f};
    float fogStart = 14.0f;
    float fogEnd = 42.0f;
    float jitterAmount = 1.0f; // 0 = off, 1 = classic PS1 snap
    uint32_t steamAppId = 480; // 480 = Spacewar test AppID
    std::vector<ModelDef> models;
    std::vector<SceneObject> scene;
    std::vector<AudioClip> audio;
};

bool SaveCartridgeToString(const Cartridge& cart, std::string& outJson, std::string& outError);
bool LoadCartridgeFromString(const std::string& jsonStr, Cartridge& outCart, std::string& outError);
bool SaveCartridge(const std::string& path, const Cartridge& cart, std::string& outError);
bool LoadCartridge(const std::string& path, Cartridge& outCart, std::string& outError);
Cartridge CreateDefaultCartridge();
Cartridge CreateFpsTemplateCartridge();
Cartridge CreateRacerTemplateCartridge();
