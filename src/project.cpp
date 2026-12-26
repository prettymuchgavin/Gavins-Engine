#include "project.hpp"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <tuple>

namespace studio {
namespace fs=std::filesystem;
namespace {
template<class T> bool Same(const T& a,const T& b) {
    return a.name==b.name && std::equal(a.pos,a.pos+3,b.pos) &&
        std::equal(a.rot,a.rot+3,b.rot) && std::equal(a.scale,a.scale+3,b.scale);
}
bool Same(const SceneObject& a,const SceneObject& b) {
    return Same<SceneObject>(a,b) && a.tag==b.tag && a.solid==b.solid && a.modelName==b.modelName;
}
bool Same(const ModelPrimitive& a,const ModelPrimitive& b) {
    return Same<ModelPrimitive>(a,b) && a.type==b.type && std::equal(a.color,a.color+4,b.color);
}
bool Same(const AudioClip& a,const AudioClip& b) {
    return a.name==b.name && a.sampleRate==b.sampleRate && a.bits==b.bits &&
        a.autoPlayLoop==b.autoPlayLoop && a.pcm==b.pcm;
}
bool Same(const ModelDef& a,const ModelDef& b);
template<class T> bool ListEqual(const std::vector<T>& a,const std::vector<T>& b) {
    return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),
        [](const T& x,const T& y){return Same(x,y);});
}
bool Same(const ModelDef& a,const ModelDef& b) {
    return a.name==b.name && a.useTexture==b.useTexture && a.pixels==b.pixels &&
           ListEqual(a.primitives,b.primitives) && a.clips==b.clips;
}
bool Equal(const Cartridge& a,const Cartridge& b) {
    return a.title==b.title && a.luaCode==b.luaCode && a.steamAppId==b.steamAppId &&
        a.jitterAmount==b.jitterAmount && a.fogStart==b.fogStart && a.fogEnd==b.fogEnd &&
        std::equal(a.fogColor,a.fogColor+3,b.fogColor) &&
        ListEqual(a.scene,b.scene) && ListEqual(a.models,b.models);
}
constexpr auto prefs=".studio/preferences.txt";
constexpr auto versions=".studio/versions";
constexpr auto recoveries=".studio/recovery";

fs::path NamedCopy(const char* folder,const std::string& name) {
    std::string label;
    for (unsigned char c:name) {
        if (label.size()>=64) break;
        label+=std::isalnum(c) || c=='-' ? char(c) : '_';
    }
    SYSTEMTIME t;
    GetLocalTime(&t);
    char stamp[100];
    static unsigned serial=0;
    std::snprintf(stamp,sizeof(stamp),"%04u-%02u-%02u_%02u-%02u-%02u-%03u_%lu-%u_",
        t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,GetCurrentProcessId(),++serial);
    return fs::path(folder)/(stamp+label+".g3d");
}

// Never truncate a destination. Flush a unique sibling first, then replace in one move.
bool Write(const fs::path& path,const std::string& bytes,bool replace,bool backup,std::string& error) {
    std::error_code ec;
    if (!path.parent_path().empty()) fs::create_directories(path.parent_path(),ec);
    if (ec) { error=ec.message(); return false; }
    auto temp=path;
    temp+=L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64())+L".tmp";
    HANDLE file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file==INVALID_HANDLE_VALUE) { error="Cannot create a temporary file beside the destination."; return false; }
    DWORD wrote=0;
    bool ok=bytes.size()<=MAXDWORD && WriteFile(file,bytes.data(),DWORD(bytes.size()),&wrote,nullptr)
         && wrote==bytes.size() && FlushFileBuffers(file);
    if (!CloseHandle(file)) ok=false;
    if (!ok) error="Cannot finish writing. Check free space and permissions.";
    if (ok && backup && fs::exists(path,ec)) {
        fs::create_directories(versions,ec);
        if (ec || !fs::copy_file(path,NamedCopy(versions,path.stem().string()),fs::copy_options::none,ec)) {
            error="Backup failed. The original is unchanged.";
            ok=false;
        }
    }
    if (ok && (ec || !MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH |
                                  (replace ? MOVEFILE_REPLACE_EXISTING : 0)))) {
        error="Cannot replace this file. Check permissions or use Save As.";
        ok=false;
    }
    if (!ok) DeleteFileW(temp.c_str());
    return ok;
}
}

Snapshot::Snapshot(const Cartridge& c,const Snapshot* previous) {
    data.title=c.title; data.luaCode=c.luaCode; data.steamAppId=c.steamAppId;
    data.models=c.models; data.scene=c.scene;
    std::copy_n(c.fogColor,3,data.fogColor);
    data.fogStart=c.fogStart; data.fogEnd=c.fogEnd; data.jitterAmount=c.jitterAmount;
    if (previous && ListEqual(*previous->clips,c.audio)) clips=previous->clips;
    else clips=std::make_shared<const std::vector<AudioClip>>(c.audio);
}
bool Snapshot::Matches(const Cartridge& cart) const {
    return Equal(data,cart) && ListEqual(*clips,cart.audio);
}
void Snapshot::Restore(Cartridge& cart) const { cart=data; cart.audio=*clips; }

