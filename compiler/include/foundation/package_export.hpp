#ifndef FOUNDATION_PACKAGE_EXPORT_HPP
#define FOUNDATION_PACKAGE_EXPORT_HPP

#include "foundation/diagnostic.hpp"
#include "foundation/fir.hpp"
#include "foundation/package_interface.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace foundation {

struct PackageExportFile {
    std::filesystem::path path;
    std::string contents;
};

struct PackageExport {
    std::vector<PackageExportFile> files;
};

// Translates the package to Go source with the go-source format. Every other export format is a
// binding generator package that the driver runs on the package interface.
[[nodiscard]] std::optional<PackageExport>
generateGoSourcePackage(const FirProgram& program, const PackageInterface& packageInterface,
                        Diagnostics& diagnostics);

} // namespace foundation

#endif
