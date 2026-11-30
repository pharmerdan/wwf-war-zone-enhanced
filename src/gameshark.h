#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace wwf::gameshark {

enum class Compare { always, equal, different, less, greater };

struct Condition {
    uint32_t address = 0;
    uint16_t value = 0;
    uint8_t width = 0;
    Compare compare = Compare::always;
};

struct Write {
    uint32_t address;
    uint16_t value;
    uint8_t width;
};

struct Operation {
    Condition condition;
    std::vector<Write> writes;
};

using Program = std::vector<Operation>;

bool compile(const std::string& source, Program& result, std::string& error);

struct Memory {
    uint8_t (*read_byte)(uint32_t);
    uint16_t (*read_half)(uint32_t);
    void (*write_byte)(uint32_t, uint8_t);
    void (*write_half)(uint32_t, uint16_t);
};

void apply(const Program& program, const Memory& memory);
bool claim(const Program& program, std::vector<bool>& occupied);
constexpr unsigned ram_size = 0x200000;

} // namespace wwf::gameshark
