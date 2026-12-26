#include "lua_runtime.hpp"
#include "motion.hpp"
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}
#include "nlohmann/json.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

static LuaRuntime* GetRT(lua_State* L) {
    return static_cast<LuaRuntime*>(lua_touserdata(L, lua_upvalueindex(1)));
}

static int KeyFromName(const std::string& raw) {
    std::string k = raw;
    for (char& ch : k) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    if (k == "W") return KEY_W;
    if (k == "A") return KEY_A;
    if (k == "S") return KEY_S;
    if (k == "D") return KEY_D;
    if (k == "Q") return KEY_Q;
    if (k == "E") return KEY_E;
    if (k == "R") return KEY_R;
    if (k == "F") return KEY_F;
    if (k == "Z") return KEY_Z;
    if (k == "X") return KEY_X;
    if (k == "C") return KEY_C;
    if (k == "UP") return KEY_UP;
    if (k == "DOWN") return KEY_DOWN;
    if (k == "LEFT") return KEY_LEFT;
    if (k == "RIGHT") return KEY_RIGHT;
    if (k == "SPACE") return KEY_SPACE;
    if (k == "SHIFT") return KEY_LEFT_SHIFT;
    if (k == "CTRL") return KEY_LEFT_CONTROL;
    if (k == "ENTER") return KEY_ENTER;
    if (k.size() == 1 && k[0] >= 'A' && k[0] <= 'Z') return KEY_A + (k[0] - 'A');
    if (k.size() == 1 && k[0] >= '0' && k[0] <= '9') return KEY_ZERO + (k[0] - '0');
    return 0;
}

static bool AABBOverlap(const AABB& a, const AABB& b) {
    return (a.min.x < b.max.x && a.max.x > b.min.x) &&
           (a.min.y < b.max.y && a.max.y > b.min.y) &&
           (a.min.z < b.max.z && a.max.z > b.min.z);
}

// --- Lua API bindings ---
static int l_print(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    int n = lua_gettop(L);
    std::ostringstream oss;
    for (int i = 1; i <= n; ++i) {
        if (i > 1) oss << "\t";
        const char* s = luaL_tolstring(L, i, nullptr);
        if (s) oss << s;
        lua_pop(L, 1);
    }
    rt->Log(oss.str());
    return 0;
}

static int l_spawn(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    const char* model = luaL_checkstring(L, 1);
    float x = static_cast<float>(luaL_optnumber(L, 2, 0.0));
    float y = static_cast<float>(luaL_optnumber(L, 3, 0.0));
    float z = static_cast<float>(luaL_optnumber(L, 4, 0.0));
    const char* tag = luaL_optstring(L, 5, "");
    bool solid = lua_gettop(L) >= 6 ? (lua_toboolean(L, 6) != 0) : true;
    int id = rt->SpawnEntity(model, x, y, z, tag, solid);
    lua_pushinteger(L, id);
    return 1;
}

static int l_destroy(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    int id = static_cast<int>(luaL_checkinteger(L, 1));
    if (auto* e = rt->FindEntity(id)) e->alive = false;
    return 0;
}

static int l_find_tag(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    const char* tag = luaL_checkstring(L, 1);
    lua_newtable(L);
    int idx = 1;
    for (const auto& e : rt->GetEntities()) {
        if (e.alive && e.tag == tag) {
            lua_pushinteger(L, e.id);
            lua_rawseti(L, -2, idx++);
        }
    }
    return 1;
}

static int l_pos(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    int id = static_cast<int>(luaL_checkinteger(L, 1));
    float x = static_cast<float>(luaL_checknumber(L, 2));
    float y = static_cast<float>(luaL_checknumber(L, 3));
    float z = static_cast<float>(luaL_checknumber(L, 4));
    if (auto* e = rt->FindEntity(id)) e->pos = {x, y, z};
    return 0;
}

