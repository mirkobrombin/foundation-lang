#include "foundation/llvm_session.hpp"
#include "foundation/runtime_core.h"
#include "foundation/runtime.h"

#include <llvm/AsmParser/Parser.h>
#include <llvm/ExecutionEngine/Orc/LLJIT.h>
#include <llvm/ExecutionEngine/Orc/MapperJITLinkMemoryManager.h>
#include <llvm/ExecutionEngine/Orc/SelfExecutorProcessControl.h>
#include <llvm/IR/DerivedTypes.h>
#include <llvm/IR/GlobalVariable.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/CodeGen.h>
#include <llvm/Support/SourceMgr.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/Unicode.h>
#include <llvm/Support/raw_ostream.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#ifndef _WIN32
#include <signal.h>
#include <unistd.h>
#endif
#include <utility>

namespace foundation {

LlvmSession::LlvmSession(std::unique_ptr<llvm::orc::LLJIT> jit, llvm::orc::LLLazyJIT *lazy)
    : jit_(std::move(jit)), lazy_(lazy) {}

#if defined(__linux__) && defined(__x86_64__)
[[noreturn]] static void reportPreludeCompilationFailure() {
    std::fputs("fnsh: cannot compile a prelude function\n", stderr);
    std::_Exit(EXIT_FAILURE);
}

// A prelude is compiled in parts that reach each other with 32-bit offsets, so
// they all come from one reserved range.
static llvm::Expected<std::unique_ptr<llvm::orc::ExecutorProcessControl>> createProcessControl() {
    constexpr std::size_t reservation = std::size_t{256} << 20;
    auto memory =
        llvm::orc::MapperJITLinkMemoryManager::CreateWithMapper<llvm::orc::InProcessMemoryMapper>(
            reservation);
    if (!memory) {
        return memory.takeError();
    }
    return llvm::orc::SelfExecutorProcessControl::Create(nullptr, nullptr, std::move(*memory));
}
#endif

LlvmSession::~LlvmSession() {
    for (auto cleanup = cleanups_.rbegin(); cleanup != cleanups_.rend(); ++cleanup) {
        (*cleanup)();
    }
}

llvm::Expected<std::unique_ptr<LlvmSession>> LlvmSession::create() {
    if (llvm::InitializeNativeTarget() || llvm::InitializeNativeTargetAsmPrinter()) {
        return llvm::createStringError("native LLVM target is unavailable");
    }
    auto target = llvm::orc::JITTargetMachineBuilder::detectHost();
    if (!target) {
        return target.takeError();
    }
    target->setCodeGenOptLevel(llvm::CodeGenOptLevel::None);
#if defined(__linux__) && defined(__x86_64__)
    if (auto control = createProcessControl()) {
        auto lazy =
            llvm::orc::LLLazyJITBuilder()
                .setExecutorProcessControl(std::move(*control))
                .setJITTargetMachineBuilder(*target)
                .setLazyCompileFailureAddr(
                    llvm::orc::ExecutorAddr::fromPtr(&reportPreludeCompilationFailure))
                .create();
        if (lazy) {
            auto *session = lazy->get();
            return std::unique_ptr<LlvmSession>(new LlvmSession(std::move(*lazy), session));
        }
        llvm::consumeError(lazy.takeError());
    } else {
        llvm::consumeError(control.takeError());
    }
#endif
    auto jit = llvm::orc::LLJITBuilder().setJITTargetMachineBuilder(std::move(*target)).create();
    if (!jit) {
        return jit.takeError();
    }
    return std::unique_ptr<LlvmSession>(new LlvmSession(std::move(*jit)));
}

static bool preludeUsesAvailableSymbols(llvm::orc::LLJIT &jit, const llvm::Module &module) {
    auto process = jit.getProcessSymbolsJITDylib();
    if (!process) {
        return false;
    }
    for (const auto &global : module.global_values()) {
        if (!global.isDeclaration() || global.use_empty()) {
            continue;
        }
        const auto *function = llvm::dyn_cast<llvm::Function>(&global);
        if (function != nullptr && function->isIntrinsic()) {
            continue;
        }
        auto symbol = jit.lookup(*process, global.getName());
        if (!symbol) {
            llvm::consumeError(symbol.takeError());
            return false;
        }
    }
    return true;
}

llvm::Expected<LlvmCellResult> LlvmSession::evaluate(
    llvm::StringRef ir, llvm::StringRef entry, llvm::StringRef reusableSource, bool canRetire) {
    auto context = std::make_unique<llvm::LLVMContext>();
    llvm::SMDiagnostic parseError;
    const auto source = ir.str();
    auto module = llvm::parseAssemblyString(source, parseError, *context);
    if (!module) {
        std::string message;
        llvm::raw_string_ostream output(message);
        parseError.print("fnsh", output);
        return llvm::createStringError(message);
    }

    const auto *function = module->getFunction(entry);
    if (function == nullptr || function->isDeclaration() || !function->hasExternalLinkage() ||
        !function->getReturnType()->isIntegerTy(32) || function->isVarArg() ||
        function->arg_size() != 0 || function->getCallingConv() != llvm::CallingConv::C) {
        return llvm::createStringError("invalid native session entry point");
    }
    const auto completedName = entry.str() + "_complete";
    const auto *completed = module->getGlobalVariable(completedName);
    if (completed == nullptr || completed->isDeclaration() || completed->isConstant() ||
        !completed->hasExternalLinkage()) {
        return llvm::createStringError("invalid native session completion flag");
    }
    const auto *completedType = completed->getValueType();
    const auto *layout = llvm::dyn_cast<llvm::StructType>(completedType);
    if (!completedType->isIntegerTy(8) &&
        (layout == nullptr || layout->getNumElements() != 1 ||
         !layout->getElementType(0)->isIntegerTy(8))) {
        return llvm::createStringError("invalid native session completion flag");
    }
    const auto cleanupName = entry.str() + "_drop";
    const auto *cleanup = module->getFunction(cleanupName);
    if (cleanup != nullptr && (cleanup->isDeclaration() || !cleanup->hasExternalLinkage() ||
        !cleanup->getReturnType()->isVoidTy() || cleanup->arg_size() != 0 ||
        cleanup->isVarArg() || cleanup->getCallingConv() != llvm::CallingConv::C)) {
        return llvm::createStringError("invalid native session cleanup");
    }
    const bool hasCleanup = cleanup != nullptr;
    const auto bindingPrefix = entry.str() + "_local_";
    std::vector<std::string> activeFlags;
    for (const auto &global : module->globals()) {
        const auto name = global.getName();
        if (!global.isDeclaration() && name.starts_with(bindingPrefix) && name.ends_with("_active")) {
            if (global.isConstant() || !global.hasExternalLinkage() ||
                !global.getValueType()->isIntegerTy(1)) {
                return llvm::createStringError("invalid native session binding flag");
            }
            activeFlags.push_back(name.str());
        }
    }
    module->setDataLayout(jit_->getDataLayout());
    module->setTargetTriple(jit_->getTargetTriple());

    std::string verificationError;
    llvm::raw_string_ostream diagnostics(verificationError);
    if (llvm::verifyModule(*module, &diagnostics)) {
        return llvm::createStringError(verificationError);
    }

    auto cell = jit_->createJITDylib("fnsh.cell." + std::to_string(nextCell_++));
    if (!cell) {
        return cell.takeError();
    }
    for (auto previous = cells_.rbegin(); previous != cells_.rend(); ++previous) {
        cell->addToLinkOrder(**previous);
    }
    auto &session = jit_->getExecutionSession();
    const bool lazyPrelude = lazy_ != nullptr && entry == "fnsh_cell_0" &&
                            preludeUsesAvailableSymbols(*jit_, *module);
    auto input = llvm::orc::ThreadSafeModule(std::move(module), std::move(context));
    auto materialized = lazyPrelude
        ? lazy_->addLazyIRModule(*cell, std::move(input))
        : jit_->addIRModule(*cell, std::move(input));
    if (auto error = std::move(materialized)) {
        return llvm::joinErrors(std::move(error), session.removeJITDylib(*cell));
    }
    auto symbol = jit_->lookup(*cell, entry);
    if (!symbol) {
        return llvm::joinErrors(symbol.takeError(), session.removeJITDylib(*cell));
    }
    auto flag = jit_->lookup(*cell, completedName);
    if (!flag) {
        return llvm::joinErrors(flag.takeError(), session.removeJITDylib(*cell));
    }
    void (*drop)() = nullptr;
    if (hasCleanup) {
        auto selected = jit_->lookup(*cell, cleanupName);
        if (!selected) {
            return llvm::joinErrors(selected.takeError(), session.removeJITDylib(*cell));
        }
        drop = selected->toPtr<void (*)()>();
    }
    std::vector<std::pair<std::string, const std::uint8_t *>> bindings;
    for (const auto &name : activeFlags) {
        auto active = jit_->lookup(*cell, name);
        if (!active) {
            return llvm::joinErrors(active.takeError(), session.removeJITDylib(*cell));
        }
        bindings.emplace_back(name.substr(0, name.size() - 7), active->toPtr<const std::uint8_t *>());
    }
    const CellEntry loaded{symbol->toPtr<std::int32_t (*)()>(), flag->toPtr<std::uint8_t *>()};
    const auto result = runCell(loaded);
    if (result.completed) {
        if (reusableSource.empty()) {
            cells_.push_back(&*cell);
        }
        for (auto &[name, active] : bindings) {
            liveBindings_.emplace(std::move(name), active);
        }
    }
    if (drop != nullptr) {
        if (result.completed) {
            cleanups_.push_back(drop);
        } else {
            drop();
        }
    }
    if (!reusableSource.empty() && bindings.empty() && drop == nullptr &&
        result.completed && result.status == 0) {
        replays_.insert_or_assign(reusableSource.str(), loaded);
        if (canRetire) {
            scalarReplays_.emplace_back(reusableSource.str(), &*cell);
            static constexpr std::size_t scalarReplayLimit = 64;
            if (scalarReplays_.size() > scalarReplayLimit) {
                forgetScalarReplay();
            }
        }
    }
    if (canRetire && !result.completed && bindings.empty() && drop == nullptr) {
        if (auto failure = session.removeJITDylib(*cell)) {
            session.reportError(std::move(failure));
        }
    }
    return result;
}

LlvmCellResult LlvmSession::runCell(CellEntry entry) {
    *entry.completed = 0;
#ifndef _WIN32
    struct sigaction action {};
    struct sigaction previous {};
    action.sa_handler = [](int) {};
    sigemptyset(&action.sa_mask);
    const bool reset = sigaction(SIGINT, &action, &previous) == 0;
#endif
    const auto value = entry.call();
#ifndef _WIN32
    if (reset) {
        (void)sigaction(SIGINT, &previous, nullptr);
    }
#endif
    return LlvmCellResult{value, *entry.completed != 0};
}

std::optional<LlvmCellResult> LlvmSession::replay(llvm::StringRef source) {
    const auto found = replays_.find(source.str());
    if (found == replays_.end()) {
        return std::nullopt;
    }
    return runCell(found->second);
}

void LlvmSession::forgetScalarReplay() {
    auto [source, cell] = std::move(scalarReplays_.front());
    scalarReplays_.pop_front();
    replays_.erase(source);
    auto &session = jit_->getExecutionSession();
    if (auto failure = session.removeJITDylib(*cell)) {
        session.reportError(std::move(failure));
    }
}

void LlvmSession::clearReplays() {
    while (!scalarReplays_.empty()) {
        forgetScalarReplay();
    }
    replays_.clear();
}

bool LlvmSession::bindingLive(llvm::StringRef slot) {
    const auto binding = liveBindings_.find(slot.str());
    if (binding == liveBindings_.end()) {
        return false;
    }
    if ((*binding->second & 1u) != 0) {
        return true;
    }
    liveBindings_.erase(binding);
    return false;
}

}

