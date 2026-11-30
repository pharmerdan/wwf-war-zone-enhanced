#include "prompt5.h"
#include "cheat_profiles.h"
#include "war_zone_cheats.h"

#include "mod_plugins.h"
#include "iso_reader.h"
#include "psx_sha256.h"

#ifdef RECOMP_LAUNCHER
#include "imgui.h"
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <memory>
#include <utility>

namespace {
using namespace wwf::cheats;
std::filesystem::path profile_path;
Library library;
struct ActiveCheats {
    wwf::gameshark::Program program;
    unsigned builtins = 0;
};
std::shared_ptr<const ActiveCheats> active_cheats;
std::atomic<bool> cheats_suspended{false};
std::atomic<int> cheat_disc_status{0};
std::string error;

bool activate(Library candidate, bool persist) {
    auto active = std::make_shared<ActiveCheats>();
    if (!prepare(candidate, active->program, error)) return false;
    active->builtins = candidate.profiles[candidate.active].builtins;
    if (persist && !save(profile_path, candidate, error)) return false;
    library = std::move(candidate);
    std::atomic_store(&active_cheats, std::shared_ptr<const ActiveCheats>(std::move(active)));
    return true;
}
} // namespace

void wwf_prompt5_init(const std::filesystem::path& executable_dir) {
    profile_path = executable_dir / "war-zone-cheats.txt";
    std::error_code ec;
    if (!std::filesystem::exists(profile_path, ec) && !ec) return;
    Library candidate;
    if (load(profile_path, candidate, error) && activate(std::move(candidate), false)) {
        const auto active = std::atomic_load(&active_cheats);
        std::fprintf(stdout, "War Zone: cheat profile loaded (%zu custom operations, built-in mask 0x%x)\n",
                     active->program.size(), active->builtins);
    } else {
        std::fprintf(stderr, "War Zone: cheat profile disabled: %s\n", error.c_str());
    }
}

bool wwf_cheats_verify_disc(const std::string& mounted_disc) {
    // Match the boot executable SHA-256 recorded in disc_probe.json.
    static constexpr std::array<uint8_t, 32> rev1{
        0x7c, 0xc4, 0x2f, 0x33, 0x0f, 0x59, 0xe2, 0xa9, 0x16, 0x69, 0x15, 0x6b,
        0x7a, 0x65, 0x32, 0x93, 0xe8, 0xea, 0x6d, 0x7b, 0xa8, 0xca, 0xf1, 0xf0,
        0x75, 0x17, 0xa8, 0xe9, 0xc9, 0xc4, 0x0e, 0xa7};
    PS1::ISOReader disc;
    bool compatible = false;
    if (disc.Open(mounted_disc)) {
        constexpr const char* exe = "SLUS_004.95";
        const size_t size = disc.GetFileSize(exe);
        if (size && size < 2 * 1024 * 1024) {
            std::vector<uint8_t> data(size);
            if (disc.ReadFile(exe, data.data(), size) == size) {
                std::array<uint8_t, 32> sha{};
                psx_sha256_compute(data.data(), data.size(), sha.data());
                compatible = sha == rev1;
            }
        }
    }
    cheat_disc_status.store(compatible ? 1 : -1, std::memory_order_relaxed);
    std::fprintf(stdout, "War Zone: GameShark disc compatibility %s\n",
                 compatible ? "USA Rev 1 executable verified" : "check failed; cheats disabled");
    return compatible;
}

bool wwf_match_clock(uint32_t& ticks) {
    if (cheat_disc_status.load(std::memory_order_relaxed) != 1 ||
        !psx_mod_game_started())
        return false;
    return wwf::builtins::read_match_clock(psx_mod_read_word, ticks);
}

void wwf_cheats_vblank() {
    static const wwf::gameshark::Memory bus{
        psx_mod_read_byte, psx_mod_read_half, psx_mod_write_byte, psx_mod_write_half};
    if (cheats_suspended.load(std::memory_order_relaxed) ||
        cheat_disc_status.load(std::memory_order_relaxed) != 1) return;
    auto active = std::atomic_load(&active_cheats);
    if (!active) return;
    wwf::gameshark::apply(active->program, bus);
    static const wwf::builtins::Memory guest{psx_mod_read_word, psx_mod_write_word};
    wwf::builtins::apply(active->builtins, guest);
}

