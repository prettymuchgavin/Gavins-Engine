#include "cartridge.hpp"
#include "lua_runtime.hpp"
#include "ps1_renderer.hpp"
#include "sfx.hpp"
#include "dashboard.hpp"
#include "lua_editor.hpp"
#include "scene_editor.hpp"
#include "project.hpp"
#include "model_editor.hpp"
#include "animation_editor.hpp"

#include "raylib.h"
#include "raymath.h"
#include "imgui.h"
#include "rlImGui.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// Consistent accent colors for UI text highlights
static const ImVec4 kAccentInfo(0.50f, 0.90f, 1.00f, 1.0f);
static const ImVec4 kAccentError(1.00f, 0.35f, 0.35f, 1.0f);

enum class StudioTab {
    Code = 0,
    Models = 1,
    Scene = 2,
    Audio = 3,
    Play = 4,
    Animate = 5
};

struct OrbitCam {
    float yaw = 0.6f;
    float pitch = 0.45f;
    float dist = 4.5f;
    Vector3 target{0, 0.7f, 0};

    Camera3D ToCamera3D() const {
        Camera3D c{};
        float cp = std::cos(pitch);
        c.position = {
            target.x + dist * cp * std::sin(yaw),
            target.y + dist * std::sin(pitch),
            target.z + dist * cp * std::cos(yaw)
        };
        c.target = target;
        c.up = {0, 1, 0};
        c.fovy = 50.0f;
        c.projection = CAMERA_PERSPECTIVE;
        return c;
    }

    void HandleMouse(bool hovered, bool allowFly = false, float dt = 0.0f) {
        if (!hovered) return;
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            Vector2 d = GetMouseDelta();
            yaw -= d.x * 0.01f;
            pitch = std::clamp(pitch + d.y * 0.01f, -1.35f, 1.35f);
        }
        if (allowFly && IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            Vector3 fwd{-std::sin(yaw), 0.0f, -std::cos(yaw)};
            Vector3 right{std::cos(yaw), 0.0f, -std::sin(yaw)};
            float spd = 12.0f * dt;
            if (IsKeyDown(KEY_W)) target = Vector3Add(target, Vector3Scale(fwd, spd));
            if (IsKeyDown(KEY_S)) target = Vector3Subtract(target, Vector3Scale(fwd, spd));
            if (IsKeyDown(KEY_D)) target = Vector3Add(target, Vector3Scale(right, spd));
            if (IsKeyDown(KEY_A)) target = Vector3Subtract(target, Vector3Scale(right, spd));
            if (IsKeyDown(KEY_E)) target.y += spd;
            if (IsKeyDown(KEY_Q)) target.y -= spd;
        }
        float wheel = GetMouseWheelMove();
        if (std::fabs(wheel) > 0.001f) {
            dist = std::clamp(dist - wheel * 0.6f, 1.5f, allowFly ? 100.f : 40.f);
        }
    }
};

static bool ImGuiInputTextStdString(const char* label, std::string& str, ImGuiInputTextFlags flags = 0) {
    char buf[256];
    std::strncpy(buf, str.c_str(), sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    if (ImGui::InputText(label, buf, sizeof(buf), flags)) {
        str = buf;
        return true;
    }
    return false;
}

static bool ExportStandaloneExe(const std::string& outExePath, const Cartridge& cart,
                                bool forSteam, bool writeAppIdTxt, std::string& outError) {
    const std::string stubPath = "player_stub.exe";
    if (!fs::exists(stubPath)) {
        outError = "player_stub.exe not found next to gavins_engine.exe";
        return false;
    }

    const std::string steamDllPath = "third_party/steamworks_sdk_165/sdk/redistributable_bin/win64/steam_api64.dll";
    if (forSteam && !fs::exists(steamDllPath)) {
        outError = "steam_api64.dll not found at " + steamDllPath;
        return false;
    }

    std::string jsonStr;
    if (!SaveCartridgeToString(cart, jsonStr, outError)) return false;

    try {
        fs::path outPath(outExePath);
        fs::path outDir = outPath.has_parent_path() ? outPath.parent_path() : fs::current_path();
        fs::create_directories(outDir);
        fs::copy_file(stubPath, outPath, fs::copy_options::overwrite_existing);

        {
            std::ofstream f(outPath, std::ios::binary | std::ios::app);
            if (!f.is_open()) {
                outError = "Could not open output exe for writing: " + outExePath;
                return false;
            }
            uint64_t payloadSize = static_cast<uint64_t>(jsonStr.size());
            const char magic[8] = {'G', '3', 'D', 'C', 'A', 'R', 'T', '1'};
            f.write(jsonStr.data(), static_cast<std::streamsize>(payloadSize));
            f.write(reinterpret_cast<const char*>(&payloadSize), sizeof(payloadSize));
            f.write(magic, sizeof(magic));
        }

        if (forSteam) {
            fs::copy_file(steamDllPath, outDir / "steam_api64.dll", fs::copy_options::overwrite_existing);
            if (writeAppIdTxt) {
                std::ofstream appIdFile(outDir / "steam_appid.txt");
                appIdFile << cart.steamAppId << "\n";
            }
        }
        return true;
    } catch (const std::exception& e) {
        outError = e.what();
        return false;
    }
}

static ImFont* LoadStudioFont(const char* file, float size) {
    const char* windows = std::getenv("WINDIR");
    const auto path = fs::path(windows ? windows : "C:/Windows") / "Fonts" / file;
    if (FileExists(path.string().c_str())) {
        if (auto* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(path.string().c_str(), size))
            return font;
    }
    return ImGui::GetIO().Fonts->AddFontDefault();
}

static ImVec4 Ink(unsigned rgb) {
    return ImVec4((rgb >> 16) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, 1);
}

static void DrawStudioTheme() {
    auto& s = ImGui::GetStyle();
    s.FontSizeBase = 16;
    s.WindowRounding = s.ChildRounding = s.PopupRounding = 7;
    s.FrameRounding = s.GrabRounding = 4;
    s.WindowPadding = {12, 10};
    s.FramePadding = {9, 6};
    s.ItemSpacing = {8, 8};
    s.ScrollbarSize = 12;
    auto* c = s.Colors;
    c[ImGuiCol_WindowBg] = Ink(0x101018);
    c[ImGuiCol_TitleBgActive] = Ink(0x42386c);
    c[ImGuiCol_ChildBg] = c[ImGuiCol_PopupBg] = Ink(0x191924);
    c[ImGuiCol_FrameBg] = Ink(0x242435);
    c[ImGuiCol_Button] = Ink(0x29293c);
    c[ImGuiCol_Border] = c[ImGuiCol_Separator] = Ink(0x343449);
    c[ImGuiCol_FrameBgHovered] = c[ImGuiCol_ButtonHovered] = Ink(0x3e395d);
    c[ImGuiCol_Header] = c[ImGuiCol_FrameBgActive] = Ink(0x42386c);
    c[ImGuiCol_ButtonActive] = c[ImGuiCol_HeaderHovered] = Ink(0x56488a);
    c[ImGuiCol_HeaderActive] = c[ImGuiCol_SliderGrab] = Ink(0x9075ff);
    c[ImGuiCol_SliderGrabActive] = c[ImGuiCol_CheckMark] = Ink(0x42d9f5);
    c[ImGuiCol_Text] = Ink(0xe8e8f2);
    c[ImGuiCol_TextDisabled] = Ink(0xacaec7);
    c[ImGuiCol_ScrollbarGrab] = Ink(0x494963);
}

static bool Transport(const char* label, unsigned color, const char* hint) {
    ImVec4 base = Ink(color);
    ImGui::PushStyleColor(ImGuiCol_Text, Ink(0x101018));
    ImGui::PushStyleColor(ImGuiCol_Button, base);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.25f+.75f*base.x, .25f+.75f*base.y, .25f+.75f*base.z, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(.8f*base.x, .8f*base.y, .8f*base.z, 1));
    bool clicked = ImGui::Button(label, {98, 0});
    ImGui::PopStyleColor(4);
    ImGui::SetItemTooltip("%s", hint);
    return clicked;
}

