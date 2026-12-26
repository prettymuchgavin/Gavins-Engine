#pragma once

#include "ps1_renderer.hpp"
#include "imgui.h"
#include "rlImGui.h"
#include <cctype>
#include <cstring>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace studio {
namespace fs = std::filesystem;

inline Cartridge Blank() {
    Cartridge cart;
    cart.models.push_back({"box", {{"cube", PrimitiveType::Box, {0,0.5f,0}, {0,0,0}, {1,1,1}, {200,140,80,255}}}});
    cart.scene.push_back({"obj_1", "box", "", {0,0,0}, {0,0,0}, {1,1,1}, true});
    cart.luaCode = "function init()\n  cam(0, 3, 6, 0, 0.5, 0)\nend\n\nfunction update(dt)\nend\n\nfunction draw()\n  text(\"HELLO 90S!\", 8, 8, 255, 255, 100)\nend\n";
    return cart;
}

struct Starter {
    const char* name;
    const char* subtitle;
    Cartridge (*create)();
    Vector3 eye, target;
    Texture2D preview{};
};

// Draw the actual starter geometry once. No cartridge scripts run on the dashboard.
inline Texture2D Thumbnail(PS1Renderer& renderer, const Starter& starter) {
    auto cart = starter.create();
    if (starter.create == CreateDefaultCartridge)
        cart.scene.push_back({"hero", "bot", "", {0,0,0}});
    if (starter.create == CreateRacerTemplateCartridge)
        cart.scene.push_back({"pilot", "ship", "", {0,0,0}});
    renderer.BeginFrame(cart.fogColor, cart.fogStart, cart.fogEnd, 0);
    BeginMode3D({starter.eye, starter.target, {0,1,0}, 48, CAMERA_PERSPECTIVE});
    if (starter.create == Blank) DrawGrid(12, .5f);
    for (const auto& obj : cart.scene) {
        for (const auto& m : cart.models) {
            if (m.name != obj.modelName) continue;
            renderer.DrawModelDef(m, {obj.pos[0],obj.pos[1],obj.pos[2]},
                {obj.rot[0],obj.rot[1],obj.rot[2]}, {obj.scale[0],obj.scale[1],obj.scale[2]});
            break;
        }
    }
    EndMode3D();
    renderer.EndFrame();
    Image img = LoadImageFromTexture(renderer.GetTarget().texture);
    Texture2D preview = LoadTextureFromImage(img);
    UnloadImage(img);
    return preview;
}

inline bool IsCartridge(const fs::path& file) {
    std::string ext = file.extension().string();
    return ext.size() == 4 && ext[0] == '.' && std::tolower(static_cast<unsigned char>(ext[1])) == 'g'
        && ext[2] == '3' && std::tolower(static_cast<unsigned char>(ext[3])) == 'd';
}

struct Dashboard {
    Starter templates[4] = {
        {"Blank Cartridge", "One box and a starter script", Blank, {3,2.8f,4}, {0,.5f,0}},
        {"Platformer", "Cyber Crates 96", CreateDefaultCartridge, {2,2.1f,5.4f}, {0,1.1f,0}},
        {"90s FPS", "Neon Corridor 96", CreateFpsTemplateCartridge, {1,1.6f,-5}, {0,1.3f,-9}},
        {"Hover Racer", "Vector Drift 96", CreateRacerTemplateCartridge, {1,1.1f,3.7f}, {0,.7f,-2}}
    };
    bool visible = true, editing = false;
    std::vector<std::string> recent, files;
    std::string error;
    char search[128]{};

    void Refresh() {
        recent.clear();
        files.clear();
        error.clear();
        std::error_code ec;
        std::ifstream history("studio-recent.txt");
        std::string path;
        while (recent.size() < 8 && std::getline(history, path)) {
            if (IsCartridge(path) && fs::is_regular_file(path, ec)) recent.push_back(path);
        }
        fs::directory_iterator it("cartridges", ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            if (IsCartridge(it->path()) && it->is_regular_file(ec))
                files.push_back(it->path().generic_string());
        }
        if (ec) error = "Could not list cartridges: " + ec.message();
        std::sort(files.begin(), files.end());
    }

    void Remember(const std::string& path) {
        recent.erase(std::remove(recent.begin(), recent.end(), path), recent.end());
        recent.insert(recent.begin(), path);
        if (recent.size() > 8) recent.resize(8);
        std::ofstream history("studio-recent.txt");
        for (const auto& p : recent) history << p << '\n';
    }

