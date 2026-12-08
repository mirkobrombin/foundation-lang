#pragma once

#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>

#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace llvm::orc {
class JITDylib;
class LLJIT;
class LLLazyJIT;
}

namespace foundation {

struct LlvmCellResult {
    std::int32_t status;
    bool completed;
};

class LlvmSession {
public:
    static llvm::Expected<std::unique_ptr<LlvmSession>> create();
    ~LlvmSession();

    llvm::Expected<LlvmCellResult> evaluate(llvm::StringRef ir, llvm::StringRef entry,
                                            llvm::StringRef reusableSource, bool canRetire);
    std::optional<LlvmCellResult> replay(llvm::StringRef source);
    void clearReplays();
    bool bindingLive(llvm::StringRef slot);

private:
    struct CellEntry {
        std::int32_t (*call)();
        std::uint8_t *completed;
    };

    explicit LlvmSession(std::unique_ptr<llvm::orc::LLJIT> jit, llvm::orc::LLLazyJIT *lazy = nullptr);
    static LlvmCellResult runCell(CellEntry entry);
    void forgetScalarReplay();

    std::unique_ptr<llvm::orc::LLJIT> jit_;
    llvm::orc::LLLazyJIT *lazy_;
    std::vector<llvm::orc::JITDylib *> cells_;
    std::vector<void (*)()> cleanups_;
    std::unordered_map<std::string, const std::uint8_t *> liveBindings_;
    std::unordered_map<std::string, CellEntry> replays_;
    std::deque<std::pair<std::string, llvm::orc::JITDylib *>> scalarReplays_;
    std::uint64_t nextCell_ = 0;
};

}
