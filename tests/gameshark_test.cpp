#include "cheat_profiles.h"
#include "war_zone_cheats.h"

#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>

using namespace wwf;
namespace {
std::array<uint8_t, gameshark::ram_size> ram{};
uint8_t read_byte(uint32_t address) { return ram.at(address - 0x80000000); }
uint16_t read_half(uint32_t address) { return read_byte(address) | (read_byte(address + 1) << 8); }
void write_byte(uint32_t address, uint8_t value) { ram.at(address - 0x80000000) = value; }
void write_half(uint32_t address, uint16_t value) {
    write_byte(address, static_cast<uint8_t>(value));
    write_byte(address + 1, static_cast<uint8_t>(value >> 8));
}
uint32_t read_word(uint32_t address) {
    return read_half(address) | (static_cast<uint32_t>(read_half(address + 2)) << 16);
}
void write_word(uint32_t address, uint32_t value) {
    write_half(address, static_cast<uint16_t>(value));
    write_half(address + 2, static_cast<uint16_t>(value >> 16));
}
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr "\n"; std::exit(1); } } while (false)
}

int main() {
    const gameshark::Memory memory{read_byte, read_half, write_byte, write_half};
    gameshark::Program program;
    std::string error;
    const std::string codes = "30000100 00FE\n80000102 047A\n"
        "D0000102 047A\n50000302 0002\n80000104 0001\n"
        "E1000100 00FE\n3000010A 0033\n"
        "E3000100 00FC\n3000010B 00B0\n"
        "D2000102 0500\n3000010C 00AA";
    CHECK(gameshark::compile(codes, program, error));
    gameshark::apply(program, memory);
    CHECK(ram[0x100] == 0xfe && read_half(0x80000102) == 0x047a);
    CHECK(ram[0x104] == 1 && ram[0x106] == 3 && ram[0x108] == 5);
    CHECK(ram[0x10a] == 0 && ram[0x10b] == 0xb0 && ram[0x10c] == 0xaa);
    CHECK(gameshark::compile("50000301 0001\n30000300 00FF", program, error));
    gameshark::apply(program, memory);
    CHECK(ram[0x300] == 255 && ram[0x301] == 0 && ram[0x302] == 1);
    for (auto bad : {"80200000 1234", "80000101 0000", "30000000 0100", "10100000 0000",
                     "D0000100 0010", "50000001 0000\n80000000 0000",
                     "50000202 0001\n801FFFFE 0000", "80000000 0000 extra"}) {
        CHECK(!gameshark::compile(bad, program, error));
        CHECK(error.find("Line ") == 0 && program.size() == 1);
    }
    cheats::Library list;
    list.profiles[0].cheats.push_back({"Timer \"test\"", "Test", "Line 1\nLine 2", codes, true});
    list.profiles[0].cheats.push_back({"Conflict", "Test", "", "30000103 0000", true});
    CHECK(!cheats::prepare(list, program, error));
    CHECK(error.find("overlaps") != std::string::npos);
    list.profiles[0].cheats.back().enabled = false;
    CHECK(cheats::prepare(list, program, error));
    CHECK(program.size() == 6);
    list.profiles.push_back({"Other", {}});
    list.active = 1;
    list.profiles[1].builtins = builtins::supported;
    CHECK(cheats::prepare(list, program, error) && program.empty());
    auto file = std::filesystem::current_path() / "gameshark-component-test.txt";
    CHECK(cheats::save(file, list, error));
    cheats::Library restored;
    CHECK(cheats::load(file, restored, error));
    CHECK(restored.active == 1 && restored.profiles[0].cheats[0].codes == codes);
    CHECK(restored.profiles[0].cheats[0].description == "Line 1\nLine 2");
    CHECK(restored.profiles[0].cheats[0].enabled && !restored.profiles[0].cheats[1].enabled);
    CHECK(restored.profiles[0].builtins == 0 && restored.profiles[1].builtins == builtins::supported);
    CHECK(cheats::save(file, restored, error));
    {
        std::ofstream legacy(file, std::ios::binary);
        legacy << "WWF-WAR-ZONE-CHEATS-1 SLUS-00495-REV1\r\n0 1\r\n\"Legacy\" 0\r\n";
    }
    CHECK(cheats::load(file, restored, error) && restored.profiles[0].builtins == 0);
    std::filesystem::remove(file);

    const builtins::Memory guest{read_word, write_word};
    write_word(0x8007b6c0, 0x10000400);
    builtins::apply(builtins::bonus_wrestlers, guest);
    CHECK(read_word(0x8007b6c0) == 0x10000400);
    write_word(0x8001e9d8, 0x2442b6c0);
    builtins::apply(0, guest);
    CHECK(read_word(0x8007b6c0) == 0x10000400);
    builtins::apply(builtins::bonus_wrestlers, guest);
    CHECK(read_word(0x8007b6c0) == 0x10000401);

    constexpr uint32_t player = 0x800d7ec8;
    write_word(0x800792a8, player);
    write_word(player + 0x130, 0x50000);
    builtins::apply(builtins::supported, guest);
    CHECK(read_word(player + 0x130) == 0x50000);
    write_word(0x800790e8, 5);
    write_word(0x800b5d8c, 0xae020130);
    write_word(0x800b5ef8, 0xac85030c);
    write_word(0x800b52e0, 0xae020100);
    write_word(0x800b52f4, 0xae020104);
    write_word(0x800b5320, 0xae0300f8);
    write_word(0x800b5334, 0xae0200f4);
    write_word(0x800b61b8, 0x10620002);
    write_word(0x800b61a4, 0x00021303);
    write_word(0x800bcfd4, 0x8e040134);
    write_word(0x800bcfd8, 0x3402d000);
    write_word(0x800b7010, 0xac820134);
    write_word(0x800a3f40, 0xae700148);
    write_word(0x800a3f7c, 0xae22013c);
    write_word(0x800b9a7c, 0xffffffff);
    write_word(0x800bcd08, 0x8c4491ec);
    write_word(0x800bcd50, 0x8c4290d4);
    write_word(0x800c4ca4, 1000);
    write_word(0x800791ec, 1596);
    write_word(0x800790d4, 600);
    builtins::apply(builtins::supported, guest);
    CHECK(read_word(player + 0x130) == 0 && read_word(player + 0x30c) == 0);
    CHECK(read_word(player + 0x134) == 0xd000);
    CHECK(read_word(0x800790d4) == 626 && read_word(0x800791ec) == 1596);
    write_word(player + 0x14c, 1);
    write_word(player + 0x30c, 0x1234);
    builtins::apply(builtins::p1_move_damage, guest);
    CHECK(read_word(player + 0x30c) == 0x1234);
    CHECK(read_word(player + 0x134) == 0xd000);
    write_word(0x800792a8, 0x801ffffc);
    builtins::apply(builtins::p1_move_damage, guest);

    // Every player has independent health and meter flags; all combinations
    // must leave disabled fields alone, including when another slot is invalid.
    for (unsigned mask = 0; mask < 256; ++mask) {
        unsigned flags = 0;
        for (unsigned slot = 0; slot < 4; ++slot) {
            const uint32_t actor = player + slot * 0x1000;
            write_word(0x800792a8 + slot * 4, actor);
            write_word(actor + 0x28, slot);
            write_word(actor + 0x130, 100 + slot);
            write_word(actor + 0x30c, 200 + slot);
            write_word(actor + 0x134, 300 + slot);
            write_word(actor + 0x14c, slot & 1);
            write_word(actor + 0x100, 100 + slot);
            write_word(actor + 0xf8, 10 + slot);
            write_word(actor + 0xf4, 1 + slot);
            write_word(actor + 0x104, 0x40000 + slot);
            write_word(actor + 0xac, 0x1234 + slot);
            if (mask & (1u << (slot * 2))) flags |= builtins::health_flags[slot];
            if (mask & (2u << (slot * 2))) flags |= builtins::move_damage_flags[slot];
        }
        builtins::apply(flags, guest);
        for (unsigned slot = 0; slot < 4; ++slot) {
            const uint32_t actor = player + slot * 0x1000;
            CHECK(read_word(actor + 0x130) == ((mask & (1u << (slot * 2))) ? 0u : 100 + slot));
            const bool health = (mask & (1u << (slot * 2))) != 0;
            CHECK(read_word(actor + 0x100) == (health ? 0u : 100 + slot));
            CHECK(read_word(actor + 0xf8) == (health ? 0u : 10 + slot));
            CHECK(read_word(actor + 0xf4) == (health ? 0u : 1 + slot));
            CHECK(read_word(actor + 0x104) == (health ? 0x28000u : 0x40000 + slot));
            CHECK(read_word(actor + 0xac) == 0x1234 + slot);
            CHECK(read_word(actor + 0x30c) == (health ? 0u : 200 + slot));
            CHECK(read_word(actor + 0x134) == ((mask & (2u << (slot * 2))) ? 0xd000u : 300 + slot));
        }
    }
    write_word(player + 0x28, 1); // A mismatched slot must not affect this actor.
    write_word(player + 0x130, 123);
    write_word(player + 0x1000 + 0x130, 456);
    builtins::apply(builtins::p1_health | builtins::p2_health, guest);
    CHECK(read_word(player + 0x130) == 123);
    CHECK(read_word(player + 0x1000 + 0x130) == 0);
    write_word(player + 0x28, 0);
    write_word(player + 0x30, 2);
    write_word(0x800b9a7c, 2);
    builtins::apply(builtins::p1_health, guest);
    CHECK(read_word(player + 0x104) == 0x64000);
    write_word(player + 0x30, 1);
    write_word(player + 0x1000 + 0x30, 0);
    write_word(player + 0x140, 1);
    write_word(player + 0x150, 0x7000);
    write_word(player + 0x1000 + 0x148, 0x2000);
    builtins::apply(builtins::p1_move_damage, guest);
    CHECK(read_word(player + 0x1000 + 0x148) == 0xd000);
    CHECK(read_word(player + 0x13c) == 0xd000);
    CHECK(read_word(player + 0x150) == 0xd000);
    write_word(player + 0x1000 + 0x30, 2); // Damage queued by a different attacker.
    write_word(player + 0x1000 + 0x148, 0x3456);
    builtins::apply(builtins::p1_move_damage, guest);
    CHECK(read_word(player + 0x1000 + 0x148) == 0x3456);
    write_word(0x800b5320, 0);
    write_word(player + 0x100, 77);
    write_word(player + 0x130, 88);
    builtins::apply(builtins::p1_health, guest);
    CHECK(read_word(player + 0x100) == 77 && read_word(player + 0x130) == 88);
    std::cout << "GameShark and four-player built-in checks passed\n";
}