namespace {

void writeSessionError(fdn_string &output, llvm::Error error) {
    const auto message = llvm::toString(std::move(error));
    fdn_string_drop(&output);
    output = fdn_string_concat(fdn_string_static(message.data(), message.size()),
                               fdn_string_static("", 0));
}

}

extern "C" std::uint64_t foundation_llvm_session_open(fdn_string *diagnostic) {
    auto session = foundation::LlvmSession::create();
    if (!session) {
        writeSessionError(*diagnostic, session.takeError());
        return 0;
    }
    return reinterpret_cast<std::uintptr_t>(session->release());
}

extern "C" std::int32_t foundation_llvm_session_evaluate(
    std::uint64_t handle, const fdn_string *ir, const fdn_string *entry,
    std::int32_t *value, bool *completed, fdn_string *diagnostic, const fdn_string *reusable, bool canRetire) {
    auto *session = reinterpret_cast<foundation::LlvmSession *>(static_cast<std::uintptr_t>(handle));
    auto result = session->evaluate(llvm::StringRef(ir->data, ir->length),
                                    llvm::StringRef(entry->data, entry->length),
                                    llvm::StringRef(reusable->data, reusable->length), canRetire);
    if (!result) {
        writeSessionError(*diagnostic, result.takeError());
        return 1;
    }
    *value = result->status;
    *completed = result->completed;
    return 0;
}

