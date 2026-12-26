#pragma once
#include "model_editor.hpp"
#include "motion.hpp"

namespace studio {
struct AnimationEditor {
    ModelEditor rig;
    int model=0, clipIndex=0, held=-1;
    float frame=0, speed=1;
    bool playing=false;
    std::optional<MotionClip> beforeDrag;
    std::optional<PartKey> clipboard;

    void Choose(const Cartridge& cart,int which,int clip=0) {
        model=std::clamp(which,0,std::max(0,int(cart.models.size())-1));
        clipIndex=clip;
        rig.Select(cart,model);
        playing=false; frame=0; held=-1; beforeDrag.reset();
    }
    MotionClip* Current(ModelDef& m) {
        if (m.clips.empty()) return nullptr;
        clipIndex=std::clamp(clipIndex,0,int(m.clips.size())-1);
        return &m.clips[clipIndex];
    }
    void Sync(const Cartridge& cart) {
        if (cart.models.empty()) return;
        if (model>=int(cart.models.size()) || rig.tools.flags.size()!=cart.models[model].primitives.size())
            Choose(cart,model,clipIndex);
        auto& clips=cart.models[model].clips;
        if (clipIndex>=int(clips.size())) {clipIndex=0; frame=0; playing=false;}
        if (!clips.empty()) frame=std::min(frame,float(clips[clipIndex].frames));
    }
    void Seek(int f,const MotionClip& c) {
        playing=false;
        frame=float(std::clamp(f,0,c.frames));
    }
    int Tick() const {return int(std::round(frame));}
    void Toggle(const MotionClip& c) {
        if (!playing && frame>=c.frames) frame=0;
        playing=!playing;
        if (!playing) Seek(Tick(),c);
    }
    void Render(Cartridge& cart,PS1Renderer& renderer,float dt) {
        Sync(cart);
        const float bg[]={.065f,.064f,.113f};
        renderer.BeginFrame(bg,900,950,0);
        BeginMode3D(rig.camera.ToCamera3D());
        if (!cart.models.empty()) {
            auto& m=cart.models[model];
            auto* c=Current(m);
            if (c && playing) playing=motion::Advance(frame,dt,speed,*c,c->loop);
            renderer.DrawModelDef(m,{},{},{1,1,1},c,frame);
        }
        for (int j=-8;j<=8;++j) {
            Color ink{120,130,175,75};
            DrawLine3D({j*.5f,0,-4},{j*.5f,0,4},ink);
            DrawLine3D({-4,0,j*.5f},{4,0,j*.5f},ink);
        }
        EndMode3D(); renderer.EndFrame();
    }
    void NewClip(ModelDef& m,bool duplicate) {
        MotionClip clip;
        if (duplicate && Current(m)) clip=*Current(m);
        const std::string base=duplicate?clip.name+"_copy":"motion";
        clip.name=base;
        for (int n=2;motion::Find(m,clip.name);++n) clip.name=base+"_"+std::to_string(n);
        clip.tracks.resize(m.primitives.size());
        if (!duplicate) for (auto& track:clip.tracks) track.push_back({});
        m.clips.push_back(std::move(clip));
        clipIndex=int(m.clips.size())-1;
        Seek(0,m.clips.back());
    }
    static int KeyAt(const std::vector<PartKey>& track,int f) {
        for (int i=0;i<int(track.size());++i) if (track[i].frame==f) return i;
        return -1;
    }
    void Library(Cartridge& cart) {
        ImGui::TextColored({.5f,.9f,1,1},ICON_FA_CUBE "  Model");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##model",cart.models[model].name.c_str())) {
            for (int i=0;i<int(cart.models.size());++i)
                if (ImGui::Selectable(cart.models[i].name.c_str(),i==model)) Choose(cart,i);
            ImGui::EndCombo();
        }
        auto& m=cart.models[model];
        ImGui::Separator();
        ImGui::TextColored({.5f,.9f,1,1},ICON_FA_FILM "  Clips");
        if (ImGui::SmallButton("+ New")) NewClip(m,false);
        ImGui::SameLine();
        ImGui::BeginDisabled(m.clips.empty());
        if (ImGui::SmallButton("Dup")) NewClip(m,true);
        ImGui::SameLine();
        if (ImGui::SmallButton("Delete")) {
            m.clips.erase(m.clips.begin()+clipIndex);
            clipIndex=std::max(0,clipIndex-1); frame=0; playing=false;
        }
        ImGui::EndDisabled();
        if (m.clips.empty()) ImGui::TextWrapped("Create a clip to start posing this model.");
        for (int i=0;i<int(m.clips.size());++i) {
            ImGui::PushID(i);
            if (ImGui::Selectable(m.clips[i].name.c_str(),i==clipIndex)) {
                clipIndex=i; Seek(0,m.clips[i]);
            }
            ImGui::PopID();
        }
    }
    void Inspector(ModelDef& m,MotionClip& c) {
        ImGui::TextColored({.5f,.9f,1,1},ICON_FA_SLIDERS "  Clip settings");
        char name[128];
        std::snprintf(name,sizeof(name),"%s",c.name.c_str());
        if (ImGui::InputText("Name",name,sizeof(name)) && *name && !motion::Find(m,name)) c.name=name;
        ImGui::SetItemTooltip("Clip names are unique per model. Update Lua strings after renaming.");
        int end=1;
        for (const auto& t:c.tracks) if (!t.empty()) end=std::max(end,t.back().frame);
        ImGui::SetNextItemWidth(72);
        if (ImGui::DragInt("End",&c.frames,1,end,3600,"%d",ImGuiSliderFlags_AlwaysClamp))
            frame=std::min(frame,float(c.frames));
        ImGui::SetItemTooltip("Last frame. Move or delete later keys before shortening a clip.");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(64);
        ImGui::DragInt("FPS",&c.fps,.25f,1,120,"%d",ImGuiSliderFlags_AlwaysClamp);
        const char* modes[]={"Linear","Smooth","Hold"};
        ImGui::SetNextItemWidth(117);
        ImGui::Combo("##Curve",&c.easing,modes,3);
        ImGui::SameLine();
        ImGui::Checkbox("Loop",&c.loop);
        ImGui::Separator();
        int part=rig.tools.primary;
        if (part<0) { ImGui::TextWrapped("Choose a part in the timeline or preview."); return; }
        ImGui::TextColored({.5f,.9f,1,1},ICON_FA_DIAMOND "  %s  /  %d",m.primitives[part].name.c_str(),Tick());
        auto& track=c.tracks[part];
        PartKey key=motion::Sample(c,part,Tick());
        key.frame=Tick();
        ImGui::BeginDisabled(playing);
        bool edit=ImGui::DragFloat3("Offset",key.offset.data(),.01f,0,0,"%.2f");
        edit|=ImGui::DragFloat3("Rotate",key.angles.data(),1,0,0,"%.1f");
        edit|=ImGui::DragFloat3("Scale",key.stretch.data(),.01f,.001f,500,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::SmallButton("+ Key") || edit) motion::Put(track,key);
        ImGui::SameLine();
        if (ImGui::SmallButton("Copy")) clipboard=key;
        ImGui::SameLine();
        ImGui::BeginDisabled(!clipboard);
        if (ImGui::SmallButton("Paste")) {
            auto paste=*clipboard; paste.frame=Tick(); motion::Put(track,paste);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        int at=KeyAt(track,Tick());
        ImGui::BeginDisabled(at<0);
        if (ImGui::SmallButton("Remove")) track.erase(track.begin()+at);
        ImGui::EndDisabled();
        if (ImGui::SmallButton("Key base pose")) { PartKey base; base.frame=Tick(); motion::Put(track,base); }
        ImGui::EndDisabled();
    }
    void Pose(const ModelDef& model,MotionClip& c,PS1Renderer& renderer) {
        ModelDef posed;
        posed.primitives=model.primitives;
        for (size_t i=0;i<posed.primitives.size();++i) motion::Apply(posed.primitives[i],motion::Sample(c,i,frame));
        auto old=posed.primitives;
        auto& tools=rig.tools;
        bool dragging=tools.drag.axis>=0;
        rig.Manipulate(posed,renderer);
        if (!dragging && tools.drag.axis>=0) beforeDrag=c;
        if (dragging && ImGui::IsKeyPressed(ImGuiKey_Escape,false) && beforeDrag) {
            c=std::move(*beforeDrag); beforeDrag.reset(); return;
        }
        if (tools.drag.axis<0) beforeDrag.reset();
        for (size_t i=0;i<posed.primitives.size();++i) {
            auto& base=model.primitives[i];
            auto& p=posed.primitives[i];
            if (Vector3Equals(tools.Vec(p.pos),tools.Vec(old[i].pos)) &&
                Vector3Equals(tools.Vec(p.rot),tools.Vec(old[i].rot)) &&
                Vector3Equals(tools.Vec(p.scale),tools.Vec(old[i].scale))) continue;
            PartKey k; k.frame=Tick();
            for (int a=0;a<3;++a) {
                k.offset[a]=p.pos[a]-base.pos[a];
                k.angles[a]=p.rot[a]-base.rot[a];
                if (base.scale[a]!=0) k.stretch[a]=p.scale[a]/base.scale[a];
            }
            motion::Put(c.tracks[i],k);
        }
    }
    void Timeline(ModelDef& m,MotionClip& c) {
        bool keys=!ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup)
            && rig.tools.drag.axis<0;
        if (ImGui::Button(ICON_FA_BACKWARD_FAST)) Seek(0,c);
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_BACKWARD_STEP) || (keys && ImGui::IsKeyPressed(ImGuiKey_LeftArrow))) Seek(Tick()-1,c);
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button,IM_COL32(85,66,153,255));
        if (ImGui::Button(playing?ICON_FA_PAUSE "  Pause":ICON_FA_PLAY "  Preview",{98,0}) ||
            (keys && ImGui::IsKeyPressed(ImGuiKey_Space,false))) Toggle(c);
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip("Preview / pause (Space)");
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_FORWARD_STEP) || (keys && ImGui::IsKeyPressed(ImGuiKey_RightArrow))) Seek(Tick()+1,c);
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_FORWARD_FAST)) Seek(c.frames,c);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90);
        ImGui::SliderFloat("Speed",&speed,.1f,3,"%.2fx",ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Preview speed. In Lua use set_animation_speed(id, speed).");
        ImGui::SameLine();
        int target=Tick();
        ImGui::SetNextItemWidth(64);
        if (ImGui::DragInt("##frame",&target,1,0,c.frames,"%d",ImGuiSliderFlags_AlwaysClamp)) Seek(target,c);
        ImGui::SetItemTooltip("Current frame. Ctrl+click for an exact frame.");
        ImGui::SameLine();
        ImGui::TextColored({.5f,.9f,1,1},"/ %d     %.2f s",c.frames,frame/c.fps);
        ImGui::SameLine();
        ImGui::TextDisabled("  Drag keys to retime");
        ImGui::BeginChild("Tracks");
        float width=ImGui::GetContentRegionAvail().x;
        float label=144, span=width-label-22;
        float row=24;
        auto* d=ImGui::GetWindowDrawList();
        int stride=1;
        while (span*stride/c.frames<43) stride+=stride<5?1:5;
        for (int i=-1;i<int(c.tracks.size());++i) {
            ImGui::PushID(i);
            auto p=ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton("##row",{width,row},ImGuiButtonFlags_MouseButtonLeft);
            ImVec2 mouse=ImGui::GetMousePos();
            float start=p.x+label;
            int f=int(std::round(std::clamp((mouse.x-start)/span,0.f,1.f)*c.frames));
            auto x=[&](float tick){return start+tick*span/c.frames;};
            if (ImGui::IsItemActivated()) {
                held=-1;
                if (i>=0) {
                    rig.tools.Select(i);
                    float distance=7;
                    for (auto& k:c.tracks[i]) if (fabsf(x(k.frame)-mouse.x)<distance) {
                        held=k.frame; distance=fabsf(x(k.frame)-mouse.x);
                    }
                }
                if (mouse.x>=start-7) Seek(held>=0 ? held : f,c);
                if (i>=0 && mouse.x>=start-7 && ImGui::IsMouseDoubleClicked(0)) {
                    PartKey k=motion::Sample(c,i,frame); k.frame=Tick(); motion::Put(c.tracks[i],k);
                }
            }
            if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0,2.f)) {
                if (held>=0 && i>=0) {
                    auto& t=c.tracks[i];
                    int at=KeyAt(t,held);
                    if (at>=0 && KeyAt(t,f)<0) {
                        PartKey key=t[at]; t.erase(t.begin()+at); key.frame=f;
                        motion::Put(t,key); held=f;
                    }
                    Seek(held,c);
                } else Seek(f,c);
            }
            bool selected=i>=0 && rig.tools.flags[i].selected;
            d->AddRectFilled(p,{p.x+width,p.y+row},selected ? IM_COL32(56,49,88,255) :
                i%2==0 ? IM_COL32(36,36,52,255) : IM_COL32(28,28,42,255),3);
            d->PushClipRect(p,{start-10,p.y+row},true);
            d->AddText({p.x+8,p.y+4},selected ? IM_COL32_WHITE : IM_COL32(184,186,208,255),
                i<0?"PARTS":m.primitives[i].name.c_str());
            d->PopClipRect();
            for (int tick=0;tick<=c.frames;tick+=stride) {
                float xx=x(tick);
                if (i<0) d->AddText({xx-4,p.y+4},IM_COL32(171,171,195,255),TextFormat("%d",tick));
                else d->AddLine({xx,p.y},{xx,p.y+row},IM_COL32(73,73,96,150));
            }
            if (i>=0) for (auto& k:c.tracks[i]) {
                float xx=x(k.frame), y=p.y+row*.5f;
                d->AddQuadFilled({xx,y-6},{xx+6,y},{xx,y+6},{xx-6,y},
                    selected ? IM_COL32(255,205,103,255) : IM_COL32(166,146,255,255));
            }
            float head=x(frame);
            d->AddLine({head,p.y},{head,p.y+row},IM_COL32(88,225,246,255),2);
            ImGui::PopID();
        }
        ImGui::EndChild();
    }

    void Draw(Cartridge& cart,PS1Renderer& renderer,float height) {
        if (cart.models.empty()) { ImGui::TextDisabled("Add a model in Models first."); return; }
        Sync(cart);
        float width=ImGui::GetContentRegionAvail().x;
        float bottom=std::clamp(height*.38f,164.f,285.f);
        float top=height-bottom-8;
        float left=std::clamp(width*.18f,192.f,270.f);
        float right=std::clamp(width*.26f,300.f,375.f);
        ImGui::BeginChild("AnimationLibrary",{left,top},ImGuiChildFlags_Borders);
        Library(cart);
        ImGui::EndChild();
        auto& m=cart.models[model];
        auto* c=Current(m);
        ImGui::SameLine();
        ImGui::BeginChild("PosePreview",{width-left-right-16,top},ImGuiChildFlags_Borders);
        auto& tools=rig.tools;
        const char* names[]={"Move","Rotate","Scale"};
        for (int i=0;i<3;++i) {
            if (i) ImGui::SameLine();
            bool on=tools.mode==i;
            if (on) ImGui::PushStyleColor(ImGuiCol_Button,IM_COL32(85,66,153,255));
            if (ImGui::Button(names[i]) || rig.Key(i==0?ImGuiKey_W:i==1?ImGuiKey_E:ImGuiKey_R))
                tools.mode=SceneEditor::Mode(i);
            if (on) ImGui::PopStyleColor();
        }
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_CROSSHAIRS) || rig.Key(ImGuiKey_F)) rig.camera.Frame(m);
        ImGui::SetItemTooltip("Frame model (F)");
        if (width>1050) {
            ImGui::SameLine();
            ImGui::TextDisabled(playing ? "Previewing" : "Pose edits add keys");
        }
        rig.Preview(renderer,ImGui::GetContentRegionAvail().y);
        if (c && !playing) Pose(m,*c,renderer);
        else if (ImGui::IsItemHovered()) rig.camera.HandleMouse(true,false,0);
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("ClipInspector",{right,top},ImGuiChildFlags_Borders);
        if (c) Inspector(m,*c);
        else ImGui::TextWrapped("Choose + New to animate this model. The first key captures its base pose.");
        ImGui::EndChild();
        ImGui::BeginChild("Timeline",{0,bottom},ImGuiChildFlags_Borders);
        if (c) {
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{6,2});
            Timeline(m,*c);
            ImGui::PopStyleVar();
        } else ImGui::TextDisabled("Select or create a clip to show its timeline.");
        ImGui::EndChild();
    }
};
} // namespace studio
