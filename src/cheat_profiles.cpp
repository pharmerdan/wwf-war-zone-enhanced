#include "cheat_profiles.h"
#include "war_zone_cheats.h"

#include <fstream>
#include <iomanip>
#include <iterator>
#include <set>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace wwf::cheats {
namespace {
constexpr unsigned max_profiles = 32;
constexpr unsigned max_cheats = 128;
constexpr char old_header[] = "WWF-WAR-ZONE-CHEATS-1 SLUS-00495-REV1";
constexpr char header[] = "WWF-WAR-ZONE-CHEATS-2 SLUS-00495-REV1";
constexpr size_t max_bytes = 4 * 1024 * 1024;

bool fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}
} // namespace

bool prepare(const Library& library, gameshark::Program& program, std::string& error) {
    if (library.profiles.size() > max_profiles || library.active >= library.profiles.size())
        return fail(error, "Invalid profile count or active profile");
    gameshark::Program active;
    std::set<std::string> profile_names;
    for (size_t i = 0; i < library.profiles.size(); ++i) {
        const auto& profile = library.profiles[i];
        if (profile.builtins & ~builtins::supported) return fail(error, "Unknown built-in cheat flag");
        if (profile.name.empty() || profile.name.size() > 80 ||
            !profile_names.insert(profile.name).second || profile.cheats.size() > max_cheats)
            return fail(error, "Use unique profile names and at most 128 cheats per profile");
        std::vector<bool> occupied(gameshark::ram_size);
        size_t profile_writes = 0;
        for (const auto& cheat : profile.cheats) {
            if (cheat.name.empty() || cheat.name.size() > 80 ||
                cheat.group.size() > 80 || cheat.description.size() > 1024)
                return fail(error, "Use a cheat name and keep names, groups and descriptions within their limits");
            gameshark::Program compiled;
            if (!gameshark::compile(cheat.codes, compiled, error)) {
                error = profile.name + " / " + cheat.name + ": " + error;
                return false;
            }
            if (!cheat.enabled) continue;
            if (!gameshark::claim(compiled, occupied))
                return fail(error, profile.name + " / " + cheat.name + " overlaps another enabled cheat");
            for (const auto& operation : compiled) profile_writes += operation.writes.size();
            if (profile_writes > 8192)
                return fail(error, "The profile exceeds 8192 enabled writes");
            if (i == library.active)
                active.insert(active.end(), std::make_move_iterator(compiled.begin()),
                              std::make_move_iterator(compiled.end()));
        }
    }
    program = std::move(active);
    error.clear();
    return true;
}

bool load(const std::filesystem::path& path, Library& result, std::string& error) {
    std::error_code ec;
    auto size = std::filesystem::file_size(path, ec);
    if (ec || size > max_bytes) return fail(error, "Cannot read cheat list or file exceeds 4 MiB");
    std::ifstream input(path, std::ios::binary);
    std::string first_line;
    std::getline(input, first_line);
    if (!first_line.empty() && first_line.back() == '\r') first_line.pop_back();
    if (first_line != header && first_line != old_header)
        return fail(error, "Expected a War Zone USA Rev 1 cheat list");
    const bool has_builtins = first_line == header;
    Library data;
    data.profiles.clear();
    unsigned profiles;
    if (!(input >> data.active >> profiles) || profiles > max_profiles)
        return fail(error, "Invalid cheat list header");
    for (unsigned i = 0; i < profiles; ++i) {
        Profile profile;
        unsigned count;
        if (!(input >> std::quoted(profile.name) >> count) || count > max_cheats)
            return fail(error, "Invalid profile entry");
        if (has_builtins && !(input >> profile.builtins)) return fail(error, "Invalid built-in cheat flags");
        for (unsigned n = 0; n < count; ++n) {
            Cheat cheat;
            unsigned enabled;
            if (!(input >> enabled >> std::quoted(cheat.name) >> std::quoted(cheat.group) >>
                  std::quoted(cheat.description) >> std::quoted(cheat.codes)) || enabled > 1)
                return fail(error, "Invalid cheat entry");
            cheat.enabled = enabled == 1;
            profile.cheats.push_back(std::move(cheat));
        }
        data.profiles.push_back(std::move(profile));
    }
    if (input >> std::ws && !input.eof()) return fail(error, "Unexpected data at the end of the list");
    gameshark::Program ignored;
    if (!prepare(data, ignored, error)) return false;
    result = std::move(data);
    return true;
}

bool save(const std::filesystem::path& path, const Library& library, std::string& error) {
    gameshark::Program ignored;
    if (!prepare(library, ignored, error)) return false;
    auto temp = path;
    temp += ".tmp";
    std::ofstream output(temp, std::ios::binary | std::ios::trunc);
    output << header << '\n' << library.active << ' ' << library.profiles.size() << '\n';
    for (const auto& profile : library.profiles) {
        output << std::quoted(profile.name) << ' ' << profile.cheats.size() << ' ' << profile.builtins << '\n';
        for (const auto& cheat : profile.cheats) {
            output << cheat.enabled << ' ' << std::quoted(cheat.name) << ' ' <<
                std::quoted(cheat.group) << ' ' << std::quoted(cheat.description) << ' ' <<
                std::quoted(cheat.codes) << '\n';
        }
    }
    const auto length = output.tellp();
    output.close();
    std::error_code ec;
    if (!output || length < 0 || static_cast<uint64_t>(length) > max_bytes) {
        std::filesystem::remove(temp, ec);
        return fail(error, "Could not write cheat list or list exceeds 4 MiB");
    }
#ifdef _WIN32
    const bool replaced = MoveFileExW(temp.c_str(), path.c_str(),
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::filesystem::rename(temp, path, ec);
    const bool replaced = !ec;
#endif
    if (!replaced) {
        std::filesystem::remove(temp, ec);
        return fail(error, "Could not replace cheat list");
    }
    error.clear();
    return true;
}

} // namespace wwf::cheats
