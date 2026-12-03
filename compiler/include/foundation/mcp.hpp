#pragma once

#include <filesystem>
#include <iosfwd>
#include <span>
#include <string_view>

namespace foundation {

int runMcp(const std::filesystem::path &sdk, std::span<const std::string_view> arguments,
           std::istream &input, std::ostream &output, std::ostream &error);

} // namespace foundation
