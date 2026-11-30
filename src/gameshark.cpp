#include "gameshark.h"

#include <charconv>
#include <sstream>
#include <string_view>
#include <utility>

namespace wwf::gameshark {
namespace {

constexpr uint32_t cached_ram = 0x80000000;

struct Line {
    uint32_t code;
    uint16_t value;
    int number;
};

bool hex(std::string_view token, size_t length, uint32_t& value) {
    if (token.size() != length) return false;
    auto end = token.data() + token.size();
    auto parsed = std::from_chars(token.data(), end, value, 16);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

bool valid_access(uint32_t address, uint32_t value, unsigned width) {
    return address <= ram_size - width && address % width == 0 &&
        (width == 2 || value <= 0xff);
}

bool matches(const Condition& condition, const Memory& memory) {
    if (condition.compare == Compare::always) return true;
    uint16_t value = condition.width == 1 ? memory.read_byte(condition.address)
                                          : memory.read_half(condition.address);
    switch (condition.compare) {
    case Compare::equal: return value == condition.value;
    case Compare::different: return value != condition.value;
    case Compare::less: return value < condition.value;
    case Compare::greater: return value > condition.value;
    case Compare::always: return true;
    }
    return false;
}

} // namespace

bool compile(const std::string& source, Program& result, std::string& error) {
    auto fail = [&error](int line, const char* detail) {
        error = "Line " + std::to_string(line) + ": " + detail;
        return false;
    };
    if (source.size() > 16384) return fail(1, "Code text exceeds 16 KiB");
    std::vector<Line> lines;
    std::istringstream input(source);
    std::string text;
    for (int line = 1; std::getline(input, text); ++line) {
        std::istringstream fields(text.substr(0, text.find_first_of("#;")));
        std::string code, operand, extra;
        if (!(fields >> code)) continue;
        uint32_t address, value;
        if (!(fields >> operand) || fields >> extra ||
            !hex(code, 8, address) || !hex(operand, 4, value))
            return fail(line, "Use eight hexadecimal digits, a space, and four hexadecimal digits");
        if (lines.size() == 256) return fail(line, "At most 256 code lines per cheat");
        lines.push_back({address, static_cast<uint16_t>(value), line});
    }
    if (lines.empty()) return fail(1, "Enter at least one code");

    Program compiled;
    size_t writes = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        Operation operation;
        unsigned type = lines[i].code >> 24;
        if ((type >= 0xd0 && type <= 0xd3) || (type >= 0xe0 && type <= 0xe3)) {
            const auto& line = lines[i];
            unsigned width = type < 0xe0 ? 2 : 1;
            uint32_t address = line.code & 0xffffff;
            if (!valid_access(address, line.value, width))
                return fail(line.number, "Conditional operand is outside aligned PS1 RAM or exceeds its width");
            operation.condition = {cached_ram + address, line.value,
                                   static_cast<uint8_t>(width),
                                   static_cast<Compare>(1 + (type & 3))};
            if (++i == lines.size()) return fail(line.number, "Condition needs a following write or slide");
            type = lines[i].code >> 24;
        }
        unsigned count = 1, step = 0, increment = 0;
        if (type == 0x50) {
            const auto& slide = lines[i];
            count = (slide.code >> 8) & 0xff;
            step = slide.code & 0xff;
            increment = slide.value;
            if ((slide.code & 0xff0000) || count == 0)
                return fail(slide.number, "Use 5000CCSS IIII with a nonzero count");
            if (++i == lines.size()) return fail(slide.number, "Slide needs a following write");
            type = lines[i].code >> 24;
        }
        const auto& line = lines[i];
        if (type != 0x30 && type != 0x80)
            return fail(line.number, "Expected an 8-bit (30) or 16-bit (80) write");
        uint8_t width = type == 0x30 ? 1 : 2;
        uint32_t address = line.code & 0xffffff;
        if (!valid_access(address, line.value, width) ||
            !valid_access(address + (count - 1) * step, line.value, width) ||
            (count > 1 && step % width))
            return fail(line.number, "Write range is outside aligned PS1 RAM or value exceeds its width");
        if (writes + count > 4096) return fail(line.number, "Cheat expands beyond 4096 writes");
        uint32_t mask = width == 1 ? 0xff : 0xffff;
        for (unsigned n = 0; n < count; ++n) {
            auto value = static_cast<uint16_t>((line.value + n * increment) & mask);
            operation.writes.push_back({cached_ram + address + n * step, value, width});
        }
        writes += count;
        compiled.push_back(std::move(operation));
    }
    result = std::move(compiled);
    error.clear();
    return true;
}

void apply(const Program& program, const Memory& memory) {
    for (const auto& operation : program) {
        if (!matches(operation.condition, memory)) continue;
        for (const auto& write : operation.writes) {
            if (write.width == 1) memory.write_byte(write.address, static_cast<uint8_t>(write.value));
            else memory.write_half(write.address, write.value);
        }
    }
}

bool claim(const Program& program, std::vector<bool>& occupied) {
    for (const auto& operation : program)
        for (const auto& write : operation.writes)
            for (unsigned byte = 0; byte < write.width; ++byte)
                if (occupied.at(write.address - cached_ram + byte)) return false;

    for (const auto& operation : program)
        for (const auto& write : operation.writes)
            for (unsigned byte = 0; byte < write.width; ++byte)
                occupied[write.address - cached_ram + byte] = true;
    return true;
}

} // namespace wwf::gameshark
