// Run with the project root as working directory. Never use real Studio state.
#include "project.hpp"
#include "motion.hpp"
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>

int main() {
    namespace fs=std::filesystem;
    using namespace studio;
    auto root=fs::current_path();
    auto temp=root/"build"/("project-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(temp)) return 1;
    fs::current_path(temp);
    Cartridge c=CreateDefaultCartridge(),loaded;
    {
        MotionClip clip;
        clip.name="test";
        clip.tracks.resize(1);
        PartKey last;
        last.frame=24; last.angles[1]=360; last.stretch[2]=3;
        motion::Put(clip.tracks[0],last);
        motion::Put(clip.tracks[0],{});
        motion::Put(clip.tracks[0],last);
        assert(clip.tracks[0].size()==2);
        auto middle=motion::Sample(clip,0,12);
        assert(middle.angles[1]==180 && middle.stretch[2]==2);
        clip.easing=1;
        assert(motion::Sample(clip,0,6).angles[1]==56.25f);
        clip.easing=2;
        assert(motion::Sample(clip,0,23).angles[1]==0);
        float frame=12;
        assert(motion::Advance(frame,.5f,2,clip,true) && frame==12);
        assert(!motion::Advance(frame,1,1,clip,false) && frame==24);
        std::string failure;
        assert(LoadCartridgeFromString(R"({"models":[{"name":"legacy"}]})",loaded,failure));
        assert(loaded.models.at(0).clips.empty());
    }
    Project p;
    std::string err;
    p.Begin(c,"",0);
    assert(p.dirty && !p.Tick(c,179) && p.Tick(c,180));
    auto recovery=p.Copies(true);
    assert(recovery.size()==1 && LoadCartridge(recovery[0],loaded,err) && loaded.luaCode==c.luaCode);
    assert(loaded.models.front().clips==c.models.front().clips && c.models.front().clips.size()==4);
    assert(!p.Save(c,recovery[0],true,err) && p.dirty);
    Project restarted;
    assert(restarted.Copies(true)==recovery);
    const char* file="cartridges/game.g3d";
    assert(p.Save(c,file,false,err) && !p.dirty && p.Copies(true).empty());
    const auto title=c.title;
    c.title="edited"; p.Track(c,5);
    c.title+=" again"; p.Track(c,5);
    assert(p.Step(c,false) && c.title==title && !p.dirty);
    assert(p.Step(c,true) && c.title=="edited again" && p.dirty);
    assert(p.Save(c,file,false,err));
    auto backups=p.Copies(false);
    assert(backups.size()==1 && LoadCartridge(backups[0],loaded,err) && loaded.title==title);
    c.luaCode="-- test"; p.Track(c,0);
    c.models[0].pixels[0]=42; p.Track(c,0);
    c.scene.clear(); p.Track(c,0);
    c.audio.push_back({}); c.audio[0].pcm={0,17,255}; p.Track(c,0);
    c.fogStart++; p.Track(c,0);
    for (int i=0;i<5;++i) assert(p.Step(c,false));
    assert(!p.dirty && !c.scene.empty() && c.audio.empty());
    for (int i=0;i<5;++i) assert(p.Step(c,true));
    assert(c.audio[0].pcm[2]==255 && c.models[0].pixels[0]==42);
    assert(p.Tick(c,360));
    auto time=fs::last_write_time(file);
    fs::last_write_time(file,time+std::chrono::seconds(10));
    assert(!p.Save(c,file,false,err) && p.dirty);
    assert(LoadCartridge(file,loaded,err) && loaded.title=="edited again");
    assert(!p.Save(c,"cartridges",true,err) && p.dirty);
    assert(!p.Copies(true).empty());
    assert(p.Save(c,file,true,err) && p.Copies(false).size()==2);
    assert(LoadCartridge(file,loaded,err) && loaded.audio[0].pcm==c.audio[0].pcm);
    assert(!loaded.models[0].useTexture && loaded.models[0].pixels[0]==42);
    c.title="new edit";
    p.Track(c,0);
    assert(p.Tick(c,600));
    c.title="changed again";
    p.Track(c,0);
    assert(p.Tick(c,900) && p.Copies(true).size()==1);
    assert(LoadCartridge(p.Copies(true).front(),loaded,err) && loaded.title==c.title);
    p.Discard();
    assert(p.Copies(true).empty());
    Settings settings;
    settings.minutes=7; settings.grid=false; settings.zoom=1.25f;
    assert(p.Preferences(settings));
    Project prefs;
    assert(prefs.settings.minutes==7 && !prefs.settings.grid && prefs.settings.zoom==1.25f);
    fs::current_path(root);
    fs::remove_all(temp);
    std::cout<<"Project safety tests passed\n";
}