static void StudioMark(ImFont* bold) {
    const auto p = ImGui::GetCursorScreenPos();
    auto* d = ImGui::GetWindowDrawList();
    // A stacked isometric tile mark, drawn at native resolution.
    for (int i = 2; i >= 0; --i) {
        float y = p.y + 8 + i * 5;
        d->AddQuadFilled({p.x+14,y-7}, {p.x+28,y}, {p.x+14,y+7}, {p.x,y},
            i == 0 ? IM_COL32(161,139,255,255) : i == 1 ? IM_COL32(88,68,181,255) : IM_COL32(66,217,245,255));
    }
    ImGui::Dummy({28,28});
    ImGui::SameLine();
    ImGui::PushFont(bold, 18);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("GAVINS ENGINE");
    ImGui::PopFont();
    ImGui::SameLine(0, 18);
}

static void StudioPreview(PS1Renderer& renderer) {
    ImVec2 imgAvail = ImGui::GetContentRegionAvail();
    float scale = std::min(imgAvail.x / PS1Renderer::RENDER_W, imgAvail.y / PS1Renderer::RENDER_H);
    ImVec2 imgSize(PS1Renderer::RENDER_W * scale, PS1Renderer::RENDER_H * scale);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (imgAvail.x - imgSize.x) * .5f);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (imgAvail.y - imgSize.y) * .5f);
    ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(renderer.GetTarget().texture.id)),
                 imgSize, ImVec2(0, 1), ImVec2(1, 0));
}

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(1280, 760, "GAVINS ENGINE - Retro 3D Studio");
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);

    PS1Renderer renderer;
    renderer.Init();

    RetroSFX sfx;
    sfx.Init();

    SetWindowMinSize(900, 560);
    rlImGuiSetLoadFontsCallback([] { LoadStudioFont("segoeui.ttf", 16); });
    rlImGuiSetup(true);
    ImFont* mono = LoadStudioFont("consola.ttf", 16);
    ImFont* bold = LoadStudioFont("segoeuib.ttf", 18);
    DrawStudioTheme();

    Cartridge cart;
    std::string currentPath;
    std::error_code folderError;
    fs::create_directories("cartridges", folderError);
    studio::Dashboard home;
    home.Refresh();
    for (auto& starter : home.templates) starter.preview = studio::Thumbnail(renderer, starter);
    int starter = -1;
    studio::Project project;
    auto options=project.settings;
    bool quit=false, closing=false, restoring=false, awaitingSave=false;
    Cartridge pendingCopy;
    bool showPrefs=false, showHistory=false, recoveryTab=true;
    std::vector<std::string> copies=project.Copies(true);
    bool recoveryAvailable=!copies.empty();
    std::string selected;
    auto cancelAction=[&]() {
        pendingCopy={};
        closing=restoring=awaitingSave=false;
        starter=-1;
        selected.clear();
    };
    LuaRuntime runtime;
    StudioTab activeTab = StudioTab::Code;
    std::string statusMsg = "Ready. Press RUN to play!";
    float fontScale = project.settings.zoom;
    bool showReference = true;
    studio::LuaEditor editor;
    int documentId = 0;
    auto showError = [&]() {
        for (auto it=runtime.GetLogs().rbegin(); it!=runtime.GetLogs().rend(); ++it) {
            if (int line=editor.ErrorNumber(*it)) {
                editor.GoTo(line,cart.luaCode);
                activeTab=StudioTab::Code;
                statusMsg="Script error on line " + std::to_string(line);
                break;
            }
        }
    };

    // Model editor state
    studio::ModelEditor models;
    studio::AnimationEditor animation;

    // Scene editor state
    studio::SceneEditor scene;

    OrbitCam sceneCam{0.7f, 0.5f, 16.0f, {0, 1.0f, 0}};

    // Audio editor state
    int importSampleRate = 11025;
    char audioPathBuf[512] = "audio/sound.wav";

    // Open/Save/Export modal state
    bool showOpenModal = false;
    bool showSaveAsModal = false;
    bool showExportModal = false;
    bool exportForSteam = true;
    bool exportWriteAppIdTxt = true;
    char pathBuf[1024]{}, openPath[1024]{};
    std::string dialogError;
    auto saveAs = [&]() {
        std::string suggestion = currentPath;
        if (suggestion.empty()) {
            std::string slug;
            for (unsigned char c : cart.title) {
                if (std::isalnum(c)) slug += static_cast<char>(std::tolower(c));
                else if (c == ' ' || c == '_') slug += '_';
            }
            if (slug.empty()) slug = "my_game";
            suggestion = "cartridges/" + slug + ".g3d";
            std::error_code ec;
            for (int n=2; fs::exists(suggestion, ec); ++n)
                suggestion = "cartridges/" + slug + "_" + std::to_string(n) + ".g3d";
        }
        std::snprintf(pathBuf, sizeof(pathBuf), "%s", suggestion.size() < sizeof(pathBuf) ? suggestion.c_str() : "");
        dialogError.clear();
        showSaveAsModal = true;
    };
    auto saveProject = [&](const std::string& path,bool replace=false) {
        std::string err;
        if (!project.Save(cart,path,replace,err)) {
            statusMsg = dialogError = "Save failed: " + err;
            return false;
        }
        currentPath = path;
        home.Remember(path);
        statusMsg = "Saved: " + path;
        return true;
    };
    auto switchProject = [&]() {
        Cartridge next;
        std::string err;
        if (restoring) next=std::move(pendingCopy);
        else if (starter >= 0) next = home.templates[starter].create();
        else if (!studio::IsCartridge(selected) || !LoadCartridge(selected, next, err)) {
            statusMsg = home.error = "Load error: " + (err.empty() ? "Choose a .g3d file." : err);
            return;
        }
        runtime.Stop();
        runtime.ClearLogs();
        for (const auto& model : cart.models) renderer.InvalidateModelTexture(model.name);
        cart = std::move(next);
        editor = {};
        ++documentId; // Keep input buffers and undo history local to this project.
        currentPath = starter >= 0 || restoring || project.IsCopy(selected) ? "" : selected;
        project.Begin(cart,currentPath,GetTime());
        if (!currentPath.empty()) home.Remember(currentPath);
        statusMsg = restoring ? "Recovered copy. Save to choose a filename." :
                    currentPath.empty() ? "New project. Save to choose a filename." : "Loaded: " + currentPath;
        recoveryAvailable=!project.Copies(true).empty();
        models.ClearThumbs();
        models.camera={};
        models.Select(cart,0);
        animation.Choose(cart,0);
        models.tools.grid=project.settings.grid;
        models.library.clear();
        models.filter.Clear();
        scene.Reset(cart.scene.size());
        scene.grid=project.settings.grid;
        sceneCam={0.7f, 0.5f, 16.0f, {0, 1.0f, 0}};
        activeTab = StudioTab::Code;
        home.visible = false;
        home.editing = true;
        home.error.clear();
    };
    char exportBuf[256] = "exports/cyber_crates_96/cyber_crates_96.exe";

    auto finishAction=[&]() {
        if (closing) { project.Discard(); quit=true; }
        else switchProject();
        cancelAction();
    };
    auto save=[&]() {
        if (currentPath.empty()) saveAs();
        else if (!saveProject(currentPath)) {
            std::string failure=dialogError;
            saveAs();
            dialogError=failure;
        }
    };
    auto run=[&]() {
        runtime.ClearLogs();
        editor.errorLine=0;
        if (runtime.Start(cart, &sfx)) {
            activeTab=StudioTab::Play;
            statusMsg="Running cartridge...";
        } else {
            activeTab=StudioTab::Code;
            statusMsg="Script error. Check the console.";
            showError();
        }
    };
    auto step=[&](bool forward) {
        if (scene.drag.axis>=0 || models.tools.drag.axis>=0 || animation.rig.tools.drag.axis>=0 ||
            (forward ? !project.CanRedo() : !project.CanUndo())) return;
        runtime.Stop();
        ImGui::ClearActiveID();
        for (const auto& m:cart.models) renderer.InvalidateModelTexture(m.name);
        auto oldCount=cart.scene.size();
        project.Step(cart,forward);
        if (oldCount!=cart.scene.size()) scene.Reset(cart.scene.size());
        models.Select(cart,models.model,false);
        animation.playing=false;
        animation.Sync(cart);
        if (!cart.models.empty()) {
            if (auto* clip=animation.Current(cart.models[animation.model])) animation.Seek(animation.Tick(),*clip);
        }
        editor={};
        ++documentId;
        statusMsg=forward ? "Redid project edit." : "Undid project edit.";
    };
    bool requestClose=false;
    while (!quit) {
        if (WindowShouldClose()) requestClose=true;
        float dt = std::min(GetFrameTime(), 0.05f);

        // Drag-and-drop audio import
        if (IsFileDropped()) {
            FilePathList dropped = LoadDroppedFiles();
            for (unsigned int i = 0; i < dropped.count; ++i) {
                std::string fp = dropped.paths[i];
                if (home.visible) {
                    if (studio::IsCartridge(fp) && selected.empty() && starter < 0) selected = fp;
                    break;
                }
                std::string ext = fs::path(fp).extension().string();
                for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (ext == ".wav" || ext == ".ogg" || ext == ".mp3" || ext == ".flac") {
                    AudioClip clip;
                    std::string err;
                    if (RetroSFX::ImportAudioFile(fp, importSampleRate, clip, err)) {
                        cart.audio.push_back(std::move(clip));
                        activeTab = StudioTab::Audio;
                        statusMsg = "Imported crispy audio: " + cart.audio.back().name;
                    } else {
                        statusMsg = "Audio import failed: " + err;
                    }
                }
            }
            UnloadDroppedFiles(dropped);
        }

        // Update runtime if running
        if (runtime.IsRunning()) {
            runtime.Update(dt);
            if (runtime.NeedsReload()) {
                runtime.Start(cart, &sfx);
            }
            if (!runtime.IsRunning()) showError();
        }

        // Render active 3D viewport into low-res 320x240 PS1 target
        if (home.visible) {
            // Dashboard uses cached previews.
        } else if (activeTab == StudioTab::Play) {
            if (runtime.IsRunning()) {
                runtime.Render(renderer);
            } else {
                renderer.BeginFrame(cart.fogColor, cart.fogStart, cart.fogEnd, cart.jitterAmount);
                DrawText("PRESS [RUN] TO PLAY", 88, 112, 10, LIGHTGRAY);
                renderer.EndFrame();
            }
        } else if (activeTab == StudioTab::Models) {
            models.Render(cart,renderer);
        } else if (activeTab == StudioTab::Animate) {
            animation.Render(cart,renderer,dt);
        } else if (activeTab == StudioTab::Scene) {
            renderer.BeginFrame(cart.fogColor, cart.fogStart, cart.fogEnd, cart.jitterAmount);
            scene.DrawScene(renderer,cart,sceneCam.ToCamera3D());
            renderer.EndFrame();
        }

        BeginDrawing();
        ClearBackground(Color{20, 20, 28, 255});
        // Keep the UI backend from releasing the game's cursor capture.
        if (runtime.mouseLocked) ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        else ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
        rlImGuiBegin();

        ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(vp->WorkSize);
        ImGuiWindowFlags rootFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse;

        const bool shortcuts=!ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup);
        auto& io=ImGui::GetIO();
        if (shortcuts && io.KeyCtrl) {
            if (ImGui::IsKeyPressed(ImGuiKey_O,false)) showOpenModal=true;
            if (ImGui::IsKeyPressed(ImGuiKey_Comma,false)) showPrefs=true;
            if (home.editing && !home.visible && !io.WantTextInput) {
                if (ImGui::IsKeyPressed(ImGuiKey_Z,false)) step(io.KeyShift);
                if (ImGui::IsKeyPressed(ImGuiKey_Y,false)) step(true);
            }
        }
        if (shortcuts && home.editing && !home.visible && ImGui::IsKeyPressed(ImGuiKey_F5,false)) {
            if (io.KeyShift) { runtime.Stop(); statusMsg="Stopped."; }
            else run();
        }
        auto safetyButtons=[&]() {
            if (ImGui::Button(ICON_FA_CLOCK_ROTATE_LEFT "  History")) showHistory=true;
            ImGui::SetItemTooltip("Recovery copies and previous versions");
            ImGui::SameLine();
            if (ImGui::Button(ICON_FA_GEAR)) showPrefs=true;
            ImGui::SetItemTooltip("Preferences (Ctrl+,)");
        };
        bool rootVisible = ImGui::Begin("GavinsEngineRoot", nullptr, rootFlags);
        if (rootVisible && home.visible) {
            StudioMark(bold);
            safetyButtons();
            ImGui::SameLine();
            if (recoveryAvailable) {
                ImGui::PushStyleColor(ImGuiCol_Button,Ink(0x654693));
                if (ImGui::Button("Recovery available")) showHistory=true;
                ImGui::PopStyleColor();
                ImGui::SameLine();
            }
            home.Draw(bold, showOpenModal, starter, selected);
        } else if (rootVisible) {
            // --- TOP BAR ---
            StudioMark(bold);
            if (project.dirty) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored({1,.79f,.36f,1},"*");
                ImGui::SetItemTooltip("Unsaved changes");
                ImGui::SameLine();
            }
            ImGui::SetNextItemWidth(std::clamp(vp->WorkSize.x - 790.f, 130.f, 310.f));
            ImGuiInputTextStdString("##Title", cart.title);
            ImGui::SetItemTooltip("Edit the cartridge title");
            ImGui::SameLine();

            if (ImGui::Button(ICON_FA_HOUSE "  Projects")) {
                runtime.Stop();
                home.Refresh();
                home.visible = true;
            }
            ImGui::SameLine();
            if (ImGui::Button(ICON_FA_FOLDER_OPEN "  Open...")) {
                showOpenModal = true;
            }
            ImGui::SameLine();
            if (ImGui::Button(ICON_FA_FLOPPY_DISK "  Save")) {
                save();
            }
            ImGui::SameLine();
            if (ImGui::Button("Save As...")) {
                saveAs();
            }
            ImGui::SameLine();
            if (ImGui::Button(ICON_FA_FILE_EXPORT "  Export .exe...")) {
                std::string slug;
                for (char ch : cart.title) {
                    if (std::isalnum(static_cast<unsigned char>(ch))) slug += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                    else if (ch == ' ' || ch == '_' || ch == '-') slug += '_';
                }
                if (slug.empty()) slug = "game";
                std::string defPath = exportForSteam ? ("exports/" + slug + "/" + slug + ".exe") : ("exports/" + slug + ".exe");
                std::strncpy(exportBuf, defPath.c_str(), sizeof(exportBuf) - 1);
                exportBuf[sizeof(exportBuf) - 1] = '\0';
                showExportModal = true;
            }

            ImGui::SameLine();
            safetyButtons();
            ImGui::Separator();

            // --- TOOLBAR ---
            auto tabBtn = [&](const char* label, StudioTab t) {
                const bool selected = activeTab == t;
                ImGui::PushStyleColor(ImGuiCol_Button, Ink(selected ? 0x42386c : 0x191924));
                if (ImGui::Button(label, {vp->WorkSize.x<1030 ? 91.f : 100.f, 32}) && activeTab!=t) {
                    if (t==StudioTab::Animate && activeTab==StudioTab::Models && animation.model!=models.model)
                        animation.Choose(cart,models.model);
                    activeTab=t;
                }
                ImGui::PopStyleColor();
                if (selected) {
                    const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
                    ImGui::GetWindowDrawList()->AddRectFilled({a.x+4,b.y-3}, {b.x-4,b.y}, IM_COL32(163,139,255,255));
                }
                ImGui::SameLine();
            };
            tabBtn(ICON_FA_CODE "  Code", StudioTab::Code);
            tabBtn(ICON_FA_CUBE "  Models", StudioTab::Models);
            tabBtn(ICON_FA_FILM "  Animate", StudioTab::Animate);
            tabBtn(ICON_FA_LAYER_GROUP "  Scene", StudioTab::Scene);
            tabBtn(ICON_FA_MUSIC "  Audio", StudioTab::Audio);
            tabBtn(ICON_FA_GAMEPAD "  Play", StudioTab::Play);

            if (ImGui::GetContentRegionAvail().x>300) {
                ImGui::BeginDisabled(!project.CanUndo());
                if (ImGui::Button(ICON_FA_ARROW_ROTATE_LEFT)) step(false);
                ImGui::EndDisabled();
                ImGui::SetItemTooltip("Undo project edit (Ctrl+Z)");
                ImGui::SameLine();
                ImGui::BeginDisabled(!project.CanRedo());
                if (ImGui::Button(ICON_FA_ARROW_ROTATE_RIGHT)) step(true);
                ImGui::EndDisabled();
                ImGui::SetItemTooltip("Redo project edit (Ctrl+Y)");
                ImGui::SameLine();
            }
            const float controls = runtime.IsRunning() ? 204.f : 98.f;
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - controls);
            if (!runtime.IsRunning()) {
                if (Transport(ICON_FA_PLAY "  Run", 0x43d995, "Start the current cartridge")) {
                    run();
                }
            } else {
                if (runtime.IsPaused()) {
                    if (Transport(ICON_FA_PLAY "  Resume", 0x43d995, "Continue playing")) {
                        runtime.TogglePause();
                        statusMsg = "Resumed.";
                    }
                } else {
                    if (Transport(ICON_FA_PAUSE "  Pause", 0xffcb65, "Pause the simulation")) {
                        runtime.TogglePause();
                        statusMsg = runtime.IsPaused() ? "Paused." : "Resumed.";
                    }
                }
                ImGui::SameLine();
                if (Transport(ICON_FA_STOP "  Stop", 0xff758a, "End this play session")) {
                    runtime.Stop();
                    statusMsg = "Stopped.";
                }
            }

            ImGui::Separator();

            // --- TAB CONTENT ---
            const float availH = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing();

            if (activeTab == StudioTab::Code) {
                const float width = ImGui::GetContentRegionAvail().x;
                const bool split = showReference;
                if (split) {
                    ImGui::SetNextWindowSizeConstraints({width * .45f, availH}, {width - 260, availH});
                    ImGui::BeginChild("CodeLeft", {width - 340, availH}, ImGuiChildFlags_ResizeX);
                } else {
                    ImGui::BeginChild("CodeFull", {0, availH});
                }
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(kAccentInfo, ICON_FA_CODE "  Lua script");
                ImGui::SetItemTooltip("Ctrl+Space completes engine names. Repeat to cycle matches.");
                editor.Tools(cart.luaCode);
                if (!split) {
                    ImGui::SameLine();
                    if (ImGui::Button(ICON_FA_BOOK "  Lua API reference")) showReference=true;
                }
                ImGui::SameLine(ImGui::GetWindowWidth() - 136);
                if (ImGui::Button(ICON_FA_MINUS "##ZoomOut")) fontScale = std::max(.5f, fontScale - .1f);
                ImGui::SameLine();
                if (ImGui::Button(TextFormat("%.0f%%###ZoomReset", fontScale * 100), {54, 0})) fontScale = 1;
                ImGui::SetItemTooltip("Reset code zoom");
                ImGui::SameLine();
                if (ImGui::Button("+##ZoomIn")) fontScale = std::min(3.f, fontScale + .1f);
                const float consoleH = std::clamp(availH * .22f, 96.f, 180.f);
                editor.SearchBar(cart.luaCode);
                ImGui::PushFont(mono, 16 * fontScale);
                ImGui::PushStyleColor(ImGuiCol_FrameBg, Ink(0x191924));
                ImGui::PushID(documentId);
                editor.Draw(cart.luaCode, ImGui::GetContentRegionAvail().y - consoleH - 8);
                ImGui::PopID();
                ImGui::PopStyleColor();
                ImGui::PopFont();
                ImGui::BeginChild("Console", ImVec2(-1, consoleH), true);
                ImGui::TextColored(kAccentInfo, ICON_FA_TERMINAL "  Console");
                ImGui::SameLine(ImGui::GetWindowWidth() - 80);
                if (ImGui::SmallButton("Clear")) { runtime.ClearLogs(); editor.errorLine=0; }
                ImGui::Separator();
                if (runtime.GetLogs().empty()) ImGui::TextDisabled("Run the cartridge to see script output here.");
                for (const auto& line : runtime.GetLogs()) {
                    if (int at=editor.ErrorNumber(line)) {
                        ImGui::PushStyleColor(ImGuiCol_Text,kAccentError);
                        ImGui::TextWrapped("%s",line.c_str());
                        ImGui::PopStyleColor();
                        if (ImGui::IsItemClicked()) editor.GoTo(at,cart.luaCode);
                        ImGui::SetItemTooltip("Go to line %d",at);
                    } else
                        ImGui::TextUnformatted(line.c_str());
                }
                ImGui::EndChild();
                ImGui::EndChild();

                if (split) {
                    ImGui::SameLine();
                    ImGui::BeginChild("ApiRef", ImVec2(-1, availH), true);
                    ImGui::TextColored(kAccentInfo, ICON_FA_BOOK "  Lua API reference");
                    ImGui::SameLine(ImGui::GetWindowWidth() - 43);
                    if (ImGui::SmallButton(ICON_FA_XMARK "##CloseReference")) showReference=false;
                    ImGui::SetItemTooltip("Close Lua API reference");
                    ImGui::Separator();
                    ImGui::BeginChild("ReferenceSections");
                    auto section = [mono](const char* name, const char* signatures) {
                        if (ImGui::CollapsingHeader(name, ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::PushFont(mono, 14);
                            ImGui::TextWrapped("%s", signatures);
                            ImGui::PopFont();
                        }
                    };
                    section("Callbacks",
                        "init()\n"
                        "update(dt)\n"
                        "draw()");
                    section("Entities",
                        "id = spawn(model, x, y, z, [tag, solid])\n"
                        "destroy(id)\n"
                        "list = find_tag(tag)\n"
                        "pos(id, x, y, z) / get_pos(id)\n"
                        "rot(id, rx, ry, rz) / get_rot(id)\n"
                        "scale(id, sx, sy, sz)\n"
                        "move(id, dx, dy, dz)");
                    section("Animation",
                        "play_animation(id, name [, loop, restart])\n"
                        "set_animation_speed(id, speed)\n"
                        "current_animation(id)\n"
                        "animation_playing(id)\n"
                        "stop_animation(id)");
                    section("Physics & Raycast",
                        "grounded, hitY = move_and_slide(id, vx, vy, vz)\n"
                        "overlap(idA, idB)\n"
                        "hit, dist, id = raycast(ox,oy,oz, dx,dy,dz, max)");
                    section("Camera, FX, Sprites & HUD",
                        "cam(x, y, z, tx, ty, tz)\n"
                        "fog(r, g, b, start, end)\n"
                        "jitter(amount)\n"
                        "billboard(x, y, z, size, r, g, b)\n"
                        "billboard_tex(model, x, y, z, size)\n"
                        "text(str, x, y, r, g, b)");
                    section("Input, Save & Audio",
                        "key(name) / key_pressed(name)\n"
                        "lock_mouse(bool) / mouse_delta()\n"
                        "mouse_down(btn) / mouse_pressed(btn)\n"
                        "gamepad_axis(a) / gamepad_btn(b)\n"
                        "save_val(k, v) / load_val(k, def)\n"
                        "sfx(\"jump\"|\"coin\"|\"hit\"|\"shoot\")\n"
                        "time() / reload() / print(...)");
                    section("Steamworks SDK",
                        "steam_ready() -> bool\n"
                        "steam_name() -> string\n"
                        "steam_unlock(ach_id)\n"
                        "steam_stat(stat, int_val)"
                    );
                    ImGui::EndChild();
                    ImGui::EndChild();
                }
            }
            else if (activeTab == StudioTab::Models) {
                const auto modelCount=cart.models.size();
                models.Draw(cart,renderer,availH);
                // The running cartridge caches pointers into the model vector.
                if (runtime.IsRunning() && modelCount!=cart.models.size()) {
                    runtime.Stop();
                    statusMsg="Model library changed. Run again to refresh the game.";
                }
            }
            else if (activeTab == StudioTab::Animate) {
                animation.Draw(cart,renderer,availH);
            }
            else if (activeTab == StudioTab::Scene) {
                float leftW = std::clamp(vp->WorkSize.x * .18f, 212.f, 320.f);
                float rightW = std::clamp(vp->WorkSize.x * .27f, 324.f, 420.f);
                float centerW = ImGui::GetContentRegionAvail().x - leftW - rightW - 16.0f;

                const bool expanded=scene.large;
                if (!expanded) {
                    ImGui::BeginChild("SceneList", ImVec2(leftW, availH), true);
                    ImGui::TextColored(kAccentInfo, ICON_FA_LAYER_GROUP "  Scene objects");
                    scene.Hierarchy(cart);
                    ImGui::EndChild();
                    ImGui::SameLine();
                }
                ImGui::BeginChild("ScenePreview", ImVec2(expanded ? -1 : centerW, availH), true);
                bool focus=scene.Toolbar(cart);
                const char* mode=scene.mode==scene.Move ? "Move" : scene.mode==scene.Rotate ? "Rotate" : "Scale";
                ImGui::TextColored(kAccentInfo,"%s",mode);
                ImGui::SameLine();
                ImGui::TextDisabled("Drag a handle  |  Right-drag to orbit");
                ImGui::SetItemTooltip("Ctrl+click to select multiple objects. Scroll to zoom. Right mouse + WASD/QE to fly.");
                StudioPreview(renderer);
                scene.Viewport(renderer,cart,sceneCam,dt,focus);
                ImGui::EndChild();

                if (!expanded) {
                    ImGui::SameLine();
                    ImGui::BeginChild("SceneInspector", ImVec2(rightW, availH), true);
                    const int selSceneIdx=scene.primary;
                    if (selSceneIdx >= 0 && selSceneIdx < static_cast<int>(cart.scene.size())) {
                        SceneObject& o = cart.scene[selSceneIdx];
                        ImGui::TextColored(kAccentInfo, ICON_FA_SLIDERS "  Object");
                        ImGui::BeginDisabled(!scene.Editable(selSceneIdx));
                        ImGuiInputTextStdString("Name", o.name);
                        if (ImGui::BeginCombo("Model", o.modelName.c_str())) {
                            for (const auto& m : cart.models) {
                                bool sel = (m.name == o.modelName);
                                if (ImGui::Selectable(m.name.c_str(), sel)) o.modelName = m.name;
                            }
                            ImGui::EndCombo();
                        }
                        ImGuiInputTextStdString("Tag", o.tag);
                        ImGui::Checkbox("Solid", &o.solid);
                        ImGui::DragFloat3("Pos",o.pos,.05f);
                        ImGui::DragFloat3("Rot",o.rot,1.f);
                        ImGui::DragFloat3("Scale",o.scale,.02f,0,30);
                        ImGui::EndDisabled();
                        if (!scene.Editable(selSceneIdx)) ImGui::TextDisabled("Hidden or locked in Studio.");
                    } else {
                        ImGui::TextDisabled("Select a model in the view or list.");
                    }
                    ImGui::Separator();
                    ImGui::Checkbox("Snap",&scene.snap);
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(90);
                    ImGui::DragFloat(scene.mode==scene.Rotate ? "Degrees" : "Step",&scene.steps[scene.mode],
                        scene.mode==scene.Rotate ? 1.f : .01f,.01f,180.f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
                    ImGui::Separator();
                    ImGui::TextColored(kAccentInfo, ICON_FA_SLIDERS "  World & PS1 FX");
                    ImGui::ColorEdit3("Fog Color", cart.fogColor);
                    ImGui::DragFloat("Fog Start", &cart.fogStart, 0.5f, 0.0f, 100.0f);
                    ImGui::DragFloat("Fog End", &cart.fogEnd, 0.5f, 0.0f, 200.0f);
                    ImGui::SliderFloat("PS1 Jitter", &cart.jitterAmount, 0.0f, 2.0f);
                    ImGui::EndChild();
                }
            }
            else if (activeTab == StudioTab::Audio) {
                float leftW = 332.f;
                float rightW = ImGui::GetContentRegionAvail().x - leftW - 8.0f;

                ImGui::BeginChild("AudioImport", ImVec2(leftW, availH), true);
                ImGui::TextColored(kAccentInfo, ICON_FA_FOLDER_OPEN "  Import audio");
                ImGui::Separator();
                ImGui::TextWrapped("Drag & drop .wav/.ogg/.mp3/.flac anywhere onto the window, or enter a path below:");
                ImGui::Spacing();
                ImGui::Text("PC DAC Quality (8-bit Mono):");
                ImGui::RadioButton("8000 Hz (Extra Crispy)", &importSampleRate, 8000);
                ImGui::RadioButton("11025 Hz (Classic 90s PC)", &importSampleRate, 11025);
                ImGui::RadioButton("22050 Hz (Late 90s)", &importSampleRate, 22050);
                ImGui::Spacing();
                ImGui::InputText("File Path", audioPathBuf, sizeof(audioPathBuf));
                if (ImGui::Button("Import Audio File", ImVec2(-1, 0))) {
                    AudioClip clip;
                    std::string err;
                    if (RetroSFX::ImportAudioFile(audioPathBuf, importSampleRate, clip, err)) {
                        cart.audio.push_back(std::move(clip));
                        statusMsg = "Imported crispy audio: " + cart.audio.back().name;
                    } else {
                        statusMsg = "Audio import failed: " + err;
                    }
                }
                if (fs::exists("audio")) {
                    ImGui::Separator();
                    ImGui::TextDisabled("Files in audio/:");
                    for (const auto& entry : fs::directory_iterator("audio")) {
                        std::string ext = entry.path().extension().string();
                        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                        if (ext == ".wav" || ext == ".ogg" || ext == ".mp3" || ext == ".flac") {
                            std::string p = entry.path().generic_string();
                            if (ImGui::SmallButton(("Import " + entry.path().filename().string()).c_str())) {
                                AudioClip clip;
                                std::string err;
                                if (RetroSFX::ImportAudioFile(p, importSampleRate, clip, err)) {
                                    cart.audio.push_back(std::move(clip));
                                    statusMsg = "Imported crispy audio: " + cart.audio.back().name;
                                } else {
                                    statusMsg = "Audio import failed: " + err;
                                }
                            }
                        }
                    }
                }
                ImGui::EndChild();

                ImGui::SameLine();
                ImGui::BeginChild("AudioClips", ImVec2(rightW, availH), true);
                ImGui::TextColored(kAccentInfo, ICON_FA_MUSIC "  Audio clips (%d)", static_cast<int>(cart.audio.size()));
                ImGui::Separator();
                if (cart.audio.empty()) ImGui::TextWrapped("Drop an audio file onto the Studio or choose Import Audio File to add your first clip.");
                for (int i = 0; i < static_cast<int>(cart.audio.size()); ++i) {
                    AudioClip& clip = cart.audio[i];
                    ImGui::PushID(i);
                    if (ImGui::Button("Play")) {
                        sfx.PreviewClip(clip);
                    }
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(160);
                    ImGuiInputTextStdString("##ClipName", clip.name);
                    ImGui::SameLine();
                    ImGui::Checkbox("Auto-Play (Loop)", &clip.autoPlayLoop);
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Delete")) {
                        cart.audio.erase(cart.audio.begin() + i);
                        ImGui::PopID();
                        break;
                    }
                    const float secs = clip.sampleRate > 0 ? static_cast<float>(clip.pcm.size()) / clip.sampleRate : 0.0f;
                    ImGui::TextWrapped("%d Hz  |  8-bit  |  %.2fs  |  sfx(\"%s\")", clip.sampleRate, secs, clip.name.c_str());
                    ImGui::Separator();
                    ImGui::PopID();
                }
                if (cart.audio.empty()) {
                    ImGui::TextWrapped("Built-in presets: sfx(\"jump\"), sfx(\"coin\"), sfx(\"hit\"), sfx(\"shoot\")");
                }
                ImGui::EndChild();
            }
            else if (activeTab == StudioTab::Play) {
                ImGui::BeginChild("PlayViewport", ImVec2(-1, availH), true);
                StudioPreview(renderer);
                ImGui::EndChild();
            }

            // Status footer
            const float footerWidth = ImGui::GetContentRegionAvail().x;
            const bool failed = statusMsg.find("failed") != std::string::npos || statusMsg.find("error") != std::string::npos;
            if (project.warning.empty()) ImGui::TextColored(failed ? kAccentError : Ink(0x83e6bc), "%s", statusMsg.c_str());
            else ImGui::TextColored(kAccentError,"%s",project.warning.c_str());
            if (ImGui::GetItemRectSize().x < footerWidth * .5f) {
                ImGui::SameLine(footerWidth * .55f);
                ImGui::TextDisabled("%s", currentPath.empty() ? "Unsaved project" : fs::path(currentPath).filename().string().c_str());
                ImGui::SetItemTooltip("%s", currentPath.empty() ? "Choose Save to create a cartridge" : currentPath.c_str());
                ImGui::SameLine(footerWidth - 60);
                ImGui::TextDisabled("%d FPS", GetFPS());
            }
        }
        ImGui::End();

        if (showOpenModal) {
            home.Refresh();
            home.search[0] = 0;
            openPath[0] = 0;
            ImGui::OpenPopup("Open project");
            showOpenModal = false;
        }
        if (ImGui::BeginPopupModal("Open project", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::SetNextItemWidth(460);
            bool enter = ImGui::InputTextWithHint("##OpenPath", "Path to a .g3d cartridge", openPath,
                                                 sizeof(openPath), ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::BeginChild("Browse", {460,220}, ImGuiChildFlags_Borders);
            home.List("Cartridges", home.files, selected);
            ImGui::EndChild();
            if ((ImGui::Button("Open") || enter) && *openPath) selected = openPath;
            ImGui::SameLine();
            if (ImGui::Button("Cancel") || !selected.empty()) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        if (home.editing) {
            project.Track(cart,(scene.drag.axis>=0 || models.tools.drag.axis>=0 || animation.rig.tools.drag.axis>=0)
                              ? 0xffffffffu : ImGui::GetActiveID());
            if (shortcuts && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S,false)) {
                if (io.KeyShift) saveAs(); else save();
            }
        }
        if (showPrefs) {
            options=project.settings;
            options.zoom=fontScale;
            ImGui::OpenPopup("Studio preferences");
            showPrefs=false;
        }
        if (ImGui::BeginPopupModal("Studio preferences",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextColored(kAccentInfo,"Project protection");
            ImGui::Checkbox("Autosave a recovery copy",&options.autosave);
            ImGui::BeginDisabled(!options.autosave);
            ImGui::SliderInt("Interval",&options.minutes,1,30,"%d min",ImGuiSliderFlags_AlwaysClamp);
            ImGui::EndDisabled();
            ImGui::TextDisabled("Only Save and Save As update your cartridge.");
            ImGui::Checkbox("Back up previous versions on save",&options.backups);
            ImGui::TextDisabled("Versions stay in .studio/versions until you remove them.");
            ImGui::Separator();
            ImGui::TextColored(kAccentInfo,"Editor defaults");
            ImGui::SliderFloat("Code zoom",&options.zoom,.5f,3.f,"%.2fx",ImGuiSliderFlags_AlwaysClamp);
            ImGui::Checkbox("Show the scene grid",&options.grid);
            if (ImGui::Button("Apply") && project.Preferences(options)) {
                fontScale=options.zoom;
                scene.grid=options.grid;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            if (!project.warning.empty()) ImGui::TextColored(kAccentError,"%s",project.warning.c_str());
            ImGui::EndPopup();
        }
        if (showHistory) {
            dialogError.clear();
            recoveryTab=true;
            copies=project.Copies(true);
            ImGui::OpenPopup("Project history");
            showHistory=false;
        }
        if (ImGui::BeginPopupModal("Project history",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextDisabled("Open a copy as an unsaved project. The original stays untouched.");
            if (ImGui::RadioButton("Recovery copies",recoveryTab)) { recoveryTab=true; copies=project.Copies(true); }
            ImGui::SameLine();
            if (ImGui::RadioButton("Previous versions",!recoveryTab)) { recoveryTab=false; copies=project.Copies(false); }
            ImGui::BeginChild("Saved versions",{580,240},ImGuiChildFlags_Borders);
            if (copies.empty()) ImGui::TextDisabled("No copies in this folder.");
            for (auto& file:copies) {
                std::string label=fs::path(file).stem().string();
                auto split=label.find('_',24);
                if (split!=std::string::npos && label[10]=='_') {
                    std::string date=label.substr(0,19);
                    date[10]=' '; date[13]=date[16]=':';
                    label=date+"     "+label.substr(split+1);
                }
                ImGui::PushID(file.c_str());
                if (ImGui::Selectable(label.c_str())) {
                    if (LoadCartridge(file,pendingCopy,dialogError)) {
                        selected=file;
                        restoring=true;
                    }
                }
                ImGui::SetItemTooltip("%s",file.c_str());
                ImGui::PopID();
            }
            ImGui::EndChild();
            if (!dialogError.empty()) ImGui::TextColored(kAccentError,"%s",dialogError.c_str());
            if (ImGui::Button("Close") || restoring) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        if (requestClose && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup) && !showSaveAsModal && !awaitingSave) {
            closing=true;
            requestClose=false;
        }
        if (!awaitingSave && (closing || starter>=0 || !selected.empty()) && !ImGui::IsPopupOpen("Unsaved changes")) {
            if (!project.dirty) finishAction();
            else {
                runtime.Stop();
                dialogError.clear();
                ImGui::OpenPopup("Unsaved changes");
            }
        }
        if (ImGui::BeginPopupModal("Unsaved changes",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Save changes to %s before %s?",cart.title.c_str(),closing ? "closing" : "switching projects");
            if (ImGui::Button("Save")) {
                if (currentPath.empty()) {
                    awaitingSave=true;
                    saveAs();
                    ImGui::CloseCurrentPopup();
                } else if (saveProject(currentPath)) {
                    ImGui::CloseCurrentPopup();
                    finishAction();
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Save As...")) {
                awaitingSave=true;
                saveAs();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Discard")) {
                ImGui::CloseCurrentPopup();
                finishAction();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) {
                cancelAction();
                requestClose=false;
                ImGui::CloseCurrentPopup();
            }
            if (!dialogError.empty()) ImGui::TextColored(kAccentError,"%s",dialogError.c_str());
            ImGui::EndPopup();
        }

        if (showSaveAsModal) {
            ImGui::OpenPopup("Save Cartridge As");
            showSaveAsModal = false;
        }
        if (ImGui::BeginPopupModal("Save Cartridge As", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::SetNextItemWidth(460);
            if (ImGui::InputText("Path (.g3d)", pathBuf, sizeof(pathBuf))) dialogError.clear();
            bool saved = false;
            if (ImGui::Button("Save")) {
                std::error_code ec;
                if (!studio::IsCartridge(pathBuf)) dialogError = "Use a .g3d filename.";
                else if (fs::exists(pathBuf, ec)) ImGui::OpenPopup("Replace cartridge?");
                else if (ec) dialogError = "Could not check the destination: " + ec.message();
                else saved=saveProject(pathBuf);
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) {
                if (awaitingSave) cancelAction();
                ImGui::CloseCurrentPopup();
            }
            if (!dialogError.empty()) ImGui::TextColored(kAccentError, "%s", dialogError.c_str());
            if (ImGui::BeginPopupModal("Replace cartridge?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextUnformatted("This file already exists. Overwrite it?");
                if (ImGui::Button("Overwrite")) {
                    saved = saveProject(pathBuf,true);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            if (saved) {
                ImGui::CloseCurrentPopup();
                if (awaitingSave) finishAction();
            }
            ImGui::EndPopup();
        }

        if (!quit && home.editing) {
            if (project.Tick(cart,GetTime())) statusMsg="Recovery copy saved.";
            static std::string previousTitle;
            std::string title=(project.dirty ? "* " : "")+cart.title+" - GAVINS ENGINE";
            if (title!=previousTitle) { SetWindowTitle(title.c_str()); previousTitle=title; }
        }
        // Export Standalone Exe Modal
        if (showExportModal) {
            ImGui::OpenPopup("Export Standalone Game");
            showExportModal = false;
        }
        if (ImGui::BeginPopupModal("Export Standalone Game", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Bundles your code, models, audio, and scene into a standalone .exe:");
            ImGui::InputText("Output (.exe)", exportBuf, sizeof(exportBuf));
            ImGui::Separator();
            ImGui::Checkbox("Export for Steam (Steamworks SDK)", &exportForSteam);
            if (exportForSteam) {
                int appId = static_cast<int>(cart.steamAppId);
                if (ImGui::InputInt("Steam App ID", &appId)) {
                    if (appId < 0) appId = 0;
                    cart.steamAppId = static_cast<uint32_t>(appId);
                }
                ImGui::Checkbox("Write steam_appid.txt (for local Steam testing)", &exportWriteAppIdTxt);
                ImGui::TextDisabled("Copies steam_api64.dll next to your .exe. Use 480 for Spacewar testing.");
            }
            ImGui::Separator();
            if (ImGui::Button("Export")) {
                std::string err;
                if (ExportStandaloneExe(exportBuf, cart, exportForSteam, exportWriteAppIdTxt, err)) {
                    statusMsg = std::string("Exported: ") + exportBuf + (exportForSteam ? " (Steam-ready)" : "");
                } else {
                    statusMsg = "Export failed: " + err;
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        rlImGuiEnd();
        EndDrawing();
    }

    runtime.Stop();
    models.ClearThumbs();
    for (auto& item : home.templates) UnloadTexture(item.preview);
    rlImGuiShutdown();
    sfx.Shutdown();
    renderer.Shutdown();
    CloseWindow();
    return 0;
}
