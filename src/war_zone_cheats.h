#pragma once

#include <array>
#include <cstdint>

namespace wwf::builtins {

enum Flag : unsigned {
    p1_health = 1u << 0,
    p1_move_damage = 1u << 1,
    unlimited_match_time = 1u << 2,
    bonus_wrestlers = 1u << 3,
    p2_health = 1u << 4,
    p2_move_damage = 1u << 5,
    p3_health = 1u << 6,
    p3_move_damage = 1u << 7,
    p4_health = 1u << 8,
    p4_move_damage = 1u << 9,
};
inline constexpr unsigned stock_match_ticks_per_second = 30;

struct Preset {
    Flag flag;
    const char* label;
    const char* description;
};

inline constexpr std::array presets{
    Preset{bonus_wrestlers, "Unlock Cactus Jack and Dude Love",
           "Adds both wrestlers to the roster. Reopen wrestler selection to refresh it. An unlock can persist in a game save."},
    Preset{p1_health, "Infinite Health (Player 1)",
           "Refills Player 1's Power Meter during a match."},
    Preset{p1_move_damage, "Max Move Damage Meter (Player 1)",
           "Keeps Player 1's lower meter full and boosts strike damage."},
    Preset{p2_health, "Infinite Health (Player 2)",
           "Refills Player 2's Power Meter during a match."},
    Preset{p2_move_damage, "Max Move Damage Meter (Player 2)",
           "Keeps Player 2's lower meter full and boosts strike damage."},
    Preset{p3_health, "Infinite Health (Player 3)",
           "Refills Player 3's Power Meter during a match."},
    Preset{p3_move_damage, "Max Move Damage Meter (Player 3)",
           "Keeps Player 3's lower meter full and boosts strike damage."},
    Preset{p4_health, "Infinite Health (Player 4)",
           "Refills Player 4's Power Meter during a match."},
    Preset{p4_move_damage, "Max Move Damage Meter (Player 4)",
           "Keeps Player 4's lower meter full and boosts strike damage."},
    Preset{unlimited_match_time, "Unlimited Match Time",
           "Holds the match countdown at one second. Disabling it resumes the countdown."},
};
inline constexpr std::array health_flags{p1_health, p2_health, p3_health, p4_health};
inline constexpr std::array move_damage_flags{p1_move_damage, p2_move_damage, p3_move_damage, p4_move_damage};
inline constexpr unsigned player_flags = p1_health | p1_move_damage | p2_health | p2_move_damage |
                                         p3_health | p3_move_damage | p4_health | p4_move_damage;
inline constexpr unsigned supported = player_flags | unlimited_match_time | bonus_wrestlers;

struct Memory {
    uint32_t (*read_word)(uint32_t);
    void (*write_word)(uint32_t, uint32_t);
};

void apply(unsigned flags, const Memory& memory);
bool read_match_clock(uint32_t (*read_word)(uint32_t), uint32_t& ticks);

} // namespace wwf::builtins
