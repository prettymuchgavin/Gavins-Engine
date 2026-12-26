#pragma once
#include "pixel_editor.hpp"
#include "scene_editor.hpp"
#include "project.hpp"
#include "imgui_internal.h"
#include "rlgl.h"
#include <optional>
#include <cstdio>

namespace studio {
struct ModelCamera {
    int view=0;
    Vector3 target{0,.5f,0};
    float yaw=.6f,pitch=.4f,dist=4;
    void Frame(const ModelDef& m) {
        auto box=PS1Renderer::ComputeModelLocalAABB(m);
        target=Vector3Scale(Vector3Add(box.min,box.max),.5f);
        dist=std::clamp(Vector3Distance(box.min,box.max)*1.32f,.4f,500.f);
    }
    Camera3D ToCamera3D() const {
        Vector3 dir{cosf(pitch)*sinf(yaw),sinf(pitch),cosf(pitch)*cosf(yaw)};
        if (view==1) dir={0,0,1};
        if (view==2) dir={1,0,0};
        if (view==3) dir={0,1,0};
        return {Vector3Add(target,Vector3Scale(dir,view ? std::max(50.f,dist) : dist)),target,
            view==3 ? Vector3{0,0,-1} : Vector3{0,1,0},view ? dist : 50.f,
            view ? CAMERA_ORTHOGRAPHIC : CAMERA_PERSPECTIVE};
    }
    void HandleMouse(bool,bool,float) {
        Vector2 d=GetMouseDelta();
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            view=0;
            yaw-=d.x*.01f;
            pitch=std::clamp(pitch+d.y*.01f,-1.54f,1.54f);
        }
        if (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
            auto cam=ToCamera3D();
            auto f=Vector3Normalize(Vector3Subtract(target,cam.position));
            auto r=Vector3Normalize(Vector3CrossProduct(f,cam.up));
            auto u=Vector3CrossProduct(r,f);
            target=Vector3Add(target,Vector3Scale(Vector3Subtract(Vector3Scale(u,d.y),Vector3Scale(r,d.x)),dist*.002f));
        }
        dist=std::clamp(dist*powf(.87f,GetMouseWheelMove()),.25f,500.f);
    }
};

struct ModelEditor {
    ModelCamera camera;
    PixelEditor pixels;
    SceneEditor tools;
    int model=0;
    bool painting=false, wire=false;
    std::optional<ModelPrimitive> clipboard;
    struct Thumb { Texture2D image{}; ImGuiID hash=0; };
    std::vector<Thumb> thumbs;
    char path[1024]{};
    std::string message;
    std::vector<ModelDef> library;
    int fileAction=0;
    ImGuiTextFilter filter;

    void ClearThumbs() {
        for (auto& t:thumbs) if (t.image.id) UnloadTexture(t.image);
        thumbs.clear();
    }
    void Select(const Cartridge& cart,int i,bool frame=true) {
        model=std::clamp(i,0,std::max(0,int(cart.models.size())-1));
        tools.Reset(cart.models.empty()?0:cart.models[model].primitives.size());
        if (frame && !cart.models.empty()) camera.Frame(cart.models[model]);
        pixels.last=-1;
    }
    static std::string Unique(const Cartridge& cart,std::string base) {
        if (base.empty()) base="model";
        std::string name=base;
        for (int i=2;std::any_of(cart.models.begin(),cart.models.end(),
            [&](const ModelDef& m){return m.name==name;});++i) name=base+"_"+std::to_string(i);
        return name;
    }
    void Add(Cartridge& cart,ModelDef m) {
        m.name=Unique(cart,m.name);
        cart.models.push_back(std::move(m));
        filter.Clear();
        Select(cart,int(cart.models.size())-1);
    }
    bool Rename(Cartridge& cart,PS1Renderer& renderer,const std::string& name) {
        auto& m=cart.models[model];
        if (name==m.name) return true;
        if (name.empty() || Unique(cart,name)!=name) return false;
        for (auto& o:cart.scene) if (o.modelName==m.name) o.modelName=name;
        renderer.InvalidateModelTexture(m.name);
        m.name=name;
        return true;
    }
    void Append(ModelDef& m,ModelPrimitive p) {
        std::string base=p.name;
        for (int i=2;std::any_of(m.primitives.begin(),m.primitives.end(),
            [&](const ModelPrimitive& a){return a.name==p.name;});++i) p.name=base+"_"+std::to_string(i);
        m.primitives.push_back(std::move(p));
        for (auto& clip:m.clips) clip.tracks.resize(m.primitives.size());
        tools.Reset(m.primitives.size());
        tools.Select(int(m.primitives.size())-1);
        tools.reveal=true;
    }
    static ModelPrimitive Mirror(ModelPrimitive p) {
        p.name+="_mirror";
        p.pos[0]=-p.pos[0];
        p.rot[1]=-p.rot[1]; p.rot[2]=-p.rot[2];
        return p;
    }

