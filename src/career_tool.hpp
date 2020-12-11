#pragma once
#include "apex/storage.hpp"

namespace apex::career_tool {
void audit(std::span<const Track>,const std::filesystem::path&);
void playthrough(std::span<const Track>,const std::filesystem::path&,unsigned witness);
void courses(std::span<const Track>,const std::filesystem::path&);
void heldout(std::span<const Track>,const std::filesystem::path&,unsigned shard);
void replay(const Race&,std::ostream&);
}
