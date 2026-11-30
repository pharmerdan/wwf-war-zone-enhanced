#pragma once

#include <filesystem>
#include <cstdint>

void wwf_prompt5_init(const std::filesystem::path& executable_dir);
bool wwf_cheats_verify_disc(const std::string& mounted_disc);
bool wwf_match_clock(uint32_t& ticks);
void wwf_cheats_vblank();
void wwf_cheats_draw();
