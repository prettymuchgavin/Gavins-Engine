#pragma once
#include "ps1_renderer.hpp"
#include "imgui.h"
#include "rlImGui.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace studio {
struct PixelEditor {
    enum Tool { Brush, Fill, Sample, Erase } tool=Brush;
    Color color{255,195,87,255};
    int size=1, last=-1;
    bool grid=true, mirrorX=false, mirrorY=false;

    static Color Read(const ModelDef& m,int i) {
        auto* p=m.pixels.data()+4*i;
        return {p[0],p[1],p[2],p[3]};
    }
    static void Write(ModelDef& m,int i,Color c) {
        auto* p=m.pixels.data()+4*i;
        p[0]=c.r; p[1]=c.g; p[2]=c.b; p[3]=c.a;
    }
    void Paint(ModelDef& m,int x,int y,Color c) const {
        Write(m,16*y+x,c);
        if (mirrorX) Write(m,16*y+15-x,c);
        if (mirrorY) Write(m,16*(15-y)+x,c);
        if (mirrorX && mirrorY) Write(m,16*(15-y)+15-x,c);
    }
    void Flood(ModelDef& m,int seed) const {
        const auto base=ColorToInt(Read(m,seed));
        if (base==ColorToInt(color)) return;
        bool seen[256]{};
        std::vector<int> queue{seed};
        seen[seed]=true;
        for (size_t j=0;j<queue.size();++j) {
            int i=queue[j];
            for (int n:{i-16,i+16,i-1,i+1}) {
                if (n<0 || n>=256 || seen[n] || abs(i%16-n%16)>1) continue;
                if (ColorToInt(Read(m,n))==base) { seen[n]=true; queue.push_back(n); }
            }
        }
        for (int i:queue) Paint(m,i%16,i/16,color);
    }
    void Stroke(ModelDef& m,int from,int to) const {
        int dx=to%16-from%16,dy=to/16-from/16;
        int count=std::max({1,abs(dx),abs(dy)});
        for (int k=0;k<=count;++k) {
            int cx=from%16+int(std::round(float(dx*k)/count));
            int cy=from/16+int(std::round(float(dy*k)/count));
            for (int j=0;j<size;++j) for (int i=0;i<size;++i) {
                int x=cx+i-size/2,y=cy+j-size/2;
                if (x>=0 && x<16 && y>=0 && y<16) Paint(m,x,y,tool==Erase ? WHITE : color);
            }
        }
    }
    void Canvas(ModelDef& m,PS1Renderer& renderer) {
        const char* names[]={"Brush","Fill","Pick","Erase"};
        const char* icons[]={ICON_FA_PAINTBRUSH,ICON_FA_FILL_DRIP,ICON_FA_EYE_DROPPER,ICON_FA_ERASER};
        const bool wide=ImGui::GetContentRegionAvail().x>410;
        for (int i=0;i<4;++i) {
            if (i) ImGui::SameLine();
            std::string label=icons[i];
            if (wide) label+="  "+std::string(names[i]);
            bool on=tool==i;
            if (on) ImGui::PushStyleColor(ImGuiCol_Button,IM_COL32(90,67,157,255));
            if (ImGui::Button(label.c_str())) tool=Tool(i);
            if (on) ImGui::PopStyleColor();
            ImGui::SetItemTooltip("%s",names[i]);
        }
        ImGui::SameLine();
        ImGui::Checkbox("Grid",&grid);
        ImGui::Checkbox("Mirror X",&mirrorX); ImGui::SameLine();
        ImGui::Checkbox("Mirror Y",&mirrorY);
        auto area=ImGui::GetContentRegionAvail();
        float cell=std::max(1.f,floorf(std::min(area.x,area.y-26)/16));
        float side=cell*16;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX()+(area.x-side)*.5f);
        auto p=ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##pixels",{side,side});
        auto mouse=ImGui::GetMousePos();
        int x=std::clamp(int((mouse.x-p.x)/cell),0,15);
        int y=std::clamp(int((mouse.y-p.y)/cell),0,15);
        int index=y*16+x;
        bool hover=ImGui::IsItemHovered();
        if (hover && (ImGui::IsMouseClicked(1) || (tool==Sample && ImGui::IsItemClicked()))) {
            color=Read(m,index);
            if (tool==Sample) tool=Brush;
            last=-1;
        } else if (hover && ImGui::IsItemActive() && ImGui::IsMouseDown(0) && tool!=Sample) {
            if (tool==Fill) {
                if (ImGui::IsMouseClicked(0)) Flood(m,index);
            } else Stroke(m,last<0 || ImGui::IsMouseClicked(0) ? index : last,index);
            last=index;
            m.useTexture=true;
            renderer.InvalidateModelTexture(m.name);
        } else last=-1;
        auto* d=ImGui::GetWindowDrawList();
        for (int i=0;i<256;++i) {
            ImVec2 a{p.x+cell*(i%16),p.y+cell*(i/16)},b{a.x+cell,a.y+cell};
            Color c=Read(m,i);
            if (c.a!=255) d->AddRectFilled(a,b,((i%16+i/16)&1) ? IM_COL32(84,84,99,255) : IM_COL32(130,130,145,255));
            d->AddRectFilled(a,b,IM_COL32(c.r,c.g,c.b,c.a));
            if (grid) d->AddRect(a,b,IM_COL32(20,20,35,65));
        }
        if (hover) {
            ImVec2 a{p.x+cell*x,p.y+cell*y};
            d->AddRect(a,{a.x+cell,a.y+cell},IM_COL32(0,160,240,255),0,2.f);
            ImGui::TextDisabled("X %02d   Y %02d   |   Right-click to sample",x,y);
        } else ImGui::TextDisabled("16 x 16   |   Right-click to sample");
    }
    void Palette() {
        ImGui::TextColored({.5f,.9f,1,1},ICON_FA_PAINTBRUSH "  Paint");
        float c[4]={color.r/255.f,color.g/255.f,color.b/255.f,color.a/255.f};
        if (ImGui::ColorEdit4("RGBA",c)) color=ColorFromNormalized({c[0],c[1],c[2],c[3]});
        ImGui::SliderInt("Brush size",&size,1,5,"%d px",ImGuiSliderFlags_AlwaysClamp);
        constexpr unsigned swatches[]={
            0x171525,0x373451,0x61627b,0x9ea5ba,0xd8ddee,0xffffff,0xffedbe,0xc48a61,
            0x863443,0xe14c63,0xff8591,0xf07839,0xffbb48,0xffed70,0xb2d65a,0x4cb95f,
            0x197664,0x50ddae,0x59d7ff,0x408ae7,0x3849a3,0x8555ce,0xb69af8,0xed67bc};
        float w=floorf((ImGui::GetContentRegionAvail().x-28)/8);
        for (int i=0;i<24;++i) {
            if (i%8) ImGui::SameLine(0,4);
            ImGui::PushID(i);
            auto col=GetColor((swatches[i]<<8)|255);
            if (ImGui::ColorButton("##ink",{col.r/255.f,col.g/255.f,col.b/255.f,1},0,{w,23})) {
                color=col;
                if (tool==Erase || tool==Sample) tool=Brush;
            }
            ImGui::PopID();
        }
    }
};
} // namespace studio
