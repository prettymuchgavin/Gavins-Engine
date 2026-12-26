#pragma once

#include "raylib.h"
#include "imgui.h"
#include <cstring>
#include "imgui_internal.h"
#include "rlImGui.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace studio {

struct LuaEditor {
    using View = std::string_view;
    inline static constexpr View api[] = {
        "animation_playing","billboard","billboard_tex","cam","current_animation","destroy","find_tag","fog","gamepad_axis",
        "gamepad_btn","get_pos","get_rot","jitter","key","key_pressed","load_val",
        "lock_mouse","mouse_delta","mouse_down","mouse_pressed","move","move_and_slide",
        "overlap","play_animation","pos","print","raycast","reload","rot","save_val","scale","set_animation_speed","sfx",
        "solid","spawn","steam_name","steam_ready","steam_stat","steam_unlock","stop_animation","text","time"
    };
    inline static constexpr View keywords[] = {
        "and","break","do","else","elseif","end","false","for","function","goto","if",
        "in","local","nil","not","or","repeat","return","then","true","until","while"
    };
    static constexpr ImU32 normal = IM_COL32(225,226,241,255);
    static constexpr ImU32 keyword = IM_COL32(198,155,255,255);
    static constexpr ImU32 number = IM_COL32(255,184,127,255);
    static constexpr ImU32 literal = IM_COL32(152,226,165,255);
    static constexpr ImU32 comment = IM_COL32(141,156,179,255);
    static constexpr ImU32 engine = IM_COL32(90,218,249,255);
    static constexpr ImU32 call = IM_COL32(255,217,131,255);

    struct Token { int start, end; ImU32 color; };
    std::vector<Token> tokens;
    std::vector<int> lines{0}, pair;
    std::string snapshot;
    int cursor = 0, errorLine = 0;
    int jump = -1, length = 0;
    bool searching = false, replace = false, focusFind = false, missed = false;
    char query[128]{}, replacement[128]{};
    int match = -1;
    bool substitute = false;
    std::string* source = nullptr;

    static bool alpha(unsigned char c) { return std::isalpha(c) || c == '_'; }
    static bool word(unsigned char c) { return alpha(c) || std::isdigit(c); }

    // Lua long strings and long comments can have any number of '=' delimiters.
    static int LongEnd(View s, size_t start) {
        if (start >= s.size() || s[start] != '[') return -1;
        size_t i = start+1;
        while (i < s.size() && s[i] == '=') ++i;
        if (i == s.size() || s[i] != '[') return -1;
        std::string close = "]" + std::string(i-start-1, '=') + "]";
        size_t end = s.find(close, i+1);
        return int(end == View::npos ? s.size() : end + close.size());
    }

    void Parse(const std::string& text) {
        if (snapshot == text) return;
        snapshot = text;
        View s(text);
        const int n = int(s.size());
        lines.assign(1,0);
        for (int i=0; i<n; ++i) if (s[i]=='\n') lines.push_back(i+1);
        tokens.clear();
        pair.assign(n,-1);
        std::vector<int> stack;
        constexpr View left = "([{", right = ")]}";
        for (int i=0; i<n;) {
            int start = i;
            unsigned char c = s[i++];
            ImU32 color = normal;
            if (c=='-' && i<n && s[i]=='-') {
                int end = LongEnd(s,++i);
                if (end >= 0) i = end;
                else while (i<n && s[i]!='\n') ++i;
                color = comment;
            } else if (c=='\'' || c=='"') {
                while (i<n && s[i]!='\n') {
                    if (s[i]=='\\' && i+1<n) i+=2;
                    else if (s[i++]==c) break;
                }
                color = literal;
            } else if (int close = c=='[' ? LongEnd(s,start) : -1; close>=0) {
                i = close;
                color = literal;
            } else if (alpha(c)) {
                while (i<n && word(s[i])) ++i;
                auto name = s.substr(start,i-start);
                int next = i;
                while (next<n && s[next]==' ') ++next;
                if (std::find(std::begin(keywords),std::end(keywords),name)!=std::end(keywords)) color = keyword;
                else if (std::find(std::begin(api),std::end(api),name)!=std::end(api)) color = engine;
                else if (next<n && s[next]=='(') color = call;
            } else if (std::isdigit(c) || (c=='.' && i<n && std::isdigit((unsigned char)s[i]))) {
                bool hex = c=='0' && i<n && (s[i]=='x' || s[i]=='X');
                if (hex) ++i;
                bool dot = c=='.';
                while (i<n) {
                    unsigned char ch = s[i];
                    if (hex ? std::isxdigit(ch) : std::isdigit(ch)) ++i;
                    else if (ch=='.' && !dot && s.substr(i,2)!="..") { dot=true; ++i; }
                    else break;
                }
                if (i<n && std::tolower((unsigned char)s[i])==(hex?'p':'e')) {
                    ++i;
                    if (i<n && (s[i]=='-' || s[i]=='+')) ++i;
                    while (i<n && std::isdigit((unsigned char)s[i])) ++i;
                }
                color = number;
            } else if (left.find(c)!=View::npos) stack.push_back(start);
            else if (right.find(c)!=View::npos && !stack.empty() &&
                     left.find(s[stack.back()])==right.find(c)) {
                pair[start]=stack.back();
                pair[stack.back()]=start;
                stack.pop_back();
            } else if (c>=128) {
                while (i<n && (s[i]&0xc0)==0x80) ++i;
            }
            tokens.push_back({start,i,color});
        }
    }

