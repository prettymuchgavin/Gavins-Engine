#include "cartridge.hpp"
#include "motion.hpp"
#include "nlohmann/json.hpp"
#include <algorithm>
#include <fstream>
#include <sstream>

using json = nlohmann::json;

static std::string Base64Encode(const std::vector<uint8_t>& data) {
    static const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((data.size() + 2) / 3) * 4);
    for (size_t i = 0; i < data.size(); i += 3) {
        uint32_t b = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < data.size()) b |= static_cast<uint32_t>(data[i + 1]) << 8;
        if (i + 2 < data.size()) b |= static_cast<uint32_t>(data[i + 2]);
        out.push_back(tbl[(b >> 18) & 0x3F]);
        out.push_back(tbl[(b >> 12) & 0x3F]);
        out.push_back((i + 1 < data.size()) ? tbl[(b >> 6) & 0x3F] : '=');
        out.push_back((i + 2 < data.size()) ? tbl[b & 0x3F] : '=');
    }
    return out;
}

static std::vector<uint8_t> Base64Decode(const std::string& in) {
    static int T[256];
    static bool init = false;
    if (!init) {
        std::fill(std::begin(T), std::end(T), -1);
        const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; ++i) T[static_cast<uint8_t>(tbl[i])] = i;
        init = true;
    }
    std::vector<uint8_t> out;
    int val = 0, valb = -8;
    for (unsigned char c : in) {
        if (T[c] == -1) {
            if (c == '=') break;
            continue;
        }
        val = (val << 6) + T[c];
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<uint8_t>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return out;
}

static const char* PrimTypeToStr(PrimitiveType t) {
    switch (t) {
        case PrimitiveType::Box: return "box";
        case PrimitiveType::Wedge: return "wedge";
        case PrimitiveType::Cylinder: return "cylinder";
        case PrimitiveType::Pyramid: return "pyramid";
    }
    return "box";
}

static PrimitiveType StrToPrimType(const std::string& s) {
    if (s == "wedge") return PrimitiveType::Wedge;
    if (s == "cylinder") return PrimitiveType::Cylinder;
    if (s == "pyramid") return PrimitiveType::Pyramid;
    return PrimitiveType::Box;
}

bool SaveCartridgeToString(const Cartridge& cart, std::string& outJson, std::string& outError) {
    try {
        json j;
        j["format"] = "g3d_v1";
        j["title"] = cart.title;
        j["luaCode"] = cart.luaCode;
        j["fogColor"] = {cart.fogColor[0], cart.fogColor[1], cart.fogColor[2]};
        j["fogStart"] = cart.fogStart;
        j["fogEnd"] = cart.fogEnd;
        j["jitterAmount"] = cart.jitterAmount;
        j["steamAppId"] = cart.steamAppId;

        j["models"] = json::array();
        for (const auto& m : cart.models) {
            json jm;
            jm["name"] = m.name;
            jm["useTexture"] = m.useTexture;
            if (m.useTexture || std::any_of(m.pixels.begin(),m.pixels.end(),[](uint8_t v){return v!=255;})) {
                jm["pixels"] = m.pixels;
            }
            jm["primitives"] = json::array();
            for (const auto& p : m.primitives) {
                json jp;
                jp["name"] = p.name;
                jp["type"] = PrimTypeToStr(p.type);
                jp["pos"] = {p.pos[0], p.pos[1], p.pos[2]};
                jp["rot"] = {p.rot[0], p.rot[1], p.rot[2]};
                jp["scale"] = {p.scale[0], p.scale[1], p.scale[2]};
                jp["color"] = {p.color[0], p.color[1], p.color[2], p.color[3]};
                jm["primitives"].push_back(jp);
            }
            for (const auto& clip:m.clips) {
                json c={{"name",clip.name},{"frames",clip.frames},{"fps",clip.fps},
                        {"loop",clip.loop},{"easing",clip.easing},{"keys",json::array()}};
                for (size_t i=0;i<clip.tracks.size();++i)
                    for (const auto& k:clip.tracks[i])
                        c["keys"].push_back({{"part",i},{"frame",k.frame},{"offset",k.offset},
                                             {"angles",k.angles},{"stretch",k.stretch}});
                jm["clips"].push_back(std::move(c));
            }
            j["models"].push_back(jm);
        }

        j["scene"] = json::array();
        for (const auto& s : cart.scene) {
            json js;
            js["name"] = s.name;
            js["model"] = s.modelName;
            js["tag"] = s.tag;
            js["pos"] = {s.pos[0], s.pos[1], s.pos[2]};
            js["rot"] = {s.rot[0], s.rot[1], s.rot[2]};
            js["scale"] = {s.scale[0], s.scale[1], s.scale[2]};
            js["solid"] = s.solid;
            j["scene"].push_back(js);
        }

        j["audio"] = json::array();
        for (const auto& a : cart.audio) {
            json ja;
            ja["name"] = a.name;
            ja["sampleRate"] = a.sampleRate;
            ja["bits"] = a.bits;
            ja["autoPlayLoop"] = a.autoPlayLoop;
            ja["pcm"] = Base64Encode(a.pcm);
            j["audio"].push_back(ja);
        }

        outJson = j.dump(2);
        return true;
    } catch (const std::exception& e) {
        outError = e.what();
        return false;
    }
}

