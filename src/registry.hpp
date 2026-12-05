#pragma once
#include "loot.hpp"
#include <filesystem>
#include <functional>
namespace tli {
using Log = std::function<void(std::string const&)>;
struct Discovery { Registry registry; std::size_t packs=0, skipped=0; };
Discovery discover(std::filesystem::path const& root, bool additional, Log const& warn);
struct Config { Settings loot; bool additional=true, vanilla=true, custom=true, debug=false; };
Config readConfig(std::filesystem::path const& mod, Log const& warn);
}
