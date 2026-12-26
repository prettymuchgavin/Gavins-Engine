#pragma once
#include "ps1_renderer.hpp"
#include "raymath.h"
#include "imgui.h"
#include "rlImGui.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace studio {

struct SceneEditor {
    enum Mode { Move, Rotate, Scale };
    Mode mode = Move;
    struct Flags { bool hidden=false, locked=false, selected=false; };
    std::vector<Flags> flags;
    int primary=-1;
    bool grid=true, snap=false, collisions=false, large=false, reveal=false;
    float steps[3]={.25f,15.f,.1f};
    ImGuiTextFilter filter;
    inline static constexpr Vector3 axes[]={{1,0,0},{0,1,0},{0,0,1}};
    inline static constexpr ImU32 colors[]={
        IM_COL32(255,99,121,255),IM_COL32(96,235,157,255),IM_COL32(83,171,255,255)};
    struct Pose {
        int index;
        Vector3 pos,rot,scale;
    };
    struct Drag {
        int axis=-1;
        float start=0, radians=0;
        Vector3 pivot{}, direction{};
        std::vector<Pose> original;
    } drag;
    using Change = std::vector<Pose>;

    static Vector3 Vec(const float v[3]) { return {v[0],v[1],v[2]}; }
    static void Set(float v[3],Vector3 value) { v[0]=value.x; v[1]=value.y; v[2]=value.z; }
    static Matrix Rotation(const SceneObject& obj) {
        return MatrixRotateXYZ(Vector3Scale(Vec(obj.rot),DEG2RAD));
    }
    static const ModelDef* Model(const Cartridge& cart,const SceneObject& obj) {
        for (auto& m:cart.models) if (m.name==obj.modelName) return &m;
        return nullptr;
    }
    static Vector3 World(const SceneObject& obj, Vector3 p) {
        return Vector3Add(Vec(obj.pos),Vector3Transform(Vector3Multiply(p,Vec(obj.scale)),Rotation(obj)));
    }
    static AABB Bounds(const Cartridge& cart,const SceneObject& obj) {
        auto* m=Model(cart,obj);
        return m ? PS1Renderer::ComputeModelLocalAABB(*m) : AABB{{-.5f,-.5f,-.5f},{.5f,.5f,.5f}};
    }
    bool Editable(int i) const {
        return i>=0 && i<int(flags.size()) && !flags[i].locked && !flags[i].hidden;
    }
    void Select(int i,bool toggle=false) {
        if (toggle && i<0) return;
        if (!toggle) for (auto& f:flags) f.selected=false;
        if (i>=0) flags[i].selected=!flags[i].selected;
        primary=i;
        if (i>=0 && !flags[i].selected) {
            primary=-1;
            for (int j=0;j<int(flags.size());++j) if (flags[j].selected) primary=j;
        }
    }
    void Reset(size_t n) {
        flags.assign(n,{});
        Select(n ? 0 : -1);
        drag={};
        filter.Clear();
        large=false;
    }
    void Duplicate(Cartridge& cart) {
        size_t count=flags.size();
        int last=-1;
        for (int i=0;i<int(count);++i) if (flags[i].selected && Editable(i)) {
            auto copy=cart.scene[i];
            copy.name+="_copy";
            copy.pos[0]+=1;
            cart.scene.push_back(copy);
            flags[i].selected=false;
            flags.push_back({false,false,true});
            last=int(flags.size())-1;
        }
        if (last>=0) { primary=last; reveal=true; filter.Clear(); }
    }
    void Remove(Cartridge& cart) {
        if (!Editable(primary)) return;
        cart.scene.erase(cart.scene.begin()+primary);
        flags.erase(flags.begin()+primary);
        Select(std::min(primary,int(flags.size())-1));
    }
    static Pose Capture(const Cartridge& cart,int i) {
        auto& o=cart.scene[i];
        return {i,Vec(o.pos),Vec(o.rot),Vec(o.scale)};
    }
    static void Swap(Cartridge& cart,Change& change) {
        for (auto& p:change) {
            auto now=Capture(cart,p.index);
            auto& o=cart.scene[p.index];
            Set(o.pos,p.pos); Set(o.rot,p.rot); Set(o.scale,p.scale);
            p=now;
        }
    }
    void DrawScene(PS1Renderer& renderer,const Cartridge& cart,Camera3D cam) const {
        BeginMode3D(cam);
        for (int i=0;i<int(cart.scene.size());++i) {
            if (flags[i].hidden) continue;
            const auto& obj=cart.scene[i];
            auto* model=Model(cart,obj);
            if (model) renderer.DrawModelDef(*model,Vec(obj.pos),Vec(obj.rot),Vec(obj.scale));
            if (!flags[i].selected && !(collisions && obj.solid)) continue;
            auto box=Bounds(cart,obj);
            if (collisions && obj.solid) {
                // Runtime collision uses scaled, translated bounds without rotation.
                Vector3 a=Vector3Add(Vec(obj.pos),Vector3Multiply(box.min,Vec(obj.scale)));
                Vector3 b=Vector3Add(Vec(obj.pos),Vector3Multiply(box.max,Vec(obj.scale)));
                DrawBoundingBox({Vector3Min(a,b),Vector3Max(a,b)},ORANGE);
            }
            if (flags[i].selected) {
                Vector3 corners[8];
                for (int k=0;k<8;++k)
                    corners[k]=World(obj,{k&1 ? box.max.x:box.min.x,k&2 ? box.max.y:box.min.y,k&4 ? box.max.z:box.min.z});
                for (int k=0;k<8;++k) for (int bit:{1,2,4}) if (!(k&bit))
                    DrawLine3D(corners[k],corners[k|bit],i==primary ? SKYBLUE : VIOLET);
            }
        }
        if (grid) {
            for (int i=-14;i<=14;++i) {
                float t=float(i);
                Color ink=i%5==0 ? Color{148,153,205,96} : Color{125,132,175,54};
                DrawLine3D({t,.025f,-14},{t,.025f,14},ink);
                DrawLine3D({-14,.025f,t},{14,.025f,t},ink);
            }
        }
        EndMode3D();
    }
    int Pick(const PS1Renderer& renderer,const Cartridge& cart,Ray ray) const {
        float nearest=1e30f;
        int found=-1;
        for (int i=0;i<int(cart.scene.size());++i) {
            if (!Editable(i)) continue;
            auto& o=cart.scene[i];
            auto* m=Model(cart,o);
            if (!m) continue;
            auto hit=renderer.PickModel(ray,*m,o);
            if (hit.hit && hit.distance<nearest) { nearest=hit.distance; found=i; }
        }
        return found;
    }