bool SaveCartridge(const std::string& path, const Cartridge& cart, std::string& outError) {
    std::string data;
    if (!SaveCartridgeToString(cart, data, outError)) return false;
    std::ofstream f(path, std::ios::binary);
    if (!f.is_open()) {
        outError = "Could not open file for writing: " + path;
        return false;
    }
    f.write(data.data(), static_cast<std::streamsize>(data.size()));
    return true;
}

bool LoadCartridgeFromString(const std::string& jsonStr, Cartridge& outCart, std::string& outError) {
    try {
        json j = json::parse(jsonStr);

        Cartridge c;
        c.title = j.value("title", "UNTITLED 96");
        c.luaCode = j.value("luaCode", "");
        if (j.contains("fogColor") && j["fogColor"].size() == 3) {
            for (int i = 0; i < 3; ++i) c.fogColor[i] = j["fogColor"][i].get<float>();
        }
        c.fogStart = j.value("fogStart", 14.0f);
        c.fogEnd = j.value("fogEnd", 42.0f);
        c.jitterAmount = j.value("jitterAmount", 1.0f);
        c.steamAppId = j.value("steamAppId", 480u);

        if (j.contains("models")) {
            for (const auto& jm : j["models"]) {
                ModelDef m;
                m.name = jm.value("name", "model");
                m.useTexture = jm.value("useTexture", false);
                if (jm.contains("pixels") && jm["pixels"].size() == 16 * 16 * 4) {
                    m.pixels = jm["pixels"].get<std::vector<uint8_t>>();
                }
                if (jm.contains("primitives")) {
                    for (const auto& jp : jm["primitives"]) {
                        ModelPrimitive p;
                        p.name = jp.value("name", "part");
                        p.type = StrToPrimType(jp.value("type", "box"));
                        for (int i = 0; i < 3; ++i) {
                            if (jp.contains("pos")) p.pos[i] = jp["pos"][i].get<float>();
                            if (jp.contains("rot")) p.rot[i] = jp["rot"][i].get<float>();
                            if (jp.contains("scale")) p.scale[i] = jp["scale"][i].get<float>();
                        }
                        if (jp.contains("color") && jp["color"].size() == 4) {
                            for (int i = 0; i < 4; ++i) p.color[i] = jp["color"][i].get<uint8_t>();
                        }
                        m.primitives.push_back(p);
                    }
                }
                if (jm.contains("clips")) for (const auto& data:jm.at("clips")) {
                    MotionClip clip;
                    clip.name=data.at("name").get<std::string>();
                    clip.frames=data.value("frames",24);
                    clip.fps=data.value("fps",24);
                    clip.loop=data.value("loop",true);
                    clip.easing=data.value("easing",0);
                    if (clip.name.empty() || motion::Find(m,clip.name) || clip.frames<1 || clip.frames>3600 ||
                        clip.fps<1 || clip.fps>120 || clip.easing<0 || clip.easing>2)
                        throw std::runtime_error("Invalid animation clip on "+m.name);
                    clip.tracks.resize(m.primitives.size());
                    for (const auto& entry:data.at("keys")) {
                        PartKey k;
                        int part=entry.at("part").get<int>();
                        k.frame=entry.at("frame").get<int>();
                        if (part<0 || part>=int(clip.tracks.size()) || k.frame<0 || k.frame>clip.frames)
                            throw std::runtime_error("Invalid animation key in "+clip.name);
                        entry.at("offset").get_to(k.offset);
                        entry.at("angles").get_to(k.angles);
                        entry.at("stretch").get_to(k.stretch);
                        motion::Put(clip.tracks[part],k);
                    }
                    m.clips.push_back(std::move(clip));
                }
                c.models.push_back(std::move(m));
            }
        }

        if (j.contains("scene")) {
            for (const auto& js : j["scene"]) {
                SceneObject s;
                s.name = js.value("name", "object");
                s.modelName = js.value("model", "crate");
                s.tag = js.value("tag", "");
                for (int i = 0; i < 3; ++i) {
                    if (js.contains("pos")) s.pos[i] = js["pos"][i].get<float>();
                    if (js.contains("rot")) s.rot[i] = js["rot"][i].get<float>();
                    if (js.contains("scale")) s.scale[i] = js["scale"][i].get<float>();
                }
                s.solid = js.value("solid", true);
                c.scene.push_back(std::move(s));
            }
        }

        if (j.contains("audio")) {
            for (const auto& ja : j["audio"]) {
                AudioClip a;
                a.name = ja.value("name", "sound");
                a.sampleRate = ja.value("sampleRate", 11025);
                a.bits = ja.value("bits", 8);
                a.autoPlayLoop = ja.value("autoPlayLoop", false);
                if (ja.contains("pcm") && ja["pcm"].is_string()) {
                    a.pcm = Base64Decode(ja["pcm"].get<std::string>());
                }
                c.audio.push_back(std::move(a));
            }
        }

        outCart = std::move(c);
        return true;
    } catch (const std::exception& e) {
        outError = e.what();
        return false;
    }
}

