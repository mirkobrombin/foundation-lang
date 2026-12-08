#include "foundation/llvm_session.hpp"
#include "foundation/runtime_core.h"
#include "foundation/runtime.h"

#include <llvm/AsmParser/Parser.h>
#include <llvm/ExecutionEngine/Orc/LLJIT.h>
#include <llvm/IR/DerivedTypes.h>
#include <llvm/IR/GlobalVariable.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/CodeGen.h>
#include <llvm/Support/SourceMgr.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/Unicode.h>
#include <llvm/Support/raw_ostream.h>

#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pwd.h>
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
    auto lazy = llvm::orc::LLLazyJITBuilder()
                    .setJITTargetMachineBuilder(*target)
                    .setLazyCompileFailureAddr(llvm::orc::ExecutorAddr::fromPtr(&reportPreludeCompilationFailure))
                    .create();
    if (lazy) {
        auto *session = lazy->get();
        return std::unique_ptr<LlvmSession>(new LlvmSession(std::move(*lazy), session));
    }
    llvm::consumeError(lazy.takeError());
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

extern "C" void foundation_shell_identity(fdn_string *user) {
#ifdef _WIN32
    std::string name;
    wchar_t account[257];
    DWORD length = sizeof(account) / sizeof(*account);
    if (GetUserNameW(account, &length) && length > 1) {
        const auto count = static_cast<int>(length - 1);
        const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, account,
                                            count, nullptr, 0, nullptr, nullptr);
        if (size > 0) {
            name.resize(static_cast<std::size_t>(size));
            if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, account, count,
                                    name.data(), size, nullptr, nullptr) != size) {
                name.clear();
            }
        }
    }
#else
    using Clock = std::chrono::steady_clock;
    struct ShellAccount {
        uid_t uid = 0;
        std::string name;
        Clock::time_point refresh{};
    };
    static thread_local ShellAccount account_cache;
    const auto uid = geteuid();
    const auto now = Clock::now();
    if (uid != account_cache.uid || now >= account_cache.refresh) {
        passwd account{};
        passwd *found = nullptr;
        char buffer[4096];
        auto &name = account_cache.name;
        name.clear();
        if (getpwuid_r(uid, &account, buffer, sizeof(buffer), &found) == 0 &&
            found != nullptr && found->pw_name != nullptr) {
            name = found->pw_name;
        }
        if (name.empty() || !fdn_utf8_valid(name.data(), name.size())) {
            name = std::to_string(uid);
        }
        account_cache.uid = uid;
        account_cache.refresh = now + std::chrono::seconds(1);
    }
    const auto &name = account_cache.name;
#endif
    fdn_string_drop(user);
    *user = fdn_string_concat(fdn_string_static(name.data(), name.size()),
                              fdn_string_static("", 0));
}

#ifndef _WIN32
extern "C" bool foundation_shell_hostname(fdn_string *hostname) {
    char name[256] = {};
    if (gethostname(name, sizeof(name) - 1) != 0) return false;
    const auto length = std::strlen(name);
    if (!fdn_utf8_valid(name, length)) return false;
    fdn_string_drop(hostname);
    *hostname = fdn_string_concat(fdn_string_static(name, length), fdn_string_static("", 0));
    return true;
}
#else
extern "C" bool foundation_shell_hostname(fdn_string *hostname) {
    wchar_t name[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD length = sizeof(name) / sizeof(*name);
    if (!GetComputerNameW(name, &length)) return false;
    const auto count = static_cast<int>(length);
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name,
                                        count, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return false;
    std::string utf8(static_cast<std::size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name, count,
                            utf8.data(), size, nullptr, nullptr) != size) return false;
    fdn_string_drop(hostname);
    *hostname = fdn_string_concat(fdn_string_static(utf8.data(), utf8.size()),
                                  fdn_string_static("", 0));
    return true;
}
#endif