static int l_get_pos(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    int id = static_cast<int>(luaL_checkinteger(L, 1));
    if (auto* e = rt->FindEntity(id)) {
        lua_pushnumber(L, e->pos.x);
        lua_pushnumber(L, e->pos.y);
        lua_pushnumber(L, e->pos.z);
        return 3;
    }
    lua_pushnumber(L, 0); lua_pushnumber(L, 0); lua_pushnumber(L, 0);
    return 3;
}

static int l_rot(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    int id = static_cast<int>(luaL_checkinteger(L, 1));
    float rx = static_cast<float>(luaL_checknumber(L, 2));
    float ry = static_cast<float>(luaL_checknumber(L, 3));
    float rz = static_cast<float>(luaL_checknumber(L, 4));
    if (auto* e = rt->FindEntity(id)) e->rot = {rx, ry, rz};
    return 0;
}

static int l_get_rot(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    int id = static_cast<int>(luaL_checkinteger(L, 1));
    if (auto* e = rt->FindEntity(id)) {
        lua_pushnumber(L, e->rot.x);
        lua_pushnumber(L, e->rot.y);
        lua_pushnumber(L, e->rot.z);
        return 3;
    }
    lua_pushnumber(L, 0); lua_pushnumber(L, 0); lua_pushnumber(L, 0);
    return 3;
}

static int l_scale(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    int id = static_cast<int>(luaL_checkinteger(L, 1));
    float sx = static_cast<float>(luaL_checknumber(L, 2));
    float sy = static_cast<float>(luaL_checknumber(L, 3));
    float sz = static_cast<float>(luaL_checknumber(L, 4));
    if (auto* e = rt->FindEntity(id)) e->scale = {sx, sy, sz};
    return 0;
}

static int l_move(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    int id = static_cast<int>(luaL_checkinteger(L, 1));
    float dx = static_cast<float>(luaL_checknumber(L, 2));
    float dy = static_cast<float>(luaL_checknumber(L, 3));
    float dz = static_cast<float>(luaL_checknumber(L, 4));
    if (auto* e = rt->FindEntity(id)) {
        e->pos.x += dx; e->pos.y += dy; e->pos.z += dz;
    }
    return 0;
}

static int l_solid(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    int id = static_cast<int>(luaL_checkinteger(L, 1));
    bool s = lua_toboolean(L, 2) != 0;
    if (auto* e = rt->FindEntity(id)) e->solid = s;
    return 0;
}

static int l_overlap(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    int idA = static_cast<int>(luaL_checkinteger(L, 1));
    int idB = static_cast<int>(luaL_checkinteger(L, 2));
    auto* a = rt->FindEntity(idA);
    auto* b = rt->FindEntity(idB);
    if (!a || !b) {
        lua_pushboolean(L, 0);
        return 1;
    }
    bool hit = AABBOverlap(rt->GetEntityWorldAABB(*a), rt->GetEntityWorldAABB(*b));
    lua_pushboolean(L, hit ? 1 : 0);
    return 1;
}

static int l_move_and_slide(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    int id = static_cast<int>(luaL_checkinteger(L, 1));
    float dx = static_cast<float>(luaL_checknumber(L, 2));
    float dy = static_cast<float>(luaL_checknumber(L, 3));
    float dz = static_cast<float>(luaL_checknumber(L, 4));

    auto* e = rt->FindEntity(id);
    if (!e) {
        lua_pushboolean(L, 0);
        lua_pushboolean(L, 0);
        return 2;
    }

    auto resolveAxis = [&](int axis, float delta) -> bool {
        if (std::fabs(delta) < 1e-6f) return false;
        if (axis == 0) e->pos.x += delta;
        if (axis == 1) e->pos.y += delta;
        if (axis == 2) e->pos.z += delta;

        bool collided = false;
        for (const auto& other : rt->GetEntities()) {
            if (!other.alive || !other.solid || other.id == e->id) continue;
            AABB a = rt->GetEntityWorldAABB(*e);
            AABB b = rt->GetEntityWorldAABB(other);
            if (AABBOverlap(a, b)) {
                collided = true;
                if (axis == 0) {
                    if (delta > 0) e->pos.x -= (a.max.x - b.min.x);
                    else e->pos.x += (b.max.x - a.min.x);
                } else if (axis == 1) {
                    if (delta > 0) e->pos.y -= (a.max.y - b.min.y);
                    else e->pos.y += (b.max.y - a.min.y);
                } else {
                    if (delta > 0) e->pos.z -= (a.max.z - b.min.z);
                    else e->pos.z += (b.max.z - a.min.z);
                }
            }
        }
        return collided;
    };

    resolveAxis(0, dx);
    bool hitY = resolveAxis(1, dy);
    resolveAxis(2, dz);

    bool grounded = hitY && (dy <= 0.0f);
    lua_pushboolean(L, grounded ? 1 : 0);
    lua_pushboolean(L, hitY ? 1 : 0);
    return 2;
}

