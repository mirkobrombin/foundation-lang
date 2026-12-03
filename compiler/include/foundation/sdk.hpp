#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <optional>
#include <string_view>

namespace foundation {

[[nodiscard]] std::optional<std::filesystem::path> installedSdkRoot();

std::filesystem::path sdkAsset(const std::filesystem::path &relative,
                               const std::filesystem::path &fallback);
// Returns the directory of SDK helper programs: libexec/foundation beside the SDK bin directory,
// or below the compiler's own directory in a build tree.
[[nodiscard]] std::optional<std::filesystem::path> sdkLibexecDirectory();
// Returns the path of the running compiler executable.
[[nodiscard]] std::optional<std::filesystem::path> compilerExecutablePath();

// Finds the runtime bitcode shipped for a triple: under the SDK root, then next to the compiler
// executable, where a build tree places it.
[[nodiscard]] std::optional<std::filesystem::path> runtimeBitcode(std::string_view triple);

// Names the Clang driver that compiles and links for the LLVM backend: FOUNDATION_CLANG, then the
// SDK's bin/clang, then the Clang the compiler was configured with.
[[nodiscard]] std::string sdkClang();

// Reports whether an SDK package may be imported under the freestanding target. The set grows
// only when a package's natives move into the runtime core.
[[nodiscard]] bool freestandingSdkPackage(std::string_view packageName);

} // namespace foundation