extern "C" bool foundation_llvm_session_replay(
    std::uint64_t handle, const fdn_string *source, std::int32_t *value, bool *completed) {
    auto *session = reinterpret_cast<foundation::LlvmSession *>(static_cast<std::uintptr_t>(handle));
    const auto result = session->replay(llvm::StringRef(source->data, source->length));
    if (!result) {
        return false;
    }
    *value = result->status;
    *completed = result->completed;
    return true;
}

extern "C" void foundation_llvm_session_clear_replays(std::uint64_t handle) {
    auto *session = reinterpret_cast<foundation::LlvmSession *>(static_cast<std::uintptr_t>(handle));
    session->clearReplays();
}

extern "C" bool foundation_llvm_session_binding_live(std::uint64_t handle, const fdn_string *slot) {
    auto *session = reinterpret_cast<foundation::LlvmSession *>(static_cast<std::uintptr_t>(handle));
    return session->bindingLive(llvm::StringRef(slot->data, slot->length));
}

extern "C" void foundation_llvm_session_close(std::uint64_t handle) {
    delete reinterpret_cast<foundation::LlvmSession *>(static_cast<std::uintptr_t>(handle));
}

extern "C" int foundation_llvm_column_width(const char *data, std::size_t length) {
    return llvm::sys::unicode::columnWidthUTF8(llvm::StringRef(data, length));
}
