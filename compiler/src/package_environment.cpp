#include "foundation/package.hpp"

#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#endif

namespace foundation {

namespace {

#ifdef _WIN32
std::optional<std::wstring> environment(std::wstring_view name) {
    const auto key = std::wstring{name};
    const auto required = GetEnvironmentVariableW(key.c_str(), nullptr, 0);
    if (required == 0) {
        return std::nullopt;
    }
    std::wstring value(required, L'\0');
    const auto copied = GetEnvironmentVariableW(key.c_str(), value.data(), required);
    if (copied == 0 || copied >= required) {
        return std::nullopt;
    }
    value.resize(copied);
    return value;
}
#endif

} // namespace

std::optional<std::filesystem::path> defaultFoundationHome() {
#ifdef _WIN32
    if (const auto configured = environment(L"FOUNDATION_HOME");
        configured.has_value() && !configured->empty()) {
        return std::filesystem::path{*configured};
    }
    if (const auto local = environment(L"LOCALAPPDATA")) {
        return std::filesystem::path{*local} / "Foundation";
    }
#else
    if (const auto *configured = std::getenv("FOUNDATION_HOME");
        configured != nullptr && *configured != '\0') {
        return std::filesystem::path{configured};
    }
#if defined(__APPLE__)
    if (const auto *home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return std::filesystem::path{home} / "Library" / "Caches" / "Foundation";
    }
#else
    if (const auto *xdg = std::getenv("XDG_CACHE_HOME"); xdg != nullptr && *xdg != '\0') {
        return std::filesystem::path{xdg} / "foundation";
    }
    if (const auto *home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return std::filesystem::path{home} / ".cache" / "foundation";
    }
#endif
#endif
    return std::nullopt;
}

std::optional<std::filesystem::path> legacyPackageCachePath() {
#ifdef _WIN32
    if (const auto configured = environment(L"FOUNDATION_HOME");
        configured.has_value() && !configured->empty()) {
        return std::nullopt;
    }
#else
    if (const auto *configured = std::getenv("FOUNDATION_HOME");
        configured != nullptr && *configured != '\0') {
        return std::nullopt;
    }
#endif
    const auto home = defaultFoundationHome();
    if (!home.has_value()) {
        return std::nullopt;
    }
    return *home / "packages";
}

std::optional<std::filesystem::path> defaultPackageCachePath() {
    const auto home = defaultFoundationHome();
    if (!home.has_value()) {
        return std::nullopt;
    }
    return *home / "store";
}

} // namespace foundation
