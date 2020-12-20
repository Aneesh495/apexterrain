#pragma once
#include "apex/storage.hpp"

namespace apex::career_tool {
void audit(std::span<const Track>,const std::filesystem::path&);
void playthrough(std::span<const Track>,const std::filesystem::path&,unsigned witness,std::size_t rounds=event_count);
void comparison(std::span<const Track>,const std::filesystem::path&);
void courses(std::span<const Track>,const std::filesystem::path&);
void heldout(std::span<const Track>,const std::filesystem::path&,unsigned shard);
void replay(const Replay&,const Track&,std::ostream&);
}