    int Row(int offset) const {
        return int(std::upper_bound(lines.begin(),lines.end(),offset)-lines.begin())-1;
    }

    static int ErrorNumber(const std::string& log) {
        if (log.find("[Compile Error]")!=0 && log.find("[Lua Error]")!=0) return 0;
        auto pos = log.find("]:");
        int line = 0;
        if (pos!=std::string::npos) std::sscanf(log.c_str()+pos+2,"%d:",&line);
        return line;
    }

    void GoTo(int line, const std::string& text) {
        Parse(text);
        if (line<1 || line>int(lines.size())) return;
        errorLine = line;
        jump = lines[line-1];
        length = 0;
    }

    static void Indent(ImGuiInputTextCallbackData& d) {
        View s(d.Buf,d.CursorPos-1);
        auto line = s.substr(s.rfind('\n')+1);
        size_t first = line.find_first_not_of(" \t");
        std::string indent(line.substr(0,first));
        if (first!=View::npos) {
            line.remove_prefix(first);
            line = line.substr(0,line.find("--"));
            line = line.substr(0,line.find_last_not_of(" \t\r")+1);
            auto ends = [&](View suffix) {
                if (line.size()<suffix.size()) return false;
                auto at = line.size()-suffix.size();
                return line.substr(at)==suffix && (!at || !word(line[at-1]));
            };
            if (ends("then") || ends("do") || ends("else") || ends("repeat") ||
                (!line.empty() && (line.back()=='{' ||
                (line.back()==')' && line.find("function")!=View::npos)))) indent += "  ";
        }
        if (!indent.empty()) d.InsertChars(d.CursorPos,indent.c_str());
    }

    static void Complete(ImGuiInputTextCallbackData& d) {
        View s(d.Buf,d.BufTextLen);
        int end = d.HasSelection() ? std::min(d.SelectionStart,d.SelectionEnd) : d.CursorPos;
        int start = end;
        while (start && word(s[start-1])) --start;
        if (start==end) return;
        int last = d.HasSelection() ? std::max(d.SelectionStart,d.SelectionEnd) : d.CursorPos;
        auto prefix = s.substr(start,end-start);
        auto current = s.substr(start,last-start);
        View first, choice;
        for (auto name : api) {
            if (name.substr(0,prefix.size())!=prefix || name.size()==prefix.size()) continue;
            if (first.empty()) first=name;
            if (name>current) { choice=name; break; }
        }
        if (choice.empty()) choice=first;
        if (choice.empty() || choice==current) return;
        if (last>end) d.DeleteChars(end,last-end);
        d.InsertChars(end,choice.data()+prefix.size(),choice.data()+choice.size());
        d.SelectionStart=end;
        d.CursorPos=d.SelectionEnd=start+int(choice.size());
    }

