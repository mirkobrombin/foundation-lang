#include <llvm/MC/TargetRegistry.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Target/TargetOptions.h>
#include <llvm/TargetParser/Triple.h>

#include <cstdint>
#include <mutex>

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