    // Build thumbnails outside the ImGui frame, at most one GPU readback per frame.
    void Thumbnails(const Cartridge& cart,PS1Renderer& renderer) {
        if (thumbs.size()>cart.models.size()) ClearThumbs();
        thumbs.resize(cart.models.size());
        for (size_t i=0;i<cart.models.size();++i) {
            const auto& m=cart.models[i];
            ImGuiID hash=ImHashStr(m.name.c_str());
            if (m.useTexture) hash=ImHashData(m.pixels.data(),m.pixels.size(),hash);
            for (auto& p:m.primitives) {
                hash=ImHashData(&p.type,sizeof(p.type),hash);
                hash=ImHashData(p.pos,sizeof(p.pos),hash);
                hash=ImHashData(p.rot,sizeof(p.rot),hash);
                hash=ImHashData(p.scale,sizeof(p.scale),hash);
                hash=ImHashData(p.color,sizeof(p.color),hash);
            }
            auto& t=thumbs[i];
            if (t.image.id && t.hash==hash) continue;
            if (t.image.id) UnloadTexture(t.image);
            ModelCamera cam; cam.Frame(m);
            const float bg[]={.085f,.085f,.145f};
            renderer.BeginFrame(bg,900,950,0);
            BeginMode3D(cam.ToCamera3D());
            renderer.DrawModelDef(m,{},{},{1,1,1});
            EndMode3D(); renderer.EndFrame();
            Image img=LoadImageFromTexture(renderer.GetTarget().texture);
            ImageResize(&img,96,72);
            t={LoadTextureFromImage(img),hash};
            UnloadImage(img);
            break;
        }
    }
    void Render(const Cartridge& cart,PS1Renderer& renderer) {
        Thumbnails(cart,renderer);
        const float bg[]={.065f,.064f,.113f};
        renderer.BeginFrame(bg,900,950,0);
        BeginMode3D(camera.ToCamera3D());
        if (!cart.models.empty()) {
            const auto& m=cart.models[model];
            if (wire && !painting) rlEnableWireMode();
            renderer.DrawModelDef(m,{},{},{1,1,1});
            if (wire && !painting) rlDisableWireMode();
            if (!painting) for (int i=0;i<int(m.primitives.size());++i) {
                if (!tools.flags[i].selected) continue;
                auto& p=m.primitives[i];
                Matrix r=MatrixRotateXYZ(Vector3Scale(tools.Vec(p.rot),DEG2RAD));
                Vector3 corners[8];
                for (int k=0;k<8;++k) {
                    Vector3 q{k&1?.5f:-.5f,k&2?.5f:-.5f,k&4?.5f:-.5f};
                    corners[k]=Vector3Add(tools.Vec(p.pos),Vector3Transform(Vector3Multiply(q,tools.Vec(p.scale)),r));
                }
                for (int k=0;k<8;++k) for (int bit:{1,2,4}) if (!(k&bit))
                    DrawLine3D(corners[k],corners[k|bit],i==tools.primary ? SKYBLUE : VIOLET);
            }
        }
        if (tools.grid && !painting) for (int j=-8;j<=8;++j) {
            Color c{120,130,175,90};
            DrawLine3D({j*.5f,0,-4},{j*.5f,0,4},c);
            DrawLine3D({-4,0,j*.5f},{4,0,j*.5f},c);
        }
        EndMode3D(); renderer.EndFrame();
    }