    // Closest point on a 3D axis to the cursor ray, measured from the pivot.
    static bool Parameter(Ray r,Vector3 pivot,Vector3 axis,float& value) {
        Vector3 w=Vector3Subtract(r.position,pivot);
        float dot=Vector3DotProduct(r.direction,axis), denom=1-dot*dot;
        if (denom<.001f) return false;
        value=(Vector3DotProduct(w,axis)-dot*Vector3DotProduct(w,r.direction))/denom;
        return true;
    }
    static bool Angle(Ray r,Vector3 pivot,Vector3 axis,float& angle) {
        float d=Vector3DotProduct(r.direction,axis);
        if (fabsf(d)<.015f) return false;
        float t=Vector3DotProduct(Vector3Subtract(pivot,r.position),axis)/d;
        if (t<=0) return false;
        Vector3 v=Vector3Subtract(Vector3Add(r.position,Vector3Scale(r.direction,t)),pivot);
        Vector3 u=Vector3Normalize(Vector3Perpendicular(axis));
        angle=atan2f(Vector3DotProduct(v,Vector3CrossProduct(axis,u)),Vector3DotProduct(v,u));
        return true;
    }
    void StartDrag(const Cartridge& cart,int axis,Vector3 direction,Ray ray) {
        auto pivot=Vec(cart.scene[primary].pos);
        float start;
        if (!(mode==Rotate ? Angle(ray,pivot,direction,start) : Parameter(ray,pivot,direction,start))) return;
        drag={axis,start,0,pivot,direction,{}};
        for (int i=0;i<int(flags.size());++i)
            if (Editable(i) && flags[i].selected) drag.original.push_back(Capture(cart,i));
    }
    void UpdateDrag(Cartridge& cart,Ray ray,bool snapping) {
        float value;
        if (mode==Rotate) {
            if (!Angle(ray,drag.pivot,drag.direction,value)) return;
            drag.radians+=std::remainder(value-drag.start,2*PI);
            drag.start=value;
            value=drag.radians*RAD2DEG;
        } else {
            if (!Parameter(ray,drag.pivot,drag.direction,value)) return;
            value-=drag.start;
        }
        if (snapping) value=std::round(value/steps[mode])*steps[mode];
        for (const auto& p:drag.original) {
            auto& obj=cart.scene[p.index];
            if (mode==Move) Set(obj.pos,Vector3Add(p.pos,Vector3Scale(drag.direction,value)));
            if (mode==Rotate) { Set(obj.rot,p.rot); obj.rot[drag.axis]+=value; }
            if (mode==Scale) {
                Set(obj.scale,p.scale);
                obj.scale[drag.axis]=std::max(.01f,obj.scale[drag.axis]+value);
            }
        }
    }
    struct View {
        Camera3D camera;
        ImVec2 top,size;
        ImVec2 Project(Vector3 point) const {
            auto p=GetWorldToScreenEx(point,camera,320,240);
            return {top.x+p.x*size.x/320,top.y+p.y*size.y/240};
        }
        Ray MouseRay(ImVec2 mouse) const {
            return GetScreenToWorldRayEx({(mouse.x-top.x)*320/size.x,(mouse.y-top.y)*240/size.y},camera,320,240);
        }
    };
    static float Distance(ImVec2 p,ImVec2 a,ImVec2 b) {
        float x=b.x-a.x,y=b.y-a.y;
        float t=std::clamp(((p.x-a.x)*x+(p.y-a.y)*y)/std::max(.001f,x*x+y*y),0.f,1.f);
        return std::hypot(p.x-a.x-t*x,p.y-a.y-t*y);
    }
    static Vector3 Direction(const SceneObject& obj,Mode tool,int axis) {
        if (tool==Move) return axes[axis];
        if (tool==Scale) return Vector3Transform(axes[axis],Rotation(obj));
        // Euler XYZ: the Y and Z rings inherit the preceding rotations.
        return Vector3Transform(axes[axis],MatrixRotateXYZ({
            axis>0 ? obj.rot[0]*DEG2RAD : 0,axis>1 ? obj.rot[1]*DEG2RAD : 0,0}));
    }
    int Handles(const View& view,const SceneObject& obj,ImVec2 mouse,bool hovered) const {
        auto* d=ImGui::GetWindowDrawList();
        Vector3 pivot=Vec(obj.pos);
        Vector3 forward=Vector3Normalize(Vector3Subtract(view.camera.target,view.camera.position));
        Vector3 offset=Vector3Subtract(pivot,view.camera.position);
        float depth=Vector3DotProduct(offset,forward);
        if (depth<.05f) return -1;
        auto origin=view.Project(pivot);
        bool ortho=view.camera.projection==CAMERA_ORTHOGRAPHIC;
        float span=ortho ? view.camera.fovy : 2*depth*tanf(view.camera.fovy*DEG2RAD*.5f);
        float radius=std::min(78.f,view.size.y*.21f)*span/view.size.y;
        float nearest=8;
        int hot=-1;
        constexpr int segments=64;
        ImVec2 points[3][segments+1]{};
        bool visible[3]{};
        for (int a=0;a<3;++a) {
            Vector3 dir=Direction(obj,mode,a);
            int count=mode==Rotate ? segments : 1;
            if (mode==Rotate) {
                if (fabsf(Vector3DotProduct(dir,ortho ? forward : Vector3Normalize(offset)))<.035f) continue;
                Vector3 u=Vector3Normalize(Vector3Perpendicular(dir)),v=Vector3CrossProduct(dir,u);
                for (int j=0;j<=segments;++j) {
                    float angle=2*PI*j/segments;
                    Vector3 p=Vector3Add(Vector3Scale(u,cosf(angle)),Vector3Scale(v,sinf(angle)));
                    points[a][j]=view.Project(Vector3Add(pivot,Vector3Scale(p,radius*.84f)));
                }
            } else {
                points[a][0]=origin;
                points[a][1]=view.Project(Vector3Add(pivot,Vector3Scale(dir,radius)));
                if (std::hypot(points[a][1].x-origin.x,points[a][1].y-origin.y)<14) continue;
            }
            visible[a]=true;
            if (hovered && std::hypot(mouse.x-origin.x,mouse.y-origin.y)>7)
                for (int j=1;j<=count;++j) {
                    float dist=Distance(mouse,points[a][j-1],points[a][j]);
                    if (dist<nearest) { nearest=dist; hot=a; }
                }
        }
        for (int a=0;a<3;++a) if (visible[a]) {
            auto color=(drag.axis>=0 ? drag.axis : hot)==a ? IM_COL32(255,224,113,255) : colors[a];
            if (mode==Rotate) {
                for (int j=1;j<=segments;++j) d->AddLine(points[a][j-1],points[a][j],color,2.5f);
            } else {
                auto tip=points[a][1];
                float len=std::hypot(tip.x-origin.x,tip.y-origin.y);
                float x=(tip.x-origin.x)/len,y=(tip.y-origin.y)/len;
                d->AddLine(origin,tip,IM_COL32(10,10,25,200),5);
                d->AddLine(origin,tip,color,3);
                if (mode==Move) d->AddTriangleFilled(tip,{tip.x-13*x+6*y,tip.y-13*y-6*x},
                                                        {tip.x-13*x-6*y,tip.y-13*y+6*x},color);
                else d->AddRectFilled({tip.x-5,tip.y-5},{tip.x+5,tip.y+5},color,1);
                d->AddText({tip.x+12*x-5,tip.y+12*y-8},color,a==0?"X":a==1?"Y":"Z");
            }
        }
        d->AddCircleFilled(origin,4,IM_COL32_WHITE);
        return hot;
    }
    void Compass(const View& view) const {
        auto* d=ImGui::GetWindowDrawList();
        ImVec2 center{view.top.x+view.size.x-42,view.top.y+42};
        auto m=GetCameraMatrix(view.camera);
        d->AddCircleFilled(center,39,IM_COL32(14,14,30,170));
        for (int i=0;i<3;++i) {
            auto v=Vector3RotateByQuaternion(axes[i],QuaternionFromMatrix(m));
            d->AddLine(center,{center.x+21*v.x,center.y-21*v.y},colors[i],2);
            d->AddText({center.x+29*v.x-5,center.y-29*v.y-8},colors[i],i==0?"X":i==1?"Y":"Z");
        }
    }
    bool Toolbar(Cartridge& cart) {
        bool keys=!ImGui::GetIO().WantTextInput && !ImGui::IsMouseDown(1) &&
                  !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup);
        if (keys && drag.axis<0) {
            if (ImGui::GetIO().KeyCtrl) {
                if (ImGui::IsKeyPressed(ImGuiKey_D,false)) Duplicate(cart);
            } else {
                if (ImGui::IsKeyPressed(ImGuiKey_W,false)) mode=Move;
                if (ImGui::IsKeyPressed(ImGuiKey_E,false)) mode=Rotate;
                if (ImGui::IsKeyPressed(ImGuiKey_R,false)) mode=Scale;
                if (ImGui::IsKeyPressed(ImGuiKey_G,false)) grid=!grid;
            }
        }
        bool wide=ImGui::GetContentRegionAvail().x>=470;
        auto button=[](const char* icon,bool on,const char* tip) {
            if (on) ImGui::PushStyleColor(ImGuiCol_Button,IM_COL32(88,67,157,255));
            bool hit=ImGui::Button(icon,{std::max(31.f,ImGui::CalcTextSize(icon).x+16.f),28});
            if (on) ImGui::PopStyleColor();
            ImGui::SetItemTooltip("%s",tip);
            return hit;
        };
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{5,7});
        if (button(wide ? ICON_FA_UP_DOWN_LEFT_RIGHT "  Move" : ICON_FA_UP_DOWN_LEFT_RIGHT,mode==Move,"Move (W)")) mode=Move;
        ImGui::SameLine();
        if (button(wide ? ICON_FA_ROTATE "  Rotate" : ICON_FA_ROTATE,mode==Rotate,"Rotate (E)")) mode=Rotate;
        ImGui::SameLine();
        if (button(wide ? ICON_FA_VECTOR_SQUARE "  Scale" : ICON_FA_VECTOR_SQUARE,mode==Scale,"Scale (R)")) mode=Scale;
        ImGui::SameLine();
        if (button(ICON_FA_BORDER_ALL,grid,"Grid (G)")) grid=!grid;
        ImGui::SameLine();
        if (button(ICON_FA_MAGNET,snap,"Snap increments (hold Shift to toggle temporarily)")) snap=!snap;
        ImGui::SameLine();
        bool focus=button(ICON_FA_CROSSHAIRS,false,"Frame selection (F)");
        ImGui::SameLine();
        if (button(ICON_FA_CUBE,collisions,"Show solid collision boxes")) collisions=!collisions;
        ImGui::SameLine();
        if (button(large ? ICON_FA_COMPRESS : ICON_FA_EXPAND,large,"Toggle expanded view")) large=!large;
        ImGui::PopStyleVar();
        return focus || (keys && drag.axis<0 && ImGui::IsKeyPressed(ImGuiKey_F,false));
    }
    void Hierarchy(Cartridge& cart) {
        ImGui::SetNextItemWidth(-1);
        filter.DrawWithHint("##Objects",ICON_FA_MAGNIFYING_GLASS "  Search objects");
        ImGui::SetItemTooltip("Filter objects by name");
        if (ImGui::SmallButton("+ Add") && !cart.models.empty()) {
            SceneObject obj;
            obj.name="obj_"+std::to_string(cart.scene.size()+1);
            obj.modelName=cart.models.front().name;
            cart.scene.push_back(obj);
            flags.push_back({});
            Select(int(flags.size())-1);
            filter.Clear(); reveal=true;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Dup")) Duplicate(cart);
        ImGui::SetItemTooltip("Duplicate selection (Ctrl+D)");
        ImGui::SameLine();
        if (ImGui::SmallButton("Delete")) Remove(cart);
        ImGui::SetItemTooltip("Remove the active object");
        ImGui::Separator();
        ImGui::BeginChild("Objects");
        for (int i=0;i<int(flags.size());++i) {
            auto& f=flags[i];
            auto& name=cart.scene[i].name;
            if (!filter.PassFilter(name.c_str())) continue;
            ImGui::PushID(i);
            if (ImGui::SmallButton(f.hidden ? ICON_FA_EYE_SLASH : ICON_FA_EYE)) f.hidden=!f.hidden;
            ImGui::SetItemTooltip("Show or hide in the editor");
            ImGui::SameLine(0,3);
            if (ImGui::SmallButton(f.locked ? ICON_FA_LOCK : ICON_FA_UNLOCK)) f.locked=!f.locked;
            ImGui::SetItemTooltip("Lock or unlock editing");
            ImGui::SameLine(0,5);
            if (ImGui::Selectable(name.empty() ? "(unnamed)" : name.c_str(),f.selected))
                Select(i,ImGui::GetIO().KeyCtrl);
            ImGui::SetItemTooltip("%s",name.c_str());
            if (reveal && primary==i) ImGui::SetScrollHereY();
            ImGui::PopID();
        }
        reveal=false;
        ImGui::EndChild();
    }

    template<class Camera>
    void Viewport(PS1Renderer& renderer,Cartridge& cart,Camera& camera,float dt,bool focus) {
        // Called immediately after the preview image, excluding all letterbox padding.
        View view{camera.ToCamera3D(),ImGui::GetItemRectMin(),ImGui::GetItemRectSize()};
        bool hovered=ImGui::IsItemHovered();
        auto mouse=ImGui::GetMousePos();
        Ray ray=view.MouseRay(mouse);
        auto* d=ImGui::GetWindowDrawList();
        d->PushClipRect(view.top,ImGui::GetItemRectMax(),true);
        Compass(view);
        int hot=Editable(primary) ? Handles(view,cart.scene[primary],mouse,hovered) : -1;
        d->PopClipRect();
        if (focus && primary>=0) {
            auto& o=cart.scene[primary];
            auto box=Bounds(cart,o);
            camera.target=World(o,Vector3Scale(Vector3Add(box.min,box.max),.5f));
            float size=Vector3Length(Vector3Multiply(Vector3Subtract(box.max,box.min),Vec(o.scale)));
            camera.dist=std::clamp(size*1.55f,1.5f,100.f);
            return;
        }
        if (hot>=0 || drag.axis>=0) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (hovered && ImGui::IsMouseClicked(0) && !ImGui::IsMouseDown(1)) {
            if (hot>=0) StartDrag(cart,hot,Direction(cart.scene[primary],mode,hot),ray);
            else {
                Select(Pick(renderer,cart,ray),ImGui::GetIO().KeyCtrl);
                reveal=true;
            }
        }
        if (drag.axis>=0) {
            if (ImGui::IsKeyPressed(ImGuiKey_Escape,false)) {
                Swap(cart,drag.original);
                drag={};
            } else if (ImGui::IsMouseDown(0)) {
                UpdateDrag(cart,ray,snap!=ImGui::GetIO().KeyShift);
                const auto& o=cart.scene[primary];
                const float* values=mode==Move ? o.pos : mode==Rotate ? o.rot : o.scale;
                ImGui::SetTooltip("%c   %.2f%s", "XYZ"[drag.axis],values[drag.axis],mode==Rotate ? " deg" : "");
            } else {
                drag={};
            }
        } else if (hovered && !ImGui::IsMouseDown(0)) camera.HandleMouse(true,true,dt);
    }
};

} // namespace studio