    static int Callback(ImGuiInputTextCallbackData* data) {
        auto& d = *data;
        auto& e = *static_cast<LuaEditor*>(d.UserData);
        if (d.EventFlag==ImGuiInputTextFlags_CallbackResize) {
            e.source->resize(d.BufTextLen);
            d.Buf=e.source->data();
            return 0;
        }
        if (e.jump>=0) {
            int at = std::min(e.jump,d.BufTextLen);
            int end = std::min(d.BufTextLen,at+e.length);
            if (e.substitute) {
                if (View(d.Buf+at,end-at)==e.query) {
                    d.DeleteChars(at,end-at);
                    d.InsertChars(at,e.replacement);
                    end=at+int(std::strlen(e.replacement));
                }
                e.substitute=false;
                e.match=-1;
            }
            d.SelectionStart=at;
            d.CursorPos=d.SelectionEnd=end;
            e.jump=-1;
        } else if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Space,false)) {
            Complete(d);
        } else if (d.EventFlag==ImGuiInputTextFlags_CallbackEdit && d.CursorPos>0 &&
                   d.Buf[d.CursorPos-1]=='\n' && !ImGui::GetIO().KeyCtrl &&
                   (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))) {
            Indent(d);
        }
        e.cursor=d.CursorPos;
        return 0;
    }

    void Find(const std::string& text, bool previous) {
        if (!*query) return;
        size_t at = match<0 ? size_t(cursor) : size_t(match);
        size_t pos;
        if (previous) {
            pos = at ? text.rfind(query,at-1) : std::string::npos;
            if (pos==std::string::npos) pos=text.rfind(query);
        } else {
            pos=text.find(query,at+(match<0 ? 0 : std::strlen(query)));
            if (pos==std::string::npos) pos=text.find(query);
        }
        missed=pos==std::string::npos;
        match=missed ? -1 : int(pos);
        jump=match;
        length=int(std::strlen(query));
    }

    void Tools(const std::string& text) {
        ImGui::SameLine();
        bool find = ImGui::Button(ICON_FA_MAGNIFYING_GLASS "  Find");
        ImGui::SetItemTooltip("Find (Ctrl+F) or replace (Ctrl+H)");
        if (find || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_F) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_H)) {
            searching=focusFind=true;
            replace=ImGui::IsKeyPressed(ImGuiKey_H);
            missed=false;
            match=-1;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape,false)) {
            searching=false;
            // Escape exits the editor without reverting everything typed since focus.
            if (ImGui::GetActiveID()==inputId) ImGui::ClearActiveID();
        }
        if (searching && ImGui::IsKeyPressed(ImGuiKey_F3,false)) Find(text,ImGui::GetIO().KeyShift);
        if (ImGui::GetWindowWidth()>460) {
            int row=Row(cursor);
            int column=1;
            for (int i=lines[row]; i<cursor && i<int(snapshot.size()); ++i)
                if ((snapshot[i]&0xc0)!=0x80) ++column;
            ImGui::SameLine();
            ImGui::TextDisabled("Ln %d   Col %d",row+1,column);
        }
    }

    void SearchBar(const std::string& text) {
        if (!searching) return;
        if (focusFind) { ImGui::SetKeyboardFocusHere(); focusFind=false; }
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x-210);
        bool enter=ImGui::InputTextWithHint("##Query","Find exact text",query,sizeof(query),
            ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_AutoSelectAll);
        if (ImGui::IsItemEdited()) { match=-1; missed=false; }
        if (enter) Find(text,ImGui::GetIO().KeyShift);
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_ARROW_UP)) Find(text,true);
        ImGui::SetItemTooltip("Previous (Shift+F3)");
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_ARROW_DOWN)) Find(text,false);
        ImGui::SetItemTooltip("Next (F3)");
        ImGui::SameLine();
        if (ImGui::Button("Replace")) replace=!replace;
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_XMARK)) searching=false;
        if (replace) {
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x-135);
            ImGui::InputTextWithHint("##Replacement","Replace with",replacement,sizeof(replacement));
            ImGui::SameLine();
            if (ImGui::Button("Replace match")) {
                if (match<0) Find(text,false);
                if (match>=0) { jump=match; substitute=true; }
            }
        }
        if (missed) ImGui::TextColored({1,.55f,.5f,1},"No match");
    }

    // ImGui 1.92 implements multiline input as a child window. Keep native editing,
    // selection and caret drawing, then paint only the visible syntax runs.
    void Paint(ImGuiWindow& child, float gutter, bool active) {
        const auto& s=snapshot;
        auto* font=ImGui::GetFont();
        const float h=ImGui::GetFontSize();
        auto* state=ImGui::GetInputTextState(child.ChildId);
        float sx=active && state ? state->Scroll.x : 0;
        auto pad=ImGui::GetStyle().FramePadding;
        auto clip=child.InnerClipRect;
        float y0=child.Pos.y+pad.y-child.Scroll.y;
        int first=std::max(0,int((clip.Min.y-y0)/h));
        int last=std::min(int(lines.size()),int((clip.Max.y-y0)/h)+1);
        if (first>=last) return;
        auto* margin=ImGui::GetWindowDrawList();
        auto* draw=child.DrawList;
        const float edge=child.Pos.x;
        margin->PushClipRect({edge-gutter,clip.Min.y},{edge,clip.Max.y},true);
        margin->AddRectFilled({edge-gutter,clip.Min.y},{edge,clip.Max.y},IM_COL32(29,29,43,255));
        draw->PushClipRect(clip.Min,clip.Max,true);
        auto token=std::lower_bound(tokens.begin(),tokens.end(),lines[first],
            [](const Token& t,int offset){return t.end<=offset;});
        int bracket=-1;
        if (active) {
            if (cursor<int(pair.size()) && pair[cursor]>=0) bracket=cursor;
            else if (cursor>0 && cursor<=int(pair.size()) && pair[cursor-1]>=0) bracket=cursor-1;
        }
        int current=Row(cursor);
        for (int row=first; row<last; ++row) {
            float y=y0+row*h;
            bool error=row+1==errorLine, here=active && current==row;
            if (error || here) draw->AddRectFilled({edge,y},{clip.Max.x,y+h},
                error ? IM_COL32(255,65,85,40) : IM_COL32(152,126,255,22));
            const char* label=TextFormat("%d",row+1);
            margin->AddText({edge-9-ImGui::CalcTextSize(label).x,y},
                error ? IM_COL32(255,109,127,255) : here ? engine : IM_COL32(144,144,172,255),label);
            int begin=lines[row], end=row+1<int(lines.size()) ? lines[row+1]-1 : int(s.size());
            float x=edge+pad.x-sx;
            while (token!=tokens.end() && token->end<=begin) ++token;
            for (auto t=token; t!=tokens.end() && t->start<end && x<clip.Max.x; ++t) {
                int a=std::max(t->start,begin), b=std::min(t->end,end);
                const char* from=s.data()+a;
                const char* to=s.data()+b;
                float w=font->CalcTextSizeA(h,FLT_MAX,0,from,to).x;
                if (x+w>=edge) {
                    bool paired=bracket>=0 && (a==bracket || a==pair[bracket]);
                    if (paired) draw->AddRectFilled({x,y},{x+w,y+h},IM_COL32(111,89,190,220));
                    draw->AddText({x,y},paired ? IM_COL32_WHITE : t->color,from,to);
                }
                x+=w;
            }
        }
        draw->PopClipRect();
        margin->PopClipRect();
    }

    ImGuiID inputId=0;
    void Draw(std::string& text, float height) {
        Parse(text);
        source=&text;
        auto* parent=ImGui::GetCurrentWindow();
        float gutter=ImGui::CalcTextSize(TextFormat("%03d",int(lines.size()))).x+18;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX()+gutter);
        if (jump>=0) ImGui::SetKeyboardFocusHere();
        inputId=ImGui::GetID("##LuaEditor");
        ImGui::PushStyleColor(ImGuiCol_Text,IM_COL32(0,0,0,0));
        bool changed=ImGui::InputTextMultiline("##LuaEditor",text.data(),text.capacity()+1,{-1,height},
            ImGuiInputTextFlags_CallbackResize|ImGuiInputTextFlags_AllowTabInput|
            ImGuiInputTextFlags_CallbackAlways|ImGuiInputTextFlags_CallbackEdit,Callback,this);
        ImGui::PopStyleColor();
        if (changed) { Parse(text); match=-1; errorLine=0; missed=false; }
        if (!parent->DC.ChildWindows.empty()) {
            auto* child=parent->DC.ChildWindows.back();
            if (child->ChildId==inputId && !child->SkipItems) Paint(*child,gutter,ImGui::IsItemActive());
        }
    }
};

} // namespace studio