bool LoadCartridge(const std::string& path, Cartridge& outCart, std::string& outError) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) {
        outError = "Could not open file: " + path;
        return false;
    }
    std::ostringstream oss;
    oss << f.rdbuf();
    return LoadCartridgeFromString(oss.str(), outCart, outError);
}

static void BotAnimations(ModelDef& bot) {
    for (const char* name:{"idle","walk","jump","attack"}) {
        MotionClip c;
        c.name=name;
        c.frames=c.name=="idle" ? 48 : c.name=="attack" ? 12 : 24;
        c.loop=c.name=="idle" || c.name=="walk";
        c.easing=1;
        c.tracks.resize(bot.primitives.size());
        for (int pose=0;pose<=4;++pose) {
            float wave=pose==1 ? 1.f : pose==3 ? -1.f : 0.f;
            for (int i=0;i<int(c.tracks.size());++i) {
                PartKey k;
                k.frame=pose*c.frames/4;
                bool foot=i>=4;
                if (c.name=="idle") {
                    if (!foot) k.offset[1]=.035f*wave;
                    if (i==3) k.angles[2]=12*wave;
                } else if (c.name=="walk") {
                    if (foot) {
                        float stride=(i==4 ? 1.f : -1.f)*wave;
                        k.offset[2]=stride*.24f;
                        k.offset[1]=std::max(0.f,stride)*.12f;
                        k.angles[0]=-stride*22;
                    } else {
                        k.offset[1]=fabsf(wave)*.07f;
                        k.offset[0]=wave*.045f;
                        k.angles[2]=-wave*4;
                    }
                } else if (c.name=="jump") {
                    float tuck=pose==2 ? 1.f : fabsf(wave)*.5f;
                    k.offset[1]=tuck*(foot?.18f:-.045f);
                    if (foot) k.angles[0]=tuck*32;
                    if (i==0) k.stretch[1]-=tuck*.18f;
                } else {
                    float hit=pose==1 ? -.2f : pose==2 ? 1.f : pose==3 ? .4f : 0.f;
                    if (!foot) k.offset[2]=hit*(i==2?.35f:.15f);
                    if (i==2) k.stretch[2]+=hit*2;
                    if (i==3) k.angles[0]=hit*45;
                }
                c.tracks[i].push_back(k);
            }
        }
        bot.clips.push_back(std::move(c));
    }
}