namespace {

struct ShellPosition {
    std::uint64_t row = 0;
    std::uint64_t column = 0;
};

ShellPosition shellWrap(llvm::StringRef text, std::uint64_t columns, std::string *out) {
    ShellPosition position;
    std::size_t offset = 0;
    while (offset < text.size()) {
        const auto first = static_cast<unsigned char>(text[offset]);
        std::size_t end = offset + 1;
        if (first == 27 && end < text.size() && text[end] == '[') {
            ++end;
            while (end < text.size() &&
                   ((text[end] >= '0' && text[end] <= '9') || text[end] == ';')) {
                ++end;
            }
            if (end < text.size() && text[end] == 'm') {
                ++end;
                if (out != nullptr) {
                    out->append(text.data() + offset, end - offset);
                }
                offset = end;
                continue;
            }
            end = offset + 1;
        }
        while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) {
            ++end;
        }
        const int measured = first < 128 ? 1 :
            llvm::sys::unicode::columnWidthUTF8(text.slice(offset, end));
        const auto width = static_cast<std::uint64_t>(measured < 0 ? 1 : measured);
        if (width != 0 && position.column != 0 && position.column + width > columns) {
            if (out != nullptr) {
                out->append("\r\n");
            }
            ++position.row;
            position.column = 0;
        }
        if (out != nullptr) {
            out->append(text.data() + offset, end - offset);
        }
        position.column += width > columns ? columns : width;
        offset = end;
    }
    return position;
}

void shellMove(std::string &output, std::uint64_t count, char direction) {
    if (count != 0) {
        output += "\x1b[" + std::to_string(count) + direction;
    }
}

}

extern "C" void foundation_shell_draw_editor(
    const fdn_string *full, const fdn_string *prefix, std::uint64_t columns,
    bool first_render, std::uint64_t *cursor_row, std::uint64_t *last_row,
    fdn_string *display) {
    const auto width = columns == 0 ? 80 : columns;
    const auto full_text = llvm::StringRef(full->data, full->length);
    const auto prefix_text = llvm::StringRef(prefix->data, prefix->length);
    std::string output;
    // Deferred wrapping preserves a partial line while leaving a fresh line in place.
    if (first_render) output.append(width, ' ');
    output += '\r';
    shellMove(output, *cursor_row, 'A');
    output += "\x1b[J";
    auto end = shellWrap(full_text, width, &output);
    auto cursor = full_text == prefix_text ? end : shellWrap(prefix_text, width, nullptr);
    if (cursor.column >= width) {
        ++cursor.row;
        cursor.column = 0;
    }
    if (cursor.row > end.row) {
        output += "\r\n";
        end = cursor;
    } else if (cursor.row != end.row || cursor.column != end.column) {
        output += '\r';
        shellMove(output, end.row - cursor.row, 'A');
        shellMove(output, cursor.column, 'C');
    }
    *cursor_row = cursor.row;
    *last_row = end.row;
    fdn_string_drop(display);
    *display = fdn_string_concat(fdn_string_static(output.data(), output.size()),
                                 fdn_string_static("", 0));
}

extern "C" void foundation_shell_invalid_arithmetic(const char *message) {
    foundation_runtime_shell_record_status(1);
    std::fprintf(stderr, "%s\n", message);
    std::fflush(stderr);
}

extern "C" void foundation_shell_show_value(std::int32_t kind, std::uint64_t bits,
                                             const fdn_string *text, std::int32_t failed) {
    auto *stream = failed != 0 ? stderr : stdout;
    if (failed != 0) {
        std::fputs("error: ", stream);
    }
    switch (kind) {
    case 0:
        std::fwrite(text->data, 1, text->length, stream);
        break;
    case 1:
        std::fprintf(stream, "%lld", static_cast<long long>(std::bit_cast<std::int64_t>(bits)));
        break;
    case 2:
        std::fprintf(stream, "%llu", static_cast<unsigned long long>(bits));
        break;
    case 3:
        std::fputs(bits != 0 ? "true" : "false", stream);
        break;
    case 4:
        std::fprintf(stream, "%.17g", std::bit_cast<double>(bits));
        break;
    }
    std::fputc('\n', stream);
    std::fflush(stream);
}
