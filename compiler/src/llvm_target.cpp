#include "foundation/runtime_core.h"

#include <llvm/ADT/STLExtras.h>
#include <llvm/Analysis/ModuleSummaryAnalysis.h>
#include <llvm/Analysis/ProfileSummaryInfo.h>
#include <llvm/Bitcode/BitcodeWriter.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/LegacyPassManager.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Verifier.h>
#include <llvm/MC/TargetRegistry.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/xxhash.h>
#include <llvm/Target/TargetMachine.h>
#include <llvm/Target/TargetOptions.h>
#include <llvm/TargetParser/Triple.h>
#include <llvm/Transforms/Utils/Cloning.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

extern "C" void *foundation_llvm_module_buffer(const fdn_string *source) {
#if defined(__GLIBC__)
    if (source->length >= 64 * 1024 * 1024) malloc_trim(0);
#endif
    return llvm::MemoryBuffer::getMemBufferCopy(
        llvm::StringRef(source->data, source->length), "foundation.program").release();
}

extern "C" void foundation_llvm_initialize_targets() {
    static std::once_flag initialized;
    std::call_once(initialized, [] {
        llvm::InitializeAllTargetInfos();
        llvm::InitializeAllTargets();
        llvm::InitializeAllTargetMCs();
        llvm::InitializeAllAsmPrinters();
        llvm::InitializeAllAsmParsers();
    });
}

// LLVM's C API does not expose the TLS descriptor target option.
extern "C" void *foundation_llvm_create_target_machine(
    void *target, const std::uint8_t *triple, const std::uint8_t *cpu,
    const std::uint8_t *features, std::int32_t positionIndependent) {
    const llvm::Triple parsed(reinterpret_cast<const char *>(triple));
    const bool pic = positionIndependent != 0;
    llvm::TargetOptions options;
    options.EnableTLSDESC = pic && parsed.isOSBinFormatELF() &&
                            (parsed.isX86() || parsed.isAArch64() || parsed.isRISCV());
    const auto *selected = static_cast<const llvm::Target *>(target);
    return selected->createTargetMachine(
        parsed, reinterpret_cast<const char *>(cpu), reinterpret_cast<const char *>(features),
        options, pic ? llvm::Reloc::PIC_ : llvm::Reloc::Static);
}