Cartridge CreateDefaultCartridge() {
    Cartridge c;
    c.title = "CYBER CRATES 96";
    c.fogColor[0] = 0.07f;
    c.fogColor[1] = 0.06f;
    c.fogColor[2] = 0.14f;
    c.fogStart = 12.0f;
    c.fogEnd = 36.0f;
    c.jitterAmount = 1.0f;

    // 1. Player Bot model
    {
        ModelDef m;
        m.name = "bot";
        m.primitives.push_back({"body", PrimitiveType::Box, {0, 0.55f, 0}, {0, 0, 0}, {0.7f, 0.8f, 0.5f}, {60, 180, 255, 255}});
        m.primitives.push_back({"head", PrimitiveType::Box, {0, 1.25f, 0}, {0, 0, 0}, {0.5f, 0.45f, 0.5f}, {230, 240, 255, 255}});
        m.primitives.push_back({"visor", PrimitiveType::Box, {0, 1.28f, 0.22f}, {0, 0, 0}, {0.38f, 0.15f, 0.12f}, {255, 70, 120, 255}});
        m.primitives.push_back({"antenna", PrimitiveType::Pyramid, {0, 1.65f, 0}, {0, 0, 0}, {0.16f, 0.35f, 0.16f}, {255, 210, 50, 255}});
        m.primitives[0].pos[1]=.62f;
        m.primitives[0].scale[1]=.66f;
        for (int sign:{-1,1})
            m.primitives.push_back({sign<0 ? "left foot" : "right foot",PrimitiveType::Box,
                {.19f*sign,.22f,.04f},{0,0,0},{.27f,.14f,.44f},{35,100,180,255}});
        BotAnimations(m);
        c.models.push_back(m);
    }

    // 2. Crate model
    {
        ModelDef m;
        m.name = "crate";
        m.primitives.push_back({"core", PrimitiveType::Box, {0, 0.5f, 0}, {0, 0, 0}, {1.0f, 1.0f, 1.0f}, {180, 120, 60, 255}});
        m.primitives.push_back({"band", PrimitiveType::Box, {0, 0.5f, 0}, {0, 0, 0}, {1.04f, 0.2f, 1.04f}, {90, 60, 35, 255}});
        c.models.push_back(m);
    }

    // 3. Pillar model
    {
        ModelDef m;
        m.name = "pillar";
        m.primitives.push_back({"shaft", PrimitiveType::Cylinder, {0, 1.5f, 0}, {0, 0, 0}, {0.8f, 3.0f, 0.8f}, {130, 135, 160, 255}});
        m.primitives.push_back({"cap", PrimitiveType::Box, {0, 3.1f, 0}, {0, 0, 0}, {1.1f, 0.25f, 1.1f}, {170, 175, 200, 255}});
        c.models.push_back(m);
    }

    // 4. Gem model
    {
        ModelDef m;
        m.name = "gem";
        m.primitives.push_back({"top", PrimitiveType::Pyramid, {0, 0.5f, 0}, {0, 0, 0}, {0.55f, 0.55f, 0.55f}, {70, 255, 210, 255}});
        m.primitives.push_back({"bottom", PrimitiveType::Pyramid, {0, 0.0f, 0}, {180, 0, 0}, {0.55f, 0.55f, 0.55f}, {40, 200, 180, 255}});
        c.models.push_back(m);
    }

    // 5. Floor slab
    {
        ModelDef m;
        m.name = "floor";
        m.primitives.push_back({"slab", PrimitiveType::Box, {0, -0.25f, 0}, {0, 0, 0}, {22.0f, 0.5f, 22.0f}, {55, 60, 85, 255}});
        c.models.push_back(m);
    }

    // Scene layout
    c.scene.push_back({"arena_floor", "floor", "ground", {0, 0, 0}, {0, 0, 0}, {1, 1, 1}, true});
    c.scene.push_back({"crate_1", "crate", "solid", {-3, 0, -2}, {0, 15, 0}, {1.4f, 1.4f, 1.4f}, true});
    c.scene.push_back({"crate_2", "crate", "solid", {3, 0, -4}, {0, -20, 0}, {1.4f, 2.2f, 1.4f}, true});
    c.scene.push_back({"crate_3", "crate", "solid", {0, 0, 4}, {0, 0, 0}, {1.6f, 1.0f, 1.6f}, true});
    c.scene.push_back({"pillar_nw", "pillar", "solid", {-7, 0, -7}, {0, 0, 0}, {1, 1, 1}, true});
    c.scene.push_back({"pillar_ne", "pillar", "solid", {7, 0, -7}, {0, 0, 0}, {1, 1, 1}, true});
    c.scene.push_back({"pillar_sw", "pillar", "solid", {-7, 0, 7}, {0, 0, 0}, {1, 1, 1}, true});
    c.scene.push_back({"pillar_se", "pillar", "solid", {7, 0, 7}, {0, 0, 0}, {1, 1, 1}, true});

    c.scene.push_back({"gem_1", "gem", "gem", {-3, 1.7f, -2}, {0, 0, 0}, {1, 1, 1}, false});
    c.scene.push_back({"gem_2", "gem", "gem", {3, 2.5f, -4}, {0, 0, 0}, {1, 1, 1}, false});
    c.scene.push_back({"gem_3", "gem", "gem", {0, 1.3f, 4}, {0, 0, 0}, {1, 1, 1}, false});
    c.scene.push_back({"gem_4", "gem", "gem", {-6, 0.5f, 0}, {0, 0, 0}, {1, 1, 1}, false});
    c.scene.push_back({"gem_5", "gem", "gem", {6, 0.5f, 2}, {0, 0, 0}, {1, 1, 1}, false});

    c.luaCode =
R"(-- CYBER CRATES 96
-- WASD / Arrows: Move | Space: Jump | X: Attack pose | R: Restart

function init()
  player = spawn("bot", 0, 0.2, 0)
  play_animation(player, "idle")
  vy = 0
  grounded = false
  score = 0
  angle = 0
  gems = find_tag("gem")
  total_gems = #gems
  fog(0.07, 0.06, 0.14, 12, 36)
  jitter(1.0)
end

function update(dt)
  local mx, mz = 0, 0
  if key("W") or key("UP") then mz = mz - 1 end
  if key("S") or key("DOWN") then mz = mz + 1 end
  if key("A") or key("LEFT") then mx = mx - 1 end
  if key("D") or key("RIGHT") then mx = mx + 1 end

  local len = math.sqrt(mx * mx + mz * mz)
  if len > 0 then
    mx = (mx / len) * 6.5
    mz = (mz / len) * 6.5
    angle = math.deg(math.atan(mx, mz))
    rot(player, 0, angle, 0)
  end

  if key_pressed("SPACE") and grounded then
    vy = 8.5
    grounded = false
    sfx("jump")
  end

  vy = vy - 20.0 * dt
  local hit_y
  grounded, hit_y = move_and_slide(player, mx * dt, vy * dt, mz * dt)
  if grounded and vy < 0 then vy = 0 end
  if key_pressed("X") then
    play_animation(player, "attack", false, true)
  elseif current_animation(player) ~= "attack" or not animation_playing(player) then
    play_animation(player, not grounded and "jump" or len > 0 and "walk" or "idle")
  end

  local px, py, pz = get_pos(player)
  if py < -6 then
    pos(player, 0, 2, 0)
    vy = 0
    sfx("hit")
  end

  -- Spin and collect gems
  for i = #gems, 1, -1 do
    local g = gems[i]
    local gx, gy, gz = get_pos(g)
    rot(g, 0, time() * 140, 0)
    if overlap(player, g) then
      destroy(g)
      table.remove(gems, i)
      score = score + 1
      sfx("coin")
    end
  end

  if key_pressed("R") then
    reload()
  end

  cam(px, py + 5.0, pz + 8.5, px, py + 1.0, pz)
end

function draw()
  text("GEMS: " .. score .. "/" .. total_gems, 8, 8, 120, 255, 220)
  if score == total_gems then
    text("YOU WIN! PRESS R", 96, 110, 255, 230, 80)
  end
end
)";
    return c;
}