    // A part is a transformed instance of one unit mesh. Use the same picking,
    // axis constraints, rotation math and drag cancellation as the Scene tab.
    void Manipulate(ModelDef& m,PS1Renderer& renderer) {
        Cartridge parts;
        for (int i=0;i<4;++i) {
            ModelDef unit;
            unit.name=std::to_string(i);
            unit.primitives.emplace_back();
            unit.primitives.front().type=PrimitiveType(i);
            parts.models.push_back(std::move(unit));
        }
        for (auto& p:m.primitives) {
            SceneObject o;
            o.modelName=std::to_string(int(p.type));
            tools.Set(o.pos,tools.Vec(p.pos)); tools.Set(o.rot,tools.Vec(p.rot)); tools.Set(o.scale,tools.Vec(p.scale));
            parts.scene.push_back(std::move(o));
        }
        tools.Viewport(renderer,parts,camera,0,false);
        for (size_t i=0;i<m.primitives.size();++i) {
            auto& p=m.primitives[i]; auto& o=parts.scene[i];
            tools.Set(p.pos,tools.Vec(o.pos)); tools.Set(p.rot,tools.Vec(o.rot)); tools.Set(p.scale,tools.Vec(o.scale));
        }
    }

    void FileButton(const char* label,int action,const ModelDef* m) {
        if (!ImGui::SmallButton(label)) return;
        fileAction=action;
        message.clear(); library.clear();
        std::string name;
        if (m) for (unsigned char c:m->name) name+=std::isalnum(c)?char(c):'_';
        std::string file=action%2==0 ? "exports/"+name+(action==2?".g3d":".png") : "";
        std::snprintf(path,sizeof(path),"%s",file.c_str());
    }
    void FileDialog(Cartridge& cart,PS1Renderer& renderer) {
        if (fileAction>0) {
            fileAction=-fileAction;
            ImGui::OpenPopup("Asset files");
        }
        if (!ImGui::BeginPopupModal("Asset files",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) return;
        const char* labels[]={"","Import model from a .g3d cartridge","Export editable model as .g3d",
            "Load PNG and resize to 16 x 16","Export texture as 16 x 16 PNG"};
        int action=-fileAction;
        ImGui::TextUnformatted(labels[action]);
        ImGui::SetNextItemWidth(480);
        if (ImGui::InputTextWithHint("##file","File path",path,sizeof(path))) library.clear();
        if (ImGui::Button(action%2 ? "Load" : "Export")) {
            message.clear();
            namespace fs=std::filesystem;
            std::error_code ec;
            fs::path file(path);
            if (!*path) message="Enter a file path.";
            else if (action==1) {
                Cartridge loaded;
                if (LoadCartridge(path,loaded,message)) {
                    library=std::move(loaded.models);
                    if (library.empty()) message="No models found.";
                }
            } else if (action==3) {
                if (!IsFileExtension(path,".png") || !FileExists(path)) message="Choose an existing PNG.";
                else {
                    Image img=LoadImage(path);
                    if (img.data) {
                        ImageResizeNN(&img,16,16);
                        ImageFormat(&img,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
                        auto& m=cart.models[model];
                        std::memcpy(m.pixels.data(),img.data,1024);
                        UnloadImage(img);
                        m.useTexture=true;
                        renderer.InvalidateModelTexture(m.name);
                        ImGui::CloseCurrentPopup();
                    } else message="Cannot read this PNG.";
                }
            } else if (fs::exists(file,ec) || ec) message="Choose a new filename. Existing files are protected.";
            else if (action==2 && file.extension()==".g3d") {
                Cartridge one;
                one.title=cart.models[model].name;
                one.models.push_back(cart.models[model]);
                Project store;
                store.Begin(one,"",0);
                if (store.Save(one,path,false,message)) message="Model exported.";
            } else if (action==4 && file.extension()==".png") {
                if (!file.parent_path().empty()) fs::create_directories(file.parent_path(),ec);
                Image img{cart.models[model].pixels.data(),16,16,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
                message=!ec && ExportImage(img,path) ? "PNG exported." : "PNG export failed.";
            } else message="Check the file extension.";
        }
        ImGui::SameLine();
        if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
        if (!message.empty()) ImGui::TextWrapped("%s",message.c_str());
        if (!library.empty()) {
            ImGui::BeginChild("Import list",{480,180},ImGuiChildFlags_Borders);
            int chosen=-1;
            for (int i=0;i<int(library.size());++i) {
                ImGui::PushID(i);
                if (ImGui::Selectable(library[i].name.c_str())) chosen=i;
                ImGui::PopID();
            }
            ImGui::EndChild();
            if (chosen>=0) {
                Add(cart,library[chosen]);
                library.clear();
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    void Library(Cartridge& cart,PS1Renderer& renderer) {
        ImGui::TextColored({.5f,.9f,1,1},ICON_FA_CUBES "  Models   %d",int(cart.models.size()));
        ImGui::SetNextItemWidth(-1);
        filter.DrawWithHint("##models",ICON_FA_MAGNIFYING_GLASS "  Search models");
        if (ImGui::SmallButton("+ New")) {
            ModelDef m;
            m.name="model";
            m.primitives.push_back({"box",PrimitiveType::Box,{0,.5f,0}});
            Add(cart,std::move(m));
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Dup") && !cart.models.empty()) {
            ModelDef copy=cart.models[model];
            copy.name+="_copy";
            Add(cart,std::move(copy));
        }
        ImGui::SameLine();
        bool used=std::any_of(cart.scene.begin(),cart.scene.end(),[&](const auto& o){
            return !cart.models.empty() && o.modelName==cart.models[model].name;
        });
        ImGui::BeginDisabled(used || cart.models.size()<=1);
        if (ImGui::SmallButton("Delete")) {
            renderer.InvalidateModelTexture(cart.models[model].name);
            cart.models.erase(cart.models.begin()+model);
            Select(cart,model);
        }
        ImGui::EndDisabled();
        if (used && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Reassign scene objects before deleting this model.");
        FileButton(ICON_FA_FILE_IMPORT " Import",1,nullptr);
        if (!cart.models.empty()) {
            ImGui::SameLine();
            FileButton(ICON_FA_FILE_EXPORT " Export",2,&cart.models[model]);
        }
        ImGui::Separator();
        ImGui::BeginChild("Gallery");
        for (int i=0;i<int(cart.models.size());++i) {
            const auto& m=cart.models[i];
            if (!filter.PassFilter(m.name.c_str())) continue;
            ImGui::PushID(i);
            ImVec2 p=ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##model",i==model,0,{0,48})) Select(cart,i);
            ImGui::SetItemTooltip("%s",m.name.c_str());
            auto* d=ImGui::GetWindowDrawList();
            if (i<int(thumbs.size()) && thumbs[i].image.id)
                d->AddImage(static_cast<ImTextureID>(thumbs[i].image.id),{p.x+3,p.y+3},{p.x+59,p.y+45},{0,1},{1,0});
            d->AddText({p.x+66,p.y+5},IM_COL32_WHITE,m.name.c_str());
            d->AddText({p.x+66,p.y+26},IM_COL32(170,175,200,255),
                TextFormat("%d part%s",int(m.primitives.size()),m.primitives.size()==1?"":"s"));
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    bool Key(ImGuiKey key,bool ctrl=false) const {
        return !ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup) &&
            tools.drag.axis<0 && ImGui::GetIO().KeyCtrl==ctrl && ImGui::IsKeyPressed(key,false);
    }
    void Toolbar(ModelDef& m) {
        const char* icons[]={ICON_FA_UP_DOWN_LEFT_RIGHT,ICON_FA_ROTATE,ICON_FA_VECTOR_SQUARE};
        const char* names[]={"Move (W)","Rotate (E)","Scale (R)"};
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{4,6});
        bool wide=ImGui::GetContentRegionAvail().x>445;
        auto toggle=[](const char* label,bool active,const char* tip) {
            if (active) ImGui::PushStyleColor(ImGuiCol_Button,IM_COL32(92,72,161,255));
            bool hit=ImGui::Button(label,{std::max(31.f,ImGui::CalcTextSize(label).x+18),28});
            if (active) ImGui::PopStyleColor();
            ImGui::SetItemTooltip("%s",tip);
            return hit;
        };
        for (int i=0;i<3;++i) {
            std::string label=icons[i];
            if (wide) label+=i==0?"  Move":i==1?"  Rotate":"  Scale";
            if (toggle(label.c_str(),tools.mode==i,names[i]) ||
                Key(i==0?ImGuiKey_W:i==1?ImGuiKey_E:ImGuiKey_R)) tools.mode=SceneEditor::Mode(i);
            ImGui::SameLine();
        }
        if (toggle(ICON_FA_MAGNET,tools.snap,"Snap transforms")) tools.snap=!tools.snap;
        ImGui::SameLine();
        if (toggle(ICON_FA_BORDER_ALL,tools.grid,"Grid (G)") || Key(ImGuiKey_G)) tools.grid=!tools.grid;
        ImGui::SameLine();
        if (toggle(ICON_FA_DRAW_POLYGON,wire,"Wireframe")) wire=!wire;
        ImGui::SameLine();
        if (toggle(ICON_FA_CROSSHAIRS,false,"Frame model (F)") || Key(ImGuiKey_F)) camera.Frame(m);
        ImGui::PopStyleVar();
        const char* views[]={"Orbit","Front","Side","Top"};
        ImGui::SetNextItemWidth(100);
        ImGui::Combo("##View",&camera.view,views,4);
        ImGui::SameLine();
        ImGui::TextDisabled("%s   |   %s",tools.mode==0?"Move":tools.mode==1?"Rotate":"Scale",
            tools.snap ? "Snap on" : "Free");
        if (wide) {
            ImGui::SameLine();
            ImGui::TextDisabled("  Right-drag to orbit  |  Middle-drag to pan");
        }
    }
    void Parts(ModelDef& m) {
        const char* names[]={"Box","Wedge","Cyl","Pyr"};
        for (int i=0;i<4;++i) {
            if (i) ImGui::SameLine();
            if (ImGui::SmallButton((std::string("+ ")+names[i]).c_str())) {
                ModelPrimitive p;
                p.name=names[i]; p.type=PrimitiveType(i); p.pos[1]=.5f;
                Append(m,p);
            }
        }
        ImGui::BeginChild("Parts",{0,112},ImGuiChildFlags_Borders);
        for (int i=0;i<int(m.primitives.size());++i) {
            ImGui::PushID(i);
            auto& p=m.primitives[i];
            ImGui::ColorButton("##partColor",{p.color[0]/255.f,p.color[1]/255.f,p.color[2]/255.f,1},0,{14,14});
            ImGui::SameLine();
            if (ImGui::Selectable(p.name.empty()?"(unnamed)":p.name.c_str(),tools.flags[i].selected))
                tools.Select(i,ImGui::GetIO().KeyCtrl);
            if (tools.reveal && tools.primary==i) ImGui::SetScrollHereY();
            ImGui::PopID();
        }
        tools.reveal=false;
        ImGui::EndChild();
        bool has=tools.primary>=0;
        ImGui::BeginDisabled(!has);
        if (ImGui::SmallButton(ICON_FA_COPY) || (has && Key(ImGuiKey_C,true))) clipboard=m.primitives[tools.primary];
        ImGui::SetItemTooltip("Copy part (Ctrl+C)");
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!clipboard);
        if (ImGui::SmallButton(ICON_FA_PASTE) || (clipboard && Key(ImGuiKey_V,true))) {
            auto copy=*clipboard;
            copy.pos[0]+=.25f;
            Append(m,copy);
        }
        ImGui::SetItemTooltip("Paste part (Ctrl+V)");
        ImGui::EndDisabled();
        if (tools.primary<0) { ImGui::TextDisabled("Pick a part to edit it."); return; }
        ImGui::SameLine();
        if (ImGui::SmallButton("Dup") || Key(ImGuiKey_D,true)) {
            auto copy=m.primitives[tools.primary]; copy.pos[0]+=.5f; Append(m,copy);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Mirror X")) Append(m,Mirror(m.primitives[tools.primary]));
        ImGui::SetItemTooltip("Add a reflected copy across the model's X = 0 plane");
        ImGui::SameLine();
        ImGui::BeginDisabled(m.primitives.size()<=1);
        if (ImGui::SmallButton("Delete")) {
            for (auto& clip:m.clips) clip.tracks.erase(clip.tracks.begin()+tools.primary);
            m.primitives.erase(m.primitives.begin()+tools.primary);
            tools.Reset(m.primitives.size());
        }
        ImGui::EndDisabled();
        auto& p=m.primitives[tools.primary];
        char name[256];
        std::snprintf(name,sizeof(name),"%s",p.name.c_str());
        if (ImGui::InputText("Part",name,sizeof(name))) p.name=name;
        ImGui::DragFloat3("Pos",p.pos,.025f);
        ImGui::DragFloat3("Rot",p.rot,1.f);
        ImGui::DragFloat3("Scale",p.scale,.02f,.01f,500, "%.2f",ImGuiSliderFlags_AlwaysClamp);
        float c[4]={p.color[0]/255.f,p.color[1]/255.f,p.color[2]/255.f,p.color[3]/255.f};
        if (ImGui::ColorEdit4("Color",c)) for (int i=0;i<4;++i) p.color[i]=uint8_t(c[i]*255+.5f);
        ImGui::Checkbox("Snap",&tools.snap);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(86);
        ImGui::DragFloat(tools.mode==1?"Degrees":"Step",&tools.steps[tools.mode],.05f,.01f,180,"%.2f",ImGuiSliderFlags_AlwaysClamp);
    }
    void Draw(Cartridge& cart,PS1Renderer& renderer,float height) {
        float width=ImGui::GetContentRegionAvail().x;
        float left=std::clamp(width*.18f,208.f,300.f);
        float right=std::clamp(width*.27f,326.f,420.f);
        ImGui::BeginChild("ModelList",{left,height},ImGuiChildFlags_Borders);
        Library(cart,renderer);
        ImGui::EndChild();
        FileDialog(cart,renderer);
        if (cart.models.empty()) return;
        auto& m=cart.models[model];
        ImGui::SameLine();
        ImGui::BeginChild("ModelPreview",{width-left-right-16,height},ImGuiChildFlags_Borders);
        if (ImGui::BeginTabBar("Workspace",ImGuiTabBarFlags_NoTooltip)) {
            if (ImGui::BeginTabItem(ICON_FA_CUBE "  Geometry")) {
                painting=false;
                Toolbar(m);
                Preview(renderer,ImGui::GetContentRegionAvail().y);
                Manipulate(m,renderer);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(ICON_FA_PAINTBRUSH "  Texture")) {
                painting=true;
                pixels.Canvas(m,renderer);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("ModelInspector",{right,height},ImGuiChildFlags_Borders);
        ImGui::TextColored({.5f,.9f,1,1},ICON_FA_SLIDERS "  %s",painting?"Texture preview":"Part inspector");
        char name[256];
        std::snprintf(name,sizeof(name),"%s",m.name.c_str());
        ImGui::PushID(model);
        if (ImGui::InputText("Model",name,sizeof(name)) && !Rename(cart,renderer,name))
            ImGui::SetTooltip("A unique, nonempty model name is required.");
        ImGui::SetItemTooltip("Choose a unique name. Scene references update automatically. Update Lua strings manually.");
        if (!painting) Parts(m);
        else {
            Preview(renderer,std::clamp(height*.31f,110.f,225.f));
            if (ImGui::IsItemHovered()) camera.HandleMouse(true,false,0);
            ImGui::Checkbox("Use texture",&m.useTexture);
            ImGui::SameLine();
            if (ImGui::SmallButton("Frame model")) camera.Frame(m);
            pixels.Palette();
            ImGui::Separator();
            FileButton("Import PNG",3,&m);
            ImGui::SameLine();
            FileButton("Export PNG",4,&m);
            ImGui::TextWrapped("Part colors tint the texture. Use white parts for the original pixel colors.");
        }
        ImGui::PopID();
        ImGui::EndChild();
    }
    static void Preview(PS1Renderer& renderer,float height) {
        float width=ImGui::GetContentRegionAvail().x;
        float h=std::max(1.f,std::min(width*.75f,height));
        ImGui::SetCursorPosX(ImGui::GetCursorPosX()+(width-h*4/3)*.5f);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY()+(height-h)*.5f);
        ImGui::Image(static_cast<ImTextureID>(renderer.GetTarget().texture.id),{h*4/3,h},{0,1},{1,0});
    }
};
} // namespace studio