extern "C" std::int32_t foundation_llvm_write_thin_modules(
    void *handle, const std::uint8_t *output, bool batched, void *targetMachine) {
    auto &module = *static_cast<llvm::Module *>(handle);
    const auto filename = reinterpret_cast<const char *>(output);
    const auto sourceKind = module.getContext().getMDKindID("fdn.source");
    std::map<llvm::StringRef, unsigned> partitions;
    llvm::DenseMap<const llvm::GlobalValue *, unsigned> owners;
    unsigned last = 0;
    constexpr unsigned batchCount = 32;
    for (auto &function : module) {
        if (function.isDeclaration()) continue;
        const auto *source = function.getMetadata(sourceKind);
        const auto path = source ? llvm::cast<llvm::MDString>(source->getOperand(0))->getString()
                                 : function.getName();
        if (batched) {
            // Keep unrelated sources in place when a function grows or is inserted.
            const unsigned bucket = 1 + llvm::xxHash64(path) % batchCount;
            owners[&function] = bucket;
            last = std::max(last, bucket);
        } else if (source) {
            const auto entry = partitions.try_emplace(path, partitions.size() + 1);
            owners[&function] = entry.first->second;
            last = partitions.size();
        }
    }

    const bool separateData = !batched && module.getTargetTriple().isOSLinux();
    unsigned literals = 0;
    std::map<unsigned, unsigned> nextSlot;
    for (auto &global : module.globals()) {
        if (!global.hasPrivateLinkage() || !global.getName().starts_with("fdn.string.") ||
            !global.hasInitializer()) continue;
        unsigned owner = 0;
        for (const auto *user : global.users()) {
            const auto *instruction = llvm::dyn_cast<llvm::Instruction>(user);
            const auto index = instruction ? owners.lookup(instruction->getFunction()) : 0;
            const auto *call = llvm::dyn_cast<llvm::CallBase>(user);
            const auto *callee = call ? call->getCalledFunction() : nullptr;
            if (!index || (owner && owner != index) ||
                (callee && callee->getName() == "fdn_panic_cstr")) {
                owner = 0;
                break;
            }
            owner = index;
        }
        if (owner && separateData) {
            if (!literals) literals = ++last;
            owners[&global] = literals;
            global.setName("fdn.data." + std::to_string(owner) + "." + std::to_string(nextSlot[owner]++));
            continue;
        }
        if (owner) owners[&global] = owner;
        if (const auto *bytes = llvm::dyn_cast<llvm::ConstantDataSequential>(global.getInitializer())) {
            global.setName("fdn.literal." + std::to_string(llvm::xxHash64(bytes->getRawDataValues())));
        }
    }
    // Shared helpers and globals stay in partition zero. Local values can be
    // referenced by the other partitions, so give them hidden linkage.
    for (auto &value : module.global_values()) {
        if (value.hasLocalLinkage()) {
            value.setLinkage(llvm::GlobalValue::ExternalLinkage);
            value.setVisibility(llvm::GlobalValue::HiddenVisibility);
        }
    }

    for (unsigned index = 0; index <= last; ++index) {
        llvm::ValueToValueMapTy values;
        auto part = llvm::CloneModule(module, values,
            [&](const llvm::GlobalValue *value) { return owners.lookup(value) == index; });
        for (auto &function : llvm::make_early_inc_range(part->functions())) {
            function.setMetadata(sourceKind, nullptr);
            if (function.isDeclaration()) {
                function.removeDeadConstantUsers();
                if (function.use_empty()) function.eraseFromParent();
            }
        }
        for (auto &global : llvm::make_early_inc_range(part->globals())) {
            if (global.isDeclaration()) {
                global.removeDeadConstantUsers();
                if (global.use_empty()) global.eraseFromParent();
            }
        }
        // A new first use in another source can reorder this partition's declarations.
        const auto declarationOrder = [](const llvm::GlobalValue &a, const llvm::GlobalValue &b) {
            if (a.isDeclaration() != b.isDeclaration()) return a.isDeclaration();
            return a.isDeclaration() && a.getName() < b.getName();
        };
        std::vector<llvm::GlobalVariable *> declarations;
        for (auto &global : part->globals()) {
            if (global.isDeclaration()) declarations.push_back(&global);
        }
        llvm::sort(declarations, [](const auto *a, const auto *b) {
            return a->getName() < b->getName();
        });
        for (auto *global : declarations) {
            global->removeFromParent();
            part->insertGlobalVariable(global);
        }
        part->getFunctionList().sort(declarationOrder);
        if (llvm::verifyModule(*part, &llvm::errs())) return 1;
        const bool data = literals && index == literals;
        const std::string path = data ? std::string(filename) + ".literals.o" : index == 0 ? filename :
            std::string(filename) + "." + std::to_string(index) + ".bc";
        std::error_code error;
        llvm::raw_fd_ostream stream(path, error, llvm::sys::fs::OF_None);
        if (error) {
            llvm::errs() << path << ": " << error.message() << '\n';
            return 1;
        }
        if (data) {
            auto &machine = *static_cast<llvm::TargetMachine *>(targetMachine);
            llvm::legacy::PassManager passes;
            if (machine.addPassesToEmitFile(passes, stream, nullptr, llvm::CodeGenFileType::ObjectFile)) return 1;
            passes.run(*part);
        } else {
            llvm::ProfileSummaryInfo profile(*part);
            const auto summary = llvm::buildModuleSummaryIndex(*part, [](const llvm::Function &) -> llvm::BlockFrequencyInfo * { return nullptr; }, &profile);
            llvm::WriteBitcodeToFile(*part, stream, false, &summary, true);
        }
        stream.close();
        if (stream.has_error()) {
            llvm::errs() << path << ": " << stream.error().message() << '\n';
            stream.clear_error();
            return 1;
        }
    }
    return 0;
}