Cartridge CreateFpsTemplateCartridge() {
    Cartridge c;
    c.title = "NEON CORRIDOR 96";
    c.fogColor[0] = 0.04f;
    c.fogColor[1] = 0.03f;
    c.fogColor[2] = 0.08f;
    c.fogStart = 10.0f;
    c.fogEnd = 34.0f;
    c.jitterAmount = 1.0f;

    c.models.push_back({"floor", {{"slab", PrimitiveType::Box, {0, -0.25f, 0}, {0, 0, 0}, {28.0f, 0.5f, 28.0f}, {45, 45, 65, 255}}}});
    c.models.push_back({"wall", {{"blk", PrimitiveType::Box, {0, 1.5f, 0}, {0, 0, 0}, {2.0f, 3.0f, 2.0f}, {95, 70, 140, 255}}}});
    c.models.push_back({"drone", {
        {"core", PrimitiveType::Box, {0, 1.2f, 0}, {0, 0, 0}, {0.9f, 0.9f, 0.9f}, {255, 65, 95, 255}},
        {"eye", PrimitiveType::Box, {0, 1.25f, 0.42f}, {0, 0, 0}, {0.45f, 0.2f, 0.15f}, {255, 240, 90, 255}}
    }});
    c.models.push_back({"player_hull", {{"col", PrimitiveType::Box, {0, 0.9f, 0}, {0, 0, 0}, {0.7f, 1.8f, 0.7f}, {0, 0, 0, 0}}}});

    c.scene.push_back({"floor", "floor", "ground", {0, 0, 0}, {0, 0, 0}, {1, 1, 1}, true});
    for (int i = -12; i <= 12; i += 4) {
        c.scene.push_back({"w_n", "wall", "wall", {static_cast<float>(i), 0, -12}, {0, 0, 0}, {1, 1, 1}, true});
        c.scene.push_back({"w_s", "wall", "wall", {static_cast<float>(i), 0, 12}, {0, 0, 0}, {1, 1, 1}, true});
    }
    c.scene.push_back({"pillar_1", "wall", "wall", {-4, 0, -4}, {0, 0, 0}, {1, 1, 1}, true});
    c.scene.push_back({"pillar_2", "wall", "wall", {4, 0, -4}, {0, 0, 0}, {1, 1, 1}, true});
    c.scene.push_back({"drone_1", "drone", "enemy", {-6, 0, -7}, {0, 0, 0}, {1, 1, 1}, true});
    c.scene.push_back({"drone_2", "drone", "enemy", {0, 0, -9}, {0, 0, 0}, {1, 1, 1}, true});
    c.scene.push_back({"drone_3", "drone", "enemy", {6, 0, -7}, {0, 0, 0}, {1, 1, 1}, true});

    c.luaCode =
R"(-- NEON CORRIDOR 96 (FPS Template)
-- Click viewport / Lock Mouse | WASD: Move | Left Click: Shoot | ESC: Unlock

function init()
  px, py, pz = 0, 1.5, 8
  yaw, pitch = 0, 0
  score = 0
  best = load_val("best_score", 0)
  sparks = {}
  lock_mouse(true)
  fog(0.04, 0.03, 0.08, 10, 34)
end

function update(dt)
  if mouse_pressed("left") then lock_mouse(true) end
  local dx, dy = mouse_delta()
  yaw = yaw - dx * 0.003
  pitch = math.max(-1.1, math.min(1.1, pitch - dy * 0.003))

  local fx, fz = math.sin(yaw), -math.cos(yaw)
  local rx, rz = math.cos(yaw), math.sin(yaw)
  local mx, mz = 0, 0
  if key("W") then mx = mx + fx; mz = mz + fz end
  if key("S") then mx = mx - fx; mz = mz - fz end
  if key("D") then mx = mx + rx; mz = mz + rz end
  if key("A") then mx = mx - rx; mz = mz - rz end
  px = px + mx * 7.0 * dt
  pz = pz + mz * 7.0 * dt

  local dirx = math.sin(yaw) * math.cos(pitch)
  local diry = math.sin(pitch)
  local dirz = -math.cos(yaw) * math.cos(pitch)

  if mouse_pressed("left") or key_pressed("SPACE") then
    sfx("shoot")
    local hit, dist, hid = raycast(px, py, pz, dirx, diry, dirz, 40)
    if hit then
      local hx, hy, hz = px + dirx * dist, py + diry * dist, pz + dirz * dist
      table.insert(sparks, {x = hx, y = hy, z = hz, t = 0.25})
      for _, eid in ipairs(find_tag("enemy")) do
        if eid == hid then
          destroy(eid)
          score = score + 100
          if score > best then best = score; save_val("best_score", best) end
          sfx("hit")
        end
      end
    end
  end

  for i = #sparks, 1, -1 do
    local s = sparks[i]
    s.t = s.t - dt
    if s.t <= 0 then table.remove(sparks, i)
    else billboard(s.x, s.y, s.z, s.t * 3.0, 255, 220, 80) end
  end

  if key_pressed("R") then reload() end
  cam(px, py, pz, px + dirx, py + diry, pz + dirz)
end

function draw()
  text("SCORE: " .. score .. "  BEST: " .. best, 8, 8, 120, 255, 220)
  text("+", 157, 116, 255, 80, 120)
end
)";
    return c;
}

