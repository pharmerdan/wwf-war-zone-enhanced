#pragma once

#include "gameshark.h"

#include <filesystem>
#include <string>
#include <vector>

namespace wwf::cheats {

struct Cheat {
    std::string name, group, description, codes;
    bool enabled = false;
};

struct Profile {
    std::string name;
    std::vector<Cheat> cheats;
    unsigned builtins = 0;
};

struct Library {
    unsigned active = 0;
    std::vector<Profile> profiles{{"Default", {}}};
};

bool prepare(const Library& library, gameshark::Program& program, std::string& error);
bool load(const std::filesystem::path& path, Library& result, std::string& error);
bool save(const std::filesystem::path& path, const Library& library, std::string& error);

} // namespace wwf::cheats
