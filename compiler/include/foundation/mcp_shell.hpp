#ifndef FOUNDATION_MCP_SHELL_HPP
#define FOUNDATION_MCP_SHELL_HPP

#include <llvm/Support/JSON.h>

#include <atomic>
#include <filesystem>
#include <memory>

namespace foundation {

bool mcpShellAvailable();
llvm::json::Object mcpShellTool();

class McpShell {
public:
    explicit McpShell(std::filesystem::path compiler);
    ~McpShell();

    llvm::json::Object call(const llvm::json::Object &arguments, const std::atomic_bool &cancelled);

private:
    struct State;
    std::unique_ptr<State> state_;
};

}

#endif