Project::Project() {
    std::ifstream file(prefs);
    Settings s;
    if (file>>s.autosave>>s.minutes>>s.backups>>s.zoom>>s.grid &&
        s.minutes>=1 && s.minutes<=30 && s.zoom>=.5f && s.zoom<=3) settings=s;
}
bool Project::Preferences(const Settings& s) {
    std::ostringstream out;
    out<<s.autosave<<' '<<s.minutes<<' '<<s.backups<<' '<<s.zoom<<' '<<s.grid<<'\n';
    if (!Write(prefs,out.str(),true,false,warning)) return false;
    settings=s; nextCopy=0; warning.clear();
    return true;
}
void Project::RemoveRecovery() {
    if (recovery.empty()) return;
    std::error_code ec;
    fs::remove(recovery,ec);
    recovery.clear();
}
void Project::Discard() { RemoveRecovery(); }
void Project::Begin(const Cartridge& cart,const std::string& path,double now) {
    RemoveRecovery();
    states={std::make_shared<Snapshot>(cart,nullptr)};
    saved=path.empty() ? nullptr : states.front();
    diskPath=path;
    std::error_code ec;
    if (!path.empty()) diskTime=fs::last_write_time(path,ec);
    dirty=recoveryDue=!saved;
    group=0; index=0;
    nextCopy=now+settings.minutes*60;
    warning.clear();
}
void Project::Track(const Cartridge& cart,unsigned active) {
    if (states.empty()) return;
    if (states[index]->Matches(cart)) {
        if (!active || group!=active) group=0;
        return;
    }
    auto state=std::make_shared<Snapshot>(cart,states[index].get());
    states.resize(index+1);
    if (active && group==active && index>0 && states[index]!=saved) states[index]=state;
    else {
        states.push_back(state);
        if (states.size()>65) states.erase(states.begin());
        index=states.size()-1;
    }
    group=active;
    dirty=!saved || !saved->Matches(cart);
    recoveryDue=dirty;
    if (!dirty) RemoveRecovery();
}
bool Project::Step(Cartridge& cart,bool forward) {
    if (forward ? !CanRedo() : !CanUndo()) return false;
    if (forward) ++index; else --index;
    states[index]->Restore(cart);
    dirty=!saved || !saved->Matches(cart);
    group=0;
    recoveryDue=dirty;
    if (!dirty) RemoveRecovery();
    return true;
}
bool Project::Save(const Cartridge& cart,const std::string& path,bool replace,std::string& error) {
    if (IsCopy(path)) {
        error="Save outside the recovery and version folders.";
        return false;
    }
    std::error_code ec;
    bool same=path==diskPath;
    if (!replace && same && (fs::last_write_time(path,ec)!=diskTime || ec)) {
        error="The file changed on disk. Use Save As to choose a destination.";
        return false;
    }
    std::string json;
    if (!SaveCartridgeToString(cart,json,error) || !Write(path,json,replace||same,settings.backups,error)) return false;
    Track(cart,0);
    saved=states[index];
    diskPath=path; diskTime=fs::last_write_time(path,ec);
    dirty=recoveryDue=false;
    warning.clear(); RemoveRecovery();
    return true;
}
bool Project::Tick(const Cartridge& cart,double now) {
    if (!settings.autosave || !recoveryDue || now<nextCopy) return false;
    nextCopy=now+settings.minutes*60;
    const bool updating=!recovery.empty();
    auto target=updating ? recovery : NamedCopy(recoveries,cart.title);
    std::string json,err;
    if (!SaveCartridgeToString(cart,json,err) || !Write(target,json,updating,false,err)) {
        warning="Autosave failed: "+err;
        return false;
    }
    recovery=target;
    warning.clear();
    recoveryDue=false;
    return true;
}
bool Project::IsCopy(const std::string& path) {
    std::error_code ec;
    auto parent=fs::absolute(path,ec).parent_path();
    if (ec) return false;
    for (auto folder:{recoveries,versions})
        if (fs::equivalent(parent,folder,ec) && !ec) return true;
    return false;
}
std::vector<std::string> Project::Copies(bool recoveryFiles) {
    std::vector<std::string> result;
    std::error_code ec;
    for (fs::directory_iterator it(recoveryFiles?recoveries:versions,ec),end; !ec && it!=end; it.increment(ec)) {
        if (it->path().extension()==".g3d" && it->is_regular_file(ec))
            result.push_back(it->path().generic_string());
    }
    std::sort(result.rbegin(),result.rend());
    return result;
}
}
