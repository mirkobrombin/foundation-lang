#include "foundation/mcp.hpp"
#include "foundation/sdk.hpp"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

int main(int argc, char **argv) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    const auto sdk = foundation::installedSdkRoot();
    if (!sdk) {
        std::cerr << "foundation-mcp: run this command from an installed Foundation SDK\n";
        return 1;
    }
#ifdef _WIN32
    const auto sdkEnvironment = _putenv_s("FOUNDATION_SDK_ROOT", sdk->string().c_str());
#else
    const auto sdkEnvironment = setenv("FOUNDATION_SDK_ROOT", sdk->c_str(), 1);
#endif
    if (sdkEnvironment != 0) {
        std::cerr << "foundation-mcp: cannot set the SDK root for compiler tools\n";
        return 1;
    }
    const std::vector<std::string_view> arguments(argv + 1, argv + argc);
    return foundation::runMcp(*sdk, arguments, std::cin, std::cout, std::cerr);
}