static int l_raycast(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    Vector3 orig{
        static_cast<float>(luaL_checknumber(L, 1)),
        static_cast<float>(luaL_checknumber(L, 2)),
        static_cast<float>(luaL_checknumber(L, 3))
    };
    Vector3 dir{
        static_cast<float>(luaL_checknumber(L, 4)),
        static_cast<float>(luaL_checknumber(L, 5)),
        static_cast<float>(luaL_checknumber(L, 6))
    };
    float maxDist = static_cast<float>(luaL_optnumber(L, 7, 100.0));
    float len = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (len < 1e-6f) {
        lua_pushboolean(L, 0);
        return 1;
    }
    dir.x /= len; dir.y /= len; dir.z /= len;

    Ray ray{orig, dir};
    float bestDist = maxDist;
    int bestId = 0;
    for (const auto& e : rt->GetEntities()) {
        if (!e.alive || !e.solid) continue;
        AABB box = rt->GetEntityWorldAABB(e);
        RayCollision col = GetRayCollisionBox(ray, BoundingBox{box.min, box.max});
        if (col.hit && col.distance >= 0.0f && col.distance < bestDist) {
            bestDist = col.distance;
            bestId = e.id;
        }
    }
    if (bestId != 0) {
        lua_pushboolean(L, 1);
        lua_pushnumber(L, bestDist);
        lua_pushinteger(L, bestId);
        return 3;
    }
    lua_pushboolean(L, 0);
    return 1;
}

static int l_cam(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    rt->camera.position = {
        static_cast<float>(luaL_checknumber(L, 1)),
        static_cast<float>(luaL_checknumber(L, 2)),
        static_cast<float>(luaL_checknumber(L, 3))
    };
    rt->camera.target = {
        static_cast<float>(luaL_checknumber(L, 4)),
        static_cast<float>(luaL_checknumber(L, 5)),
        static_cast<float>(luaL_checknumber(L, 6))
    };
    return 0;
}

static int l_fog(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    rt->fogColor[0] = static_cast<float>(luaL_checknumber(L, 1));
    rt->fogColor[1] = static_cast<float>(luaL_checknumber(L, 2));
    rt->fogColor[2] = static_cast<float>(luaL_checknumber(L, 3));
    rt->fogStart = static_cast<float>(luaL_optnumber(L, 4, 12.0));
    rt->fogEnd = static_cast<float>(luaL_optnumber(L, 5, 36.0));
    return 0;
}

static int l_jitter(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    rt->jitterAmount = static_cast<float>(luaL_checknumber(L, 1));
    return 0;
}

static int l_key(lua_State* L) {
    int k = KeyFromName(luaL_checkstring(L, 1));
    lua_pushboolean(L, (k != 0 && IsKeyDown(k)) ? 1 : 0);
    return 1;
}

static int l_key_pressed(lua_State* L) {
    int k = KeyFromName(luaL_checkstring(L, 1));
    lua_pushboolean(L, (k != 0 && IsKeyPressed(k)) ? 1 : 0);
    return 1;
}

static int l_sfx(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    const char* preset = luaL_checkstring(L, 1);
    float freq = static_cast<float>(luaL_optnumber(L, 2, 0.0));
    float dur = static_cast<float>(luaL_optnumber(L, 3, 0.0));
    if (rt->GetSFX()) rt->GetSFX()->PlayPreset(preset, freq, dur);
    return 0;
}

