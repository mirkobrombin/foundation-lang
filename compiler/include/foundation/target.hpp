#ifndef FOUNDATION_TARGET_HPP
#define FOUNDATION_TARGET_HPP

#include <optional>
#include <string_view>

namespace foundation {

enum class TargetPlatform {
    Unknown,
    Linux,
    MacOS,
    Windows,
    Freestanding,
    FreeBSD,
};

// Names the platforms that one `@target` attribute or manifest qualifier activates. `Hosted`
// matches every operating-system platform and is never a build target or lock target. The
// declaration order is the canonical manifest order.
enum class TargetSelector {
    Linux,
    MacOS,
    Windows,
    Freestanding,
    Hosted,
    FreeBSD,
};

[[nodiscard]] TargetPlatform hostTargetPlatform();
[[nodiscard]] std::optional<TargetPlatform> parseTargetPlatform(std::string_view value);
[[nodiscard]] std::string_view targetPlatformName(TargetPlatform target);
[[nodiscard]] bool hostedTargetPlatform(TargetPlatform target);
// Maps the operating system of a normalized LLVM triple to the platform its sources and lock use:
// `linux` to Linux, `darwin` and `macos` to MacOS, `windows` to Windows, `freebsd` to FreeBSD,
// and `none`, `unknown`, and `elf` to Freestanding. Other operating systems have no platform.
[[nodiscard]] std::optional<TargetPlatform> tripleTargetPlatform(std::string_view triple);
[[nodiscard]] std::optional<TargetSelector> parseTargetSelector(std::string_view value);
[[nodiscard]] std::string_view targetSelectorName(TargetSelector selector);
[[nodiscard]] bool targetSelected(TargetSelector selector, TargetPlatform target);
[[nodiscard]] bool targetSelectorsOverlap(TargetSelector left, TargetSelector right);

} // namespace foundation

#endif