    bool Card(const Starter& item, ImFont* bold, float w, float h) {
        const auto p = ImGui::GetCursorScreenPos();
        bool clicked = ImGui::InvisibleButton(item.name, {w,h});
        bool hot = ImGui::IsItemHovered() || ImGui::IsItemFocused();
        auto* d = ImGui::GetWindowDrawList();
        const ImVec2 end{p.x+w,p.y+h};
        d->AddRectFilled(p,end,hot ? IM_COL32(56,48,89,255) : IM_COL32(30,30,46,255),9);
        float crop = std::min(.5f, (h-62) * 2.f / (3.f*w));
        d->AddImageRounded(static_cast<ImTextureID>(item.preview.id),p,{end.x,end.y-62},
            {0,.5f+crop},{1,.5f-crop},IM_COL32_WHITE,9,ImDrawFlags_RoundCornersTop);
        d->AddRect(p,end,hot ? IM_COL32(164,139,255,255) : IM_COL32(59,59,81,255),9);
        d->AddText(bold,19,{p.x+14,end.y-54},IM_COL32_WHITE,item.name);
        d->AddText({p.x+14,end.y-29},IM_COL32(182,183,207,255),item.subtitle);
        d->AddText({end.x-30,end.y-40},IM_COL32(164,139,255,255),ICON_FA_ARROW_RIGHT);
        return clicked;
    }

    void List(const char* heading, const std::vector<std::string>& paths, std::string& selected) {
        ImGui::PushID(heading);
        ImGui::TextColored({.55f,.84f,1,1}, "%s",heading);
        bool shown = false;
        for (const auto& path : paths) {
            const auto file = fs::path(path).filename().string();
            if (*search && std::search(file.begin(), file.end(), search, search + std::strlen(search),
                    [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) == file.end()) continue;
            shown = true;
            ImGui::PushID(path.c_str());
            if (ImGui::Selectable((ICON_FA_FILE "   " + file).c_str(),false,0,{0,24})) selected = path;
            ImGui::SetItemTooltip("%s",path.c_str());
            ImGui::PopID();
        }
        if (!shown) ImGui::TextDisabled("%s", *search ? "No matches" : "No projects yet");
        ImGui::PopID();
    }

    // The caller confirms project switches before replacing the current session.
    void Draw(ImFont* bold, bool& open, int& starter, std::string& selected) {
        if (editing) {
            if (ImGui::Button(ICON_FA_ARROW_RIGHT "  Back to editor")) visible = false;
            ImGui::SameLine();
        }
        if (ImGui::Button(ICON_FA_FOLDER_OPEN "  Open project...")) open = true;
        ImGui::Separator();
        const auto area = ImGui::GetContentRegionAvail();
        const float width = std::min(area.x-24, 1130.f);
        const float height = std::min(area.y-12, 660.f);
        const float inset = (area.x-width)/2;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (area.y-height)/2);
        ImGui::Indent(inset);
        ImGui::PushFont(bold, 32);
        ImGui::TextUnformatted("Welcome to GAVINS ENGINE");
        ImGui::PopFont();
        ImGui::TextDisabled("Start with a template or open a .g3d cartridge.");
        ImGui::Spacing();
        const float left = width * .61f;
        const float body = height - 112;
        ImGui::BeginGroup();
        ImGui::TextColored({.55f,.84f,1,1}, ICON_FA_PLUS "  New project");
        for (int i=0; i<4; ++i) {
            if (i%2) ImGui::SameLine(0,12);
            if (Card(templates[i], bold, (left-12)/2, (body-32)/2)) starter = i;
        }
        ImGui::EndGroup();
        ImGui::SameLine(0,20);
        ImGui::BeginChild("Library", {width-left-20,body}, ImGuiChildFlags_Borders);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 46);
        ImGui::InputTextWithHint("##Search", ICON_FA_MAGNIFYING_GLASS "   Search projects",search,sizeof(search));
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_ROTATE_RIGHT)) Refresh();
        ImGui::SetItemTooltip("Refresh project list");
        ImGui::Separator();
        ImGui::BeginChild("ProjectList");
        List(ICON_FA_CLOCK "  Recent projects", recent, selected);
        ImGui::Separator();
        List(ICON_FA_FOLDER "  Cartridges", files, selected);
        ImGui::EndChild();
        ImGui::EndChild();
        if (!error.empty()) ImGui::TextColored({1,.45f,.54f,1}, "%s", error.c_str());
        else ImGui::TextDisabled("Drop a .g3d file here to open it.");
        ImGui::Unindent(inset);
    }
};
} // namespace studio
