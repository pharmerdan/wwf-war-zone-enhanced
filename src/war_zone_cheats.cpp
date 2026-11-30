#include "war_zone_cheats.h"

namespace wwf::builtins {
namespace {

constexpr uint32_t unlocked_rewards = 0x8007b6c0;
constexpr uint32_t bonus_wrestler_reward = 0x10000001;
constexpr uint32_t match_phase = 0x800790e8;
constexpr uint32_t active_match = 5;
constexpr uint32_t wrestler_table = 0x800792a8;
constexpr uint32_t slot_offset = 0x28;
constexpr uint32_t damage_taken_offset = 0x130;
constexpr uint32_t power_depletion_offset = 0x30c;
constexpr uint32_t move_meter_offset = 0x134;
constexpr uint32_t maximum_move_damage = 0xd000;
constexpr uint32_t match_limit = 0x800790d4;
constexpr uint32_t match_clock = 0x800791ec;
constexpr uint32_t match_clock_start = 0x800c4ca4;

void refill_health(const Memory& memory, uint32_t player) {
    // 800B52C4 recalculates these cached damage grades after a hit. Clearing
    // 0130 alone leaves the displayed Power Meter and pin resistance stale.
    if (memory.read_word(0x800b52e0) != 0xae020100 ||
        memory.read_word(0x800b52f4) != 0xae020104 ||
        memory.read_word(0x800b5320) != 0xae0300f8 ||
        memory.read_word(0x800b5334) != 0xae0200f4 ||
        memory.read_word(0x800b61b8) != 0x10620002 ||
        memory.read_word(0x800b61a4) != 0x00021303)
        return;
    const auto set = [&](uint32_t offset, uint32_t value) {
        if (memory.read_word(player + offset) != value) memory.write_word(player + offset, value);
    };
    set(damage_taken_offset, 0);
    set(power_depletion_offset, 0);
    set(0x100, 0);
    set(0xf8, 0);
    set(0xf4, 0);
    // Preserve the title's special opponent override in 800B61A8. With a
    // zero damage grade its ordinary minimum is 180 -> 0x28000.
    set(0x104, memory.read_word(player + 0x30) == memory.read_word(0x800b9a7c)
                   ? 0x64000 : 0x28000);
}

void unlock_bonus_wrestlers(const Memory& memory) {
    // Check the reward decoder's table address in the resident game code.
    if (memory.read_word(0x8001e9d8) != 0x2442b6c0) return;
    const uint32_t rewards = memory.read_word(unlocked_rewards);
    const uint32_t updated = rewards | bonus_wrestler_reward;
    if (rewards != updated) memory.write_word(unlocked_rewards, updated);
}

uint32_t player_at(const Memory& memory, unsigned slot) {
    // Verify the two stores in the wrestling overlay before treating the
    // table and wrestler fields as gameplay data in this disc revision.
    if (memory.read_word(0x800b5d8c) != 0xae020130 ||
        memory.read_word(0x800b5ef8) != 0xac85030c)
        return 0;
    const uint32_t player = memory.read_word(wrestler_table + slot * 4);
    if (player < 0x800c5000 || player > 0x80200000 - power_depletion_offset - 4 ||
        (player & 3) || memory.read_word(player + slot_offset) != slot)
        return 0;
    return player;
}

void maximize_move_damage(const Memory& memory, uint32_t player, unsigned slot) {
    // The lower Move Damage meter reads 0134 and caps its display at D000.
    // 030C is the depletion of the upper Power Meter, not move damage.
    if (memory.read_word(0x800bcfd4) != 0x8e040134 ||
        memory.read_word(0x800bcfd8) != 0x3402d000 ||
        memory.read_word(0x800b7010) != 0xac820134 ||
        memory.read_word(0x800a3f40) != 0xae700148 ||
        memory.read_word(0x800a3f7c) != 0xae22013c)
        return;
    const auto set = [&](uint32_t address, uint32_t value) {
        if (memory.read_word(address) != value) memory.write_word(address, value);
    };
    set(player + move_meter_offset, maximum_move_damage);
    // Boost an already queued hit for this attacker. Do not create a hit or
    // change the damage queued by another wrestler in a four-player match.
    const uint32_t target_slot = memory.read_word(player + 0x30);
    if (target_slot >= 4 || target_slot == slot ||
        memory.read_word(player + 0x140) != 1 || !memory.read_word(player + 0x150))
        return;
    const uint32_t target = player_at(memory, target_slot);
    if (!target || memory.read_word(target + 0x30) != slot) return;
    const uint32_t pending = memory.read_word(target + 0x148);
    if (!pending || pending >= maximum_move_damage) return;
    set(target + 0x148, maximum_move_damage);
    set(player + 0x13c, maximum_move_damage);
    set(player + 0x150, maximum_move_damage);
}

void prevent_timeout(const Memory& memory) {
    // The countdown subtracts elapsed ticks from this limit. Extend only
    // the deadline so move timing and other uses of the clock keep advancing.
    if (memory.read_word(0x800bcd08) != 0x8c4491ec ||
        memory.read_word(0x800bcd50) != 0x8c4290d4)
        return;
    const uint32_t elapsed = memory.read_word(match_clock) - memory.read_word(match_clock_start);
    const uint32_t limit = memory.read_word(match_limit);
    if (limit && elapsed <= INT32_MAX - stock_match_ticks_per_second &&
        limit < elapsed + stock_match_ticks_per_second)
        memory.write_word(match_limit, elapsed + stock_match_ticks_per_second);
}

} // namespace

bool read_match_clock(uint32_t (*read_word)(uint32_t), uint32_t& ticks) {
    if (read_word(match_phase) != active_match || read_word(0x800c0afc) != 0xac6291ec)
        return false;
    ticks = read_word(match_clock);
    return true;
}

void apply(unsigned flags, const Memory& memory) {
    if (flags & bonus_wrestlers) unlock_bonus_wrestlers(memory);
    if (!(flags & (player_flags | unlimited_match_time)) ||
        memory.read_word(match_phase) != active_match)
        return;
    if (flags & unlimited_match_time) prevent_timeout(memory);
    for (unsigned slot = 0; slot < health_flags.size(); ++slot) {
        if (!(flags & (health_flags[slot] | move_damage_flags[slot]))) continue;
        const uint32_t player = player_at(memory, slot);
        if (!player) continue;
        if (flags & health_flags[slot]) refill_health(memory, player);
        if (flags & move_damage_flags[slot]) maximize_move_damage(memory, player, slot);
    }
}

} // namespace wwf::builtins
