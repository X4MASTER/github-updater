#pragma once
#include <Geode/Geode.hpp>

// Everything the updater saves lives here, so each key name exists in one place
namespace store {
    using namespace geode::prelude;

    // Written to disk now, so it survives a forced close
    inline void save() { (void)Mod::get()->saveData(); }

    // The version of a mod the user chose to skip
    inline std::string skipped(std::string const& id) {
        return Mod::get()->getSavedValue<std::string>("skip-" + id);
    }
    inline void setSkipped(std::string const& id, std::string const& tag) {
        Mod::get()->setSavedValue<std::string>("skip-" + id, tag);
        save();
    }

    // The copy of the previous file kept for rollback, and which version replaced it
    inline bool hasBackup(std::string const& id) {
        return Mod::get()->getSavedValue<bool>("backup-" + id);
    }
    inline std::string backupFrom(std::string const& id) {
        return Mod::get()->getSavedValue<std::string>("from-" + id);
    }
    inline void setBackup(std::string const& id, bool has, std::string const& from = "") {
        Mod::get()->setSavedValue<bool>("backup-" + id, has);
        if (has) Mod::get()->setSavedValue<std::string>("from-" + id, from);
        save();
    }

    // Mods switched off in the My mods screen
    inline bool isOff(std::string const& id) {
        return Mod::get()->getSavedValue<bool>("off-" + id);
    }
    inline void setOff(std::string const& id, bool off) {
        Mod::get()->setSavedValue<bool>("off-" + id, off);
        save();
    }

    // The mod ID found in a linked repo's mod.json
    inline std::string repoId(std::string const& repo) {
        return Mod::get()->getSavedValue<std::string>("repo-id-" + repo);
    }
    inline void setRepoId(std::string const& repo, std::string const& id) {
        Mod::get()->setSavedValue<std::string>("repo-id-" + repo, id);
        save();
    }

    // Newest first, kept short
    inline std::string history() {
        return Mod::get()->getSavedValue<std::string>("history");
    }
    inline void addHistory(std::string const& line) {
        auto text = "- " + line + "\n" + history();
        Mod::get()->setSavedValue<std::string>("history", text.substr(0, 2000));
    }
}
