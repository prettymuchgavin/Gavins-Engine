#pragma once
#include "cartridge.hpp"
#include <filesystem>
#include <memory>
#include <vector>

namespace studio {
struct Settings {
    int minutes=3;
    bool autosave=true, backups=true, grid=true;
    float zoom=1;
};

struct Snapshot {
    // Audio can dwarf the rest of a project. Share it between non-audio edits.
    Cartridge data;
    std::shared_ptr<const std::vector<AudioClip>> clips;
    Snapshot(const Cartridge& cart,const Snapshot* previous);
    bool Matches(const Cartridge& cart) const;
    void Restore(Cartridge& cart) const;
};

class Project {
    using State=std::shared_ptr<Snapshot>;
    std::vector<State> states;
    State saved;
    size_t index=0;
    unsigned group=0;
    bool recoveryDue=false;
    double nextCopy=0;
    std::filesystem::path recovery;
    std::string diskPath;
    std::filesystem::file_time_type diskTime{};
    void RemoveRecovery();
public:
    Settings settings;
    bool dirty=false;
    std::string warning;
    Project();
    bool Preferences(const Settings& options);
    void Begin(const Cartridge& cart,const std::string& path,double now);
    void Track(const Cartridge& cart,unsigned active);
    bool CanUndo() const { return index>0; }
    bool CanRedo() const { return index+1<states.size(); }
    bool Step(Cartridge& cart,bool forward);
    bool Save(const Cartridge& cart,const std::string& path,bool replace,std::string& error);
    bool Tick(const Cartridge& cart,double now);
    void Discard();
    static std::vector<std::string> Copies(bool recoveryFiles);
    static bool IsCopy(const std::string& path);
};
}