static int l_text(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    const char* str = luaL_checkstring(L, 1);
    int x = static_cast<int>(luaL_checkinteger(L, 2));
    int y = static_cast<int>(luaL_checkinteger(L, 3));
    unsigned char r = static_cast<unsigned char>(luaL_optinteger(L, 4, 255));
    unsigned char g = static_cast<unsigned char>(luaL_optinteger(L, 5, 255));
    unsigned char b = static_cast<unsigned char>(luaL_optinteger(L, 6, 255));
    rt->hudTexts.push_back({str, x, y, Color{r, g, b, 255}});
    return 0;
}

static int l_time(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    lua_pushnumber(L, rt->GetElapsed());
    return 1;
}

static int l_reload(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    rt->RequestReload();
    return 0;
}

static int l_steam_ready(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    lua_pushboolean(L, (rt->GetSteam() && rt->GetSteam()->IsReady()) ? 1 : 0);
    return 1;
}

static int l_steam_name(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    std::string name = rt->GetSteam() ? rt->GetSteam()->GetPersonaName() : "Player";
    lua_pushstring(L, name.c_str());
    return 1;
}

static int l_steam_unlock(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    const char* ach = luaL_checkstring(L, 1);
    bool ok = rt->GetSteam() ? rt->GetSteam()->UnlockAchievement(ach) : false;
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

static int l_steam_stat(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    const char* stat = luaL_checkstring(L, 1);
    int val = static_cast<int>(luaL_checkinteger(L, 2));
    bool ok = rt->GetSteam() ? rt->GetSteam()->SetStatInt(stat, val) : false;
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

static int MouseBtnFromArg(lua_State* L, int idx) {
    if (lua_isnumber(L, idx)) return static_cast<int>(lua_tointeger(L, idx));
    std::string b = luaL_optstring(L, idx, "left");
    for (char& ch : b) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (b == "right" || b == "r") return MOUSE_BUTTON_RIGHT;
    if (b == "middle" || b == "m") return MOUSE_BUTTON_MIDDLE;
    return MOUSE_BUTTON_LEFT;
}

static int l_lock_mouse(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    bool locked = lua_toboolean(L, 1) != 0;
    rt->SetMouseLocked(locked);
    return 0;
}

static int l_mouse_delta(lua_State* L) {
    Vector2 d = GetMouseDelta();
    lua_pushnumber(L, d.x);
    lua_pushnumber(L, d.y);
    return 2;
}

static int l_mouse_down(lua_State* L) {
    int btn = MouseBtnFromArg(L, 1);
    lua_pushboolean(L, IsMouseButtonDown(btn) ? 1 : 0);
    return 1;
}

static int l_mouse_pressed(lua_State* L) {
    int btn = MouseBtnFromArg(L, 1);
    lua_pushboolean(L, IsMouseButtonPressed(btn) ? 1 : 0);
    return 1;
}

static int l_gamepad_axis(lua_State* L) {
    if (!IsGamepadAvailable(0)) {
        lua_pushnumber(L, 0.0);
        return 1;
    }
    std::string a = luaL_checkstring(L, 1);
    for (char& ch : a) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    int axis = GAMEPAD_AXIS_LEFT_X;
    if (a == "ly") axis = GAMEPAD_AXIS_LEFT_Y;
    else if (a == "rx") axis = GAMEPAD_AXIS_RIGHT_X;
    else if (a == "ry") axis = GAMEPAD_AXIS_RIGHT_Y;
    else if (a == "lt") axis = GAMEPAD_AXIS_LEFT_TRIGGER;
    else if (a == "rt") axis = GAMEPAD_AXIS_RIGHT_TRIGGER;
    float v = GetGamepadAxisMovement(0, axis);
    if (std::fabs(v) < 0.15f) v = 0.0f;
    lua_pushnumber(L, v);
    return 1;
}

static int l_gamepad_btn(lua_State* L) {
    if (!IsGamepadAvailable(0)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    std::string b = luaL_checkstring(L, 1);
    for (char& ch : b) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    int btn = GAMEPAD_BUTTON_RIGHT_FACE_DOWN;
    if (b == "b") btn = GAMEPAD_BUTTON_RIGHT_FACE_RIGHT;
    else if (b == "x") btn = GAMEPAD_BUTTON_RIGHT_FACE_LEFT;
    else if (b == "y") btn = GAMEPAD_BUTTON_RIGHT_FACE_UP;
    else if (b == "start") btn = GAMEPAD_BUTTON_MIDDLE_RIGHT;
    else if (b == "lb") btn = GAMEPAD_BUTTON_LEFT_TRIGGER_1;
    else if (b == "rb") btn = GAMEPAD_BUTTON_RIGHT_TRIGGER_1;
    else if (b == "up") btn = GAMEPAD_BUTTON_LEFT_FACE_UP;
    else if (b == "down") btn = GAMEPAD_BUTTON_LEFT_FACE_DOWN;
    else if (b == "left") btn = GAMEPAD_BUTTON_LEFT_FACE_LEFT;
    else if (b == "right") btn = GAMEPAD_BUTTON_LEFT_FACE_RIGHT;
    lua_pushboolean(L, IsGamepadButtonDown(0, btn) ? 1 : 0);
    return 1;
}

static int l_billboard(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    float x = static_cast<float>(luaL_checknumber(L, 1));
    float y = static_cast<float>(luaL_checknumber(L, 2));
    float z = static_cast<float>(luaL_checknumber(L, 3));
    float size = static_cast<float>(luaL_optnumber(L, 4, 1.0));
    unsigned char r = static_cast<unsigned char>(luaL_optinteger(L, 5, 255));
    unsigned char g = static_cast<unsigned char>(luaL_optinteger(L, 6, 255));
    unsigned char b = static_cast<unsigned char>(luaL_optinteger(L, 7, 255));
    rt->billboards.push_back({"", {x, y, z}, size, Color{r, g, b, 255}});
    return 0;
}

static int l_billboard_tex(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    const char* model = luaL_checkstring(L, 1);
    float x = static_cast<float>(luaL_checknumber(L, 2));
    float y = static_cast<float>(luaL_checknumber(L, 3));
    float z = static_cast<float>(luaL_checknumber(L, 4));
    float size = static_cast<float>(luaL_optnumber(L, 5, 1.0));
    rt->billboards.push_back({model, {x, y, z}, size, WHITE});
    return 0;
}

static int l_save_val(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    const char* key = luaL_checkstring(L, 1);
    nlohmann::json j = nlohmann::json::object();
    {
        std::ifstream in(rt->GetSavePath());
        if (in.is_open()) {
            try { in >> j; } catch (...) { j = nlohmann::json::object(); }
        }
    }
    if (lua_isboolean(L, 2)) j[key] = (lua_toboolean(L, 2) != 0);
    else if (lua_isinteger(L, 2)) j[key] = static_cast<long long>(lua_tointeger(L, 2));
    else if (lua_isnumber(L, 2)) j[key] = lua_tonumber(L, 2);
    else j[key] = luaL_optstring(L, 2, "");

    std::filesystem::path p(rt->GetSavePath());
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
    std::ofstream out(rt->GetSavePath());
    if (out.is_open()) out << j.dump(2);
    return 0;
}

static int l_load_val(lua_State* L) {
    LuaRuntime* rt = GetRT(L);
    const char* key = luaL_checkstring(L, 1);
    std::ifstream in(rt->GetSavePath());
    if (in.is_open()) {
        try {
            nlohmann::json j;
            in >> j;
            if (j.contains(key)) {
                const auto& v = j[key];
                if (v.is_boolean()) { lua_pushboolean(L, v.get<bool>() ? 1 : 0); return 1; }
                if (v.is_number_integer()) { lua_pushinteger(L, v.get<long long>()); return 1; }
                if (v.is_number()) { lua_pushnumber(L, v.get<double>()); return 1; }
                if (v.is_string()) { lua_pushstring(L, v.get<std::string>().c_str()); return 1; }
            }
        } catch (...) {}
    }
    if (lua_gettop(L) >= 2) {
        lua_pushvalue(L, 2);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

const MotionClip* LuaRuntime::Clip(const RuntimeEntity& e,const std::string& name) const {
    auto m=modelLookup_.find(e.modelName);
    return m==modelLookup_.end() ? nullptr : motion::Find(*m->second,name);
}

static RuntimeEntity* AnimatedEntity(lua_State* L) {
    return GetRT(L)->FindEntity(int(luaL_checkinteger(L,1)));
}

static int PlayAnimation(lua_State* L) {
    auto* e=AnimatedEntity(L);
    const char* name=luaL_checkstring(L,2);
    auto* clip=e ? GetRT(L)->Clip(*e,name) : nullptr;
    if (clip) {
        if (e->animation!=name || lua_toboolean(L,4)) {
            e->animation=name;
            e->frame=0;
            e->playing=true;
        }
        e->looping=lua_isnoneornil(L,3) ? clip->loop : lua_toboolean(L,3);
    }
    lua_pushboolean(L,clip!=nullptr);
    return 1;
}
static int StopAnimation(lua_State* L) {
    if (auto* e=AnimatedEntity(L)) { e->animation.clear(); e->frame=0; e->playing=false; }
    return 0;
}
static int AnimationSpeed(lua_State* L) {
    auto* e=AnimatedEntity(L);
    float speed=float(luaL_checknumber(L,2));
    if (e && std::isfinite(speed)) e->speed=std::clamp(speed,0.f,16.f);
    return 0;
}
static int CurrentAnimation(lua_State* L) {
    auto* e=AnimatedEntity(L);
    if (e && !e->animation.empty()) lua_pushstring(L,e->animation.c_str());
    else lua_pushnil(L);
    return 1;
}
static int AnimationPlaying(lua_State* L) {
    auto* e=AnimatedEntity(L);
    lua_pushboolean(L,e && e->playing && e->speed>0);
    return 1;
}

// --- LuaRuntime class ---
LuaRuntime::~LuaRuntime() {
    Stop();
}

void LuaRuntime::Log(const std::string& msg) {
    logs_.push_back(msg);
    if (logs_.size() > 200) logs_.erase(logs_.begin());
}

void LuaRuntime::RegisterAPI() {
    auto bind = [&](const char* name, lua_CFunction fn) {
        lua_pushlightuserdata(L_, this);
        lua_pushcclosure(L_, fn, 1);
        lua_setglobal(L_, name);
    };
    bind("print", l_print);
    bind("spawn", l_spawn);
    bind("play_animation", PlayAnimation);
    bind("stop_animation", StopAnimation);
    bind("set_animation_speed", AnimationSpeed);
    bind("animation_playing", AnimationPlaying);
    bind("current_animation", CurrentAnimation);
    bind("destroy", l_destroy);
    bind("find_tag", l_find_tag);
    bind("pos", l_pos);
    bind("get_pos", l_get_pos);
    bind("rot", l_rot);
    bind("get_rot", l_get_rot);
    bind("scale", l_scale);
    bind("move", l_move);
    bind("solid", l_solid);
    bind("overlap", l_overlap);
    bind("move_and_slide", l_move_and_slide);
    bind("raycast", l_raycast);
    bind("cam", l_cam);
    bind("fog", l_fog);
    bind("jitter", l_jitter);
    bind("key", l_key);
    bind("key_pressed", l_key_pressed);
    bind("sfx", l_sfx);
    bind("text", l_text);
    bind("time", l_time);
    bind("reload", l_reload);
    bind("steam_ready", l_steam_ready);
    bind("steam_name", l_steam_name);
    bind("steam_unlock", l_steam_unlock);
    bind("steam_stat", l_steam_stat);
    bind("lock_mouse", l_lock_mouse);
    bind("mouse_delta", l_mouse_delta);
    bind("mouse_down", l_mouse_down);
    bind("mouse_pressed", l_mouse_pressed);
    bind("gamepad_axis", l_gamepad_axis);
    bind("gamepad_btn", l_gamepad_btn);
    bind("billboard", l_billboard);
    bind("billboard_tex", l_billboard_tex);
    bind("save_val", l_save_val);
    bind("load_val", l_load_val);
}

bool LuaRuntime::CallGlobalFunc(const char* name, int nargs) {
    if (!L_) return false;
    lua_getglobal(L_, name);
    if (!lua_isfunction(L_, -1)) {
        lua_pop(L_, 1 + nargs);
        return true; // optional callback
    }
    if (nargs > 0) {
        lua_insert(L_, -(nargs + 1));
    }
    if (lua_pcall(L_, nargs, 0, 0) != LUA_OK) {
        const char* err = lua_tostring(L_, -1);
        Log(std::string("[Lua Error] ") + (err ? err : "unknown"));
        lua_pop(L_, 1);
        return false;
    }
    return true;
}

bool LuaRuntime::Start(const Cartridge& cart, RetroSFX* sfx, SteamBridge* steam) {
    Stop();
    cart_ = &cart;
    sfx_ = sfx;
    steam_ = steam;
    if (sfx_) sfx_->LoadCustomClips(cart.audio);
    elapsed_ = 0.0f;
    nextId_ = 1;
    reloadRequested_ = false;
    entities_.clear();
    modelLookup_.clear();
    localAABBs_.clear();
    hudTexts.clear();
    billboards.clear();
    std::string slug;
    for (char ch : cart.title) {
        if (std::isalnum(static_cast<unsigned char>(ch))) slug += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        else if (ch == ' ' || ch == '_' || ch == '-') slug += '_';
    }
    if (slug.empty()) slug = "game";
    saveFilePath_ = "saves/" + slug + ".sav";

    for (const auto& m : cart.models) {
        modelLookup_[m.name] = &m;
        localAABBs_[m.name] = PS1Renderer::ComputeModelLocalAABB(m);
    }

    for (const auto& s : cart.scene) {
        RuntimeEntity e;
        e.id = nextId_++;
        e.modelName = s.modelName;
        e.tag = s.tag;
        e.pos = {s.pos[0], s.pos[1], s.pos[2]};
        e.rot = {s.rot[0], s.rot[1], s.rot[2]};
        e.scale = {s.scale[0], s.scale[1], s.scale[2]};
        e.solid = s.solid;
        e.alive = true;
        entities_.push_back(e);
    }

    camera.position = {0, 6, 10};
    camera.target = {0, 1, 0};
    camera.up = {0, 1, 0};
    camera.fovy = 55.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    fogColor[0] = cart.fogColor[0];
    fogColor[1] = cart.fogColor[1];
    fogColor[2] = cart.fogColor[2];
    fogStart = cart.fogStart;
    fogEnd = cart.fogEnd;
    jitterAmount = cart.jitterAmount;

    L_ = luaL_newstate();
    luaL_openlibs(L_);
    RegisterAPI();

    if (luaL_dostring(L_, cart.luaCode.c_str()) != LUA_OK) {
        const char* err = lua_tostring(L_, -1);
        Log(std::string("[Compile Error] ") + (err ? err : "unknown"));
        lua_pop(L_, 1);
        Stop();
        return false;
    }

    running_ = true;
    Log("[Engine] Started: " + cart.title);
    if (!CallGlobalFunc("init", 0)) {
        Stop();
        return false;
    }
    return true;
}

void LuaRuntime::SetMouseLocked(bool locked) {
    // Both raylib capture calls recenter the pointer, even on a no-op.
    if (locked == mouseLocked) return;
    mouseLocked = locked;
    if (locked) {
        cursorBeforeLock_ = GetMousePosition();
        DisableCursor();
    } else {
        EnableCursor();
        SetMousePosition(std::clamp(int(cursorBeforeLock_.x), 0, std::max(0, GetScreenWidth()-1)),
                         std::clamp(int(cursorBeforeLock_.y), 0, std::max(0, GetScreenHeight()-1)));
    }
}

void LuaRuntime::TogglePause() {
    if (!running_) return;
    paused_ = !paused_;
    Log(paused_ ? "[Engine] Paused" : "[Engine] Resumed");
}

void LuaRuntime::Stop() {
    if (L_) {
        lua_close(L_);
        L_ = nullptr;
    }
    SetMouseLocked(false);
    if (sfx_) sfx_->StopAll();
    running_ = false;
    hudTexts.clear();
    billboards.clear();
}

void LuaRuntime::Update(float dt) {
    if (!running_ || !L_) return;
    if (paused_) return;
    if (mouseLocked && IsKeyPressed(KEY_ESCAPE)) {
        SetMouseLocked(false);
    }
    if (sfx_) sfx_->UpdateLoops();
    elapsed_ += dt;
    for (auto& e:entities_) if (e.alive && e.playing && e.speed>0) {
        auto* clip=Clip(e,e.animation);
        e.playing=clip && motion::Advance(e.frame,dt,e.speed,*clip,e.looping);
    }
    hudTexts.clear();
    billboards.clear();
    lua_pushnumber(L_, dt);
    if (!CallGlobalFunc("update", 1)) {
        Stop();
        return;
    }
    CallGlobalFunc("draw", 0);

    // Purge destroyed entities
    entities_.erase(
        std::remove_if(entities_.begin(), entities_.end(), [](const RuntimeEntity& e) { return !e.alive; }),
        entities_.end()
    );
}

void LuaRuntime::Render(PS1Renderer& renderer) {
    renderer.BeginFrame(fogColor, fogStart, fogEnd, jitterAmount);
    BeginMode3D(camera);
    for (const auto& e : entities_) {
        if (!e.alive) continue;
        auto it = modelLookup_.find(e.modelName);
        if (it != modelLookup_.end()) {
            renderer.DrawModelDef(*it->second, e.pos, e.rot, e.scale,
                e.animation.empty() ? nullptr : Clip(e,e.animation),e.frame);
        }
    }
    for (const auto& b : billboards) {
        const ModelDef* m = nullptr;
        if (!b.modelName.empty()) {
            auto it = modelLookup_.find(b.modelName);
            if (it != modelLookup_.end()) m = it->second;
        }
        renderer.DrawBillboard(camera, m, b.pos, b.size, b.tint);
    }
    EndMode3D();

    for (const auto& h : hudTexts) {
        DrawText(h.text.c_str(), h.x, h.y, 10, h.color);
    }
    renderer.EndFrame();
}

int LuaRuntime::SpawnEntity(const std::string& model, float x, float y, float z, const std::string& tag, bool solid) {
    RuntimeEntity e;
    e.id = nextId_++;
    e.modelName = model;
    e.tag = tag;
    e.pos = {x, y, z};
    e.scale = {1, 1, 1};
    e.solid = solid;
    e.alive = true;
    entities_.push_back(e);
    return e.id;
}

RuntimeEntity* LuaRuntime::FindEntity(int id) {
    for (auto& e : entities_) {
        if (e.alive && e.id == id) return &e;
    }
    return nullptr;
}

AABB LuaRuntime::GetEntityWorldAABB(const RuntimeEntity& e) const {
    AABB local{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
    auto it = localAABBs_.find(e.modelName);
    if (it != localAABBs_.end()) local = it->second;

    // Scale + translate (axis-aligned approximation for fast retro collision)
    Vector3 sMin{local.min.x * e.scale.x, local.min.y * e.scale.y, local.min.z * e.scale.z};
    Vector3 sMax{local.max.x * e.scale.x, local.max.y * e.scale.y, local.max.z * e.scale.z};
    Vector3 mn{
        std::min(sMin.x, sMax.x) + e.pos.x,
        std::min(sMin.y, sMax.y) + e.pos.y,
        std::min(sMin.z, sMax.z) + e.pos.z
    };
    Vector3 mx{
        std::max(sMin.x, sMax.x) + e.pos.x,
        std::max(sMin.y, sMax.y) + e.pos.y,
        std::max(sMin.z, sMax.z) + e.pos.z
    };
    return {mn, mx};
}