Cartridge CreateRacerTemplateCartridge() {
    Cartridge c;
    c.title = "VECTOR DRIFT 96";
    c.fogColor[0] = 0.12f;
    c.fogColor[1] = 0.04f;
    c.fogColor[2] = 0.16f;
    c.fogStart = 18.0f;
    c.fogEnd = 55.0f;
    c.jitterAmount = 1.0f;

    c.models.push_back({"ship", {
        {"nose", PrimitiveType::Pyramid, {0, 0.35f, -0.5f}, {-90, 0, 0}, {0.9f, 1.4f, 0.45f}, {60, 220, 255, 255}},
        {"wing", PrimitiveType::Box, {0, 0.25f, 0.2f}, {0, 0, 0}, {1.6f, 0.18f, 0.7f}, {255, 70, 160, 255}}
    }});
    c.models.push_back({"track", {{"slab", PrimitiveType::Box, {0, -0.25f, 0}, {0, 0, 0}, {60.0f, 0.5f, 60.0f}, {35, 35, 55, 255}}}});
    c.models.push_back({"gate", {
        {"l", PrimitiveType::Box, {-2.2f, 1.5f, 0}, {0, 0, 0}, {0.5f, 3.0f, 0.5f}, {255, 210, 60, 255}},
        {"r", PrimitiveType::Box, { 2.2f, 1.5f, 0}, {0, 0, 0}, {0.5f, 3.0f, 0.5f}, {255, 210, 60, 255}},
        {"top", PrimitiveType::Box, {0, 3.1f, 0}, {0, 0, 0}, {4.9f, 0.4f, 0.5f}, {255, 110, 50, 255}}
    }});

    c.scene.push_back({"track", "track", "ground", {0, 0, 0}, {0, 0, 0}, {1, 1, 1}, true});
    c.scene.push_back({"gate_1", "gate", "gate", {0, 0, -12}, {0, 0, 0}, {1, 1, 1}, false});
    c.scene.push_back({"gate_2", "gate", "gate", {14, 0, -18}, {0, -45, 0}, {1, 1, 1}, false});
    c.scene.push_back({"gate_3", "gate", "gate", {18, 0, 4}, {0, -90, 0}, {1, 1, 1}, false});
    c.scene.push_back({"gate_4", "gate", "gate", {0, 0, 14}, {0, 180, 0}, {1, 1, 1}, false});

    c.luaCode =
R"(-- VECTOR DRIFT 96 (Hover Racer Template)
-- W/S: Thrust/Brake | A/D: Steer | Space: Boost

function init()
  ship = spawn("ship", 0, 0.4, 4, "player", false)
  yaw = 0
  speed = 0
  gates = find_tag("gate")
  next_gate = 1
  laps = 0
  fog(0.12, 0.04, 0.16, 18, 55)
end

function update(dt)
  local steer = 0
  if key("A") or key("LEFT") then steer = steer + 1 end
  if key("D") or key("RIGHT") then steer = steer - 1 end
  yaw = yaw + steer * 2.2 * dt

  if key("W") or key("UP") then speed = speed + 22 * dt end
  if key("S") or key("DOWN") then speed = speed - 18 * dt end
  if key_pressed("SPACE") then speed = speed + 10; sfx("jump") end
  speed = speed * (1.0 - 1.4 * dt)

  local fx, fz = -math.sin(yaw), -math.cos(yaw)
  move(ship, fx * speed * dt, 0, fz * speed * dt)
  rot(ship, 0, math.deg(yaw), steer * 15)

  local sx, sy, sz = get_pos(ship)
  if #gates > 0 then
    local g = gates[next_gate]
    local gx, gy, gz = get_pos(g)
    billboard(gx, gy + 4.2, gz, 1.1, 80, 255, 220)
    local d = math.sqrt((sx - gx)^2 + (sz - gz)^2)
    if d < 3.2 then
      sfx("coin")
      next_gate = next_gate + 1
      if next_gate > #gates then next_gate = 1; laps = laps + 1 end
    end
  end

  cam(sx - fx * 7.5, sy + 3.2, sz - fz * 7.5, sx + fx * 4, sy + 0.8, sz + fz * 4)
end

function draw()
  text("SPD: " .. math.floor(math.abs(speed) * 10) .. "  LAPS: " .. laps, 8, 8, 80, 255, 240)
end
)";
    return c;
}