extern "C" int wwf_cheats_session_enabled() {
    return !cheats_suspended.load(std::memory_order_relaxed);
}

extern "C" void wwf_cheats_set_session_enabled(int enabled) {
    cheats_suspended.store(!enabled, std::memory_order_relaxed);
}

void wwf_cheats_draw() {
#ifdef RECOMP_LAUNCHER
    static int selected = -1;
    static std::array<char, 81> name{}, group{}, new_profile{};
    static std::array<char, 1025> description{}, exchange_path{};
    static std::array<char, 16385> codes{};
    static std::string group_filter;
    auto edit = [](int index) {
        selected = index;
        auto copy = [](auto& to, const std::string& from) {
            std::snprintf(to.data(), to.size(), "%s", from.c_str());
        };
        const auto& profile = library.profiles[library.active];
        const Cheat cheat = index < 0 ? Cheat{} : profile.cheats[index];
        copy(name, cheat.name);
        copy(group, cheat.group);
        copy(description, cheat.description);
        copy(codes, cheat.codes);
    };

    ImGui::TextUnformatted("GameShark - USA Rev 1 (SLUS-00495)");
    ImGui::TextWrapped("Cheats run once per guest VBlank in offline play. "
                       "Disabling a code stops future writes. Previous changes can persist in game saves.");
    if (cheat_disc_status.load(std::memory_order_relaxed) < 0)
        ImGui::TextWrapped("The mounted executable failed the USA Rev 1 check. Cheats are disabled.");
    if (!error.empty()) ImGui::TextColored(ImVec4(1.0f, .51f, .32f, 1), "%s", error.c_str());
    if (ImGui::BeginCombo("Cheat profile", library.profiles[library.active].name.c_str())) {
        for (unsigned i = 0; i < library.profiles.size(); ++i) {
            if (ImGui::Selectable(library.profiles[i].name.c_str(), i == library.active)) {
                auto candidate = library;
                candidate.active = i;
                if (activate(std::move(candidate), true)) { edit(-1); group_filter.clear(); }
            }
        }
        ImGui::EndCombo();
    }
    auto builtin = [](const wwf::builtins::Preset& preset, const char* label) {
        ImGui::PushID(static_cast<int>(preset.flag));
        bool enabled = (library.profiles[library.active].builtins & preset.flag) != 0;
        if (ImGui::Checkbox(label, &enabled)) {
            auto candidate = library;
            auto& flags = candidate.profiles[candidate.active].builtins;
            if (enabled) flags |= preset.flag;
            else flags &= ~preset.flag;
            activate(std::move(candidate), true);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", preset.description);
        ImGui::PopID();
    };
    if (!ImGui::BeginTabBar("Cheat pages")) return;
    if (ImGui::BeginTabItem("Built-in cheats")) {
        builtin(wwf::builtins::presets.front(), wwf::builtins::presets.front().label);
        builtin(wwf::builtins::presets.back(), wwf::builtins::presets.back().label);
        ImGui::Spacing();
        if (ImGui::BeginTable("Player cheats", 3, ImGuiTableFlags_RowBg |
                             ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthStretch, .6f);
            ImGui::TableSetupColumn("Infinite Health");
            ImGui::TableSetupColumn("Max Move Damage");
            ImGui::TableHeadersRow();
            for (unsigned player = 0; player < 4; ++player) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::Text("Player %u", player + 1);
                for (unsigned kind = 0; kind < 2; ++kind) {
                    ImGui::TableSetColumnIndex(static_cast<int>(kind + 1));
                    builtin(wwf::builtins::presets[1 + player * 2 + kind], "##enabled");
                }
            }
            ImGui::EndTable();
        }
        ImGui::Spacing();
        ImGui::TextWrapped("Infinite Health refills the green Power Meter. "
                           "Max Move Damage fills the lower meter and boosts strikes.");
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Custom codes")) {
    const auto cheats = library.profiles[library.active].cheats;
    if (ImGui::BeginCombo("Group", group_filter.empty() ? "All groups" : group_filter.c_str())) {
        if (ImGui::Selectable("All groups")) group_filter.clear();
        std::vector<std::string> groups;
        for (const auto& cheat : cheats)
            if (!cheat.group.empty() && std::find(groups.begin(), groups.end(), cheat.group) == groups.end())
                groups.push_back(cheat.group);
        for (const auto& entry : groups)
            if (ImGui::Selectable(entry.c_str(), group_filter == entry)) group_filter = entry;
        ImGui::EndCombo();
    }
    if (cheats.empty()) ImGui::TextDisabled("No cheats saved in this profile.");
    else ImGui::BeginChild("Cheats", ImVec2(0, 105), ImGuiChildFlags_Borders);
    for (int i = 0; i < static_cast<int>(cheats.size()); ++i) {
        const auto& cheat = cheats[i];
        if (!group_filter.empty() && group_filter != cheat.group) continue;
        ImGui::PushID(i);
        bool enabled = cheat.enabled;
        if (ImGui::Checkbox("##enabled", &enabled)) {
            auto candidate = library;
            candidate.profiles[candidate.active].cheats[i].enabled = enabled;
            activate(std::move(candidate), true);
        }
        ImGui::SameLine();
        if (ImGui::Selectable(cheat.name.c_str(), i == selected)) edit(i);
        ImGui::PopID();
    }
    if (!cheats.empty()) ImGui::EndChild();
    if (ImGui::Button("New cheat")) edit(-1);
    ImGui::InputText("Name", name.data(), name.size());
    ImGui::InputText("Group name", group.data(), group.size());
    ImGui::InputText("Description", description.data(), description.size());
    ImGui::TextUnformatted("GameShark codes (one per line)");
    ImGui::InputTextMultiline("##codes", codes.data(), codes.size(), ImVec2(0, 100));
    if (ImGui::Button("Save cheat")) {
        auto candidate = library;
        auto& entries = candidate.profiles[candidate.active].cheats;
        Cheat item{name.data(), group.data(), description.data(), codes.data(),
                   selected >= 0 && entries[selected].enabled};
        const int index = selected < 0 ? static_cast<int>(entries.size()) : selected;
        if (selected < 0) entries.push_back(std::move(item));
        else entries[index] = std::move(item);
        if (activate(std::move(candidate), true)) edit(index);
    }
    if (selected >= 0) {
        ImGui::SameLine();
        if (ImGui::Button("Remove cheat")) {
            auto candidate = library;
            auto& entries = candidate.profiles[candidate.active].cheats;
            entries.erase(entries.begin() + selected);
            if (activate(std::move(candidate), true)) edit(-1);
        }
    }
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Profiles & files")) {
    if (ImGui::CollapsingHeader("Create a profile")) {
        ImGui::InputText("Profile name", new_profile.data(), new_profile.size());
        if (ImGui::Button("Create profile")) {
            auto candidate = library;
            candidate.active = static_cast<unsigned>(candidate.profiles.size());
            candidate.profiles.push_back({new_profile.data(), {}});
            if (activate(std::move(candidate), true)) {
                edit(-1);
                group_filter.clear();
                new_profile[0] = 0;
            }
        }
    }
    if (ImGui::CollapsingHeader("Import / export list")) {
        ImGui::InputText("List path", exchange_path.data(), exchange_path.size());
        if (ImGui::Button("Import and replace profiles")) {
            Library candidate;
            if (load(std::filesystem::u8path(exchange_path.data()), candidate, error)) {
                for (auto& profile : candidate.profiles) {
                    profile.builtins = 0;
                    for (auto& cheat : profile.cheats)
                        cheat.enabled = false;
                }
                if (activate(std::move(candidate), true)) { edit(-1); group_filter.clear(); }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Export new file")) {
            auto path = std::filesystem::u8path(exchange_path.data());
            std::error_code ec;
            if (path.empty() || std::filesystem::exists(path, ec) || ec)
                error = "Choose a new file path for export";
            else save(path, library, error);
        }
    }        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
#endif
}
