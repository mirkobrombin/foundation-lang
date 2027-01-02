// Programs whose calls leave no frame. Every call of generated code gets a line in a table that
// leads from the address it returns to, to its place in the source. Only a call into C links a
// frame, which tells where the walk over the stack begins. The runtime reads both for a trace.
#include <llvm-c/Core.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/MapVector.h>
#include <llvm/ADT/StringMap.h>
#include <llvm/CodeGen/AsmPrinter.h>
#include <llvm/CodeGen/AsmPrinterHandler.h>
#include <llvm/CodeGen/MachineInstr.h>
#include <llvm/CodeGen/MachineModuleInfo.h>
#include <llvm/CodeGen/Passes.h>
#include <llvm/CodeGen/TargetPassConfig.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/DebugInfoMetadata.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/IntrinsicInst.h>
#include <llvm/IR/LegacyPassManager.h>
#include <llvm/IR/Module.h>
#include <llvm/MC/MCContext.h>
#include <llvm/MC/MCSectionELF.h>
#include <llvm/MC/MCStreamer.h>
#include <llvm/MC/TargetRegistry.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/Target/TargetMachine.h>
#include <llvm/Transforms/Utils/ModuleUtils.h>

#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

constexpr const char *namesKey = "fdn.functions";
constexpr const char *nativeKey = "fdn.native";
constexpr const char *nativeMark = "fdn-c";
constexpr const char *quietMark = "fdn-quiet";
// A function that C enters, which links a frame of its own.
constexpr const char *linksMark = "fdn-links";
constexpr const char *tableName = "fdn.calls";
constexpr const char *slotName = "fdn_frame_current_slot";
constexpr unsigned frameKind = 6;
// Added to the last place of a walk, behind which the linked frames go on.
constexpr std::uint32_t lastPlace = 1U << 31;

struct Place {
    std::uint32_t function;
    std::uint32_t line;
    std::uint32_t column;
    // One more than the place that called the function, or zero.
    std::uint32_t caller;
    bool operator<(const Place &other) const {
        return std::tie(function, line, column, caller) <
               std::tie(other.function, other.line, other.column, other.caller);
    }
};

struct Named {
    // One more than the place of the name of the package, or zero for a function of C.
    std::uint32_t package;
    std::uint32_t function;
    std::uint32_t source;
};

class Places {
public:
    explicit Places(const llvm::Module &module) {
        const auto *names = module.getNamedMetadata(namesKey);
        if (names == nullptr) return;
        for (const auto *node : names->operands()) {
            known_.push_back(add(string(node, 0), string(node, 1), string(node, 2), false));
        }
    }

    // One more than the place of an instruction with all the calls that were put in its place,
    // or zero when nothing of it shows in a trace.
    std::uint32_t at(const llvm::DILocation *location) {
        if (location == nullptr) return 0;
        const auto found = seen_.find(location);
        if (found != seen_.end()) return found->second;
        const auto outer = at(location->getInlinedAt());
        // The compiler numbers the functions that a trace shows from one.
        const auto number = location->getScope()->getSubprogram()->getVirtualIndex();
        const auto place = number == 0 || number > known_.size()
            ? outer
            : add({known_[number - 1], location->getLine(), location->getColumn(), outer});
        seen_[location] = place;
        return place;
    }

    // The functions that a call enters by name, the innermost first.
    std::uint32_t within(const llvm::MDNode *natives, std::uint32_t outer) {
        if (natives == nullptr) return outer;
        for (unsigned index = natives->getNumOperands(); index-- > 0;) {
            const auto *node = llvm::cast<llvm::MDNode>(natives->getOperand(index));
            const auto package = string(node, 0);
            const auto function = add(package, string(node, 1), string(node, 2), package.empty());
            outer = add({function, number(node, 3), number(node, 4), outer});
        }
        return outer;
    }

    const std::vector<Place> &places() const { return places_; }
    const std::vector<Named> &functions() const { return functions_; }
    const std::string &texts() const { return texts_; }

private:
    static llvm::StringRef string(const llvm::MDNode *node, unsigned index) {
        return llvm::cast<llvm::MDString>(node->getOperand(index))->getString();
    }

    static std::uint32_t number(const llvm::MDNode *node, unsigned index) {
        return static_cast<std::uint32_t>(
            llvm::mdconst::extract<llvm::ConstantInt>(node->getOperand(index))->getZExtValue());
    }

    std::uint32_t text(llvm::StringRef value) {
        const auto entry = textPlaces_.try_emplace(value, texts_.size());
        if (entry.second) {
            texts_.append(value.data(), value.size());
            texts_.push_back('\0');
        }
        return entry.first->second;
    }

    std::uint32_t add(llvm::StringRef package, llvm::StringRef function, llvm::StringRef source,
                      bool native) {
        const Named named{native ? 0 : text(package) + 1, text(function), text(source)};
        const auto entry = functionPlaces_.try_emplace(
            std::make_tuple(named.package, named.function, named.source), functions_.size());
        if (entry.second) functions_.push_back(named);
        return entry.first->second;
    }

    std::uint32_t add(const Place &place) {
        const auto entry = placePlaces_.try_emplace(place, places_.size() + 1);
        if (entry.second) places_.push_back(place);
        return entry.first->second;
    }

    std::vector<std::uint32_t> known_;
    llvm::DenseMap<const llvm::DILocation *, std::uint32_t> seen_;
    std::map<Place, std::uint32_t> placePlaces_;
    std::map<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>, std::uint32_t>
        functionPlaces_;
    llvm::StringMap<std::uint32_t> textPlaces_;
    std::vector<Place> places_;
    std::vector<Named> functions_;
    std::string texts_;
};

const llvm::Function *calledFunction(const llvm::CallBase &call) {
    return llvm::dyn_cast<llvm::Function>(call.getCalledOperand()->stripPointerCasts());
}

// Whether a call cannot fail, so that no trace shows it.
bool isQuiet(const llvm::CallBase &call) {
    const auto *callee = calledFunction(call);
    if (call.getMetadata(nativeKey) != nullptr || callee == nullptr) return false;
    return callee->isDeclaration() ? !callee->hasFnAttribute(nativeMark)
                                   : callee->hasFnAttribute(quietMark);
}

bool isPlainCall(const llvm::Instruction &instruction) {
    const auto *call = llvm::dyn_cast<llvm::CallInst>(&instruction);
    return call != nullptr && !call->isInlineAsm() && !llvm::isa<llvm::IntrinsicInst>(call);
}

// Links a frame before a call into C and takes it away behind it.
class Linker {
public:
    Linker(llvm::Module &module, Places &places)
        : module_(module), places_(places),
          pointer_(llvm::PointerType::get(module.getContext(), 0)) {
        auto &context = module.getContext();
        frame_ = llvm::StructType::getTypeByName(context, "fdn.frame");
        slot_ = module.getNamedGlobal(slotName);
        table_ = new llvm::GlobalVariable(module, llvm::Type::getInt8Ty(context), true,
            llvm::GlobalValue::ExternalLinkage, nullptr, tableName);
        table_->setVisibility(llvm::GlobalValue::HiddenVisibility);
        table_->setDSOLocal(true);
    }

    bool ready() const { return frame_ != nullptr && slot_ != nullptr; }

    void run() {
        for (auto &function : module_) {
            if (function.isDeclaration()) continue;
            // Its own frame serves for its own calls, and only code put there needs another.
            const auto links = function.hasFnAttribute(linksMark);
            std::vector<llvm::CallInst *> calls;
            for (auto &block : function) {
                for (auto &instruction : block) {
                    if (!isPlainCall(instruction)) continue;
                    auto &call = llvm::cast<llvm::CallInst>(instruction);
                    const auto *callee = calledFunction(call);
                    if (links && placeOf(call) == 0) continue;
                    if (call.getMetadata(nativeKey) != nullptr ||
                        (callee != nullptr && callee->hasFnAttribute(
                            callee->isDeclaration() ? nativeMark : linksMark))) {
                        calls.push_back(&call);
                    }
                }
            }
            if (calls.empty()) continue;
            llvm::IRBuilder<> entry(&*function.getEntryBlock().getFirstInsertionPt());
            auto *frame = entry.CreateAlloca(frame_, nullptr, "fdn.link");
            for (auto *call : calls) link(*call, frame, links);
        }
    }

private:
    std::uint32_t placeOf(const llvm::CallInst &call) {
        return places_.within(call.getMetadata(nativeKey), places_.at(call.getDebugLoc()));
    }

    void link(llvm::CallInst &call, llvm::AllocaInst *frame, bool last) {
        const auto place = placeOf(call);
        llvm::IRBuilder<> builder(&call);
        auto *previous = builder.CreateLoad(pointer_, slot_);
        llvm::Value *base = llvm::ConstantPointerNull::get(pointer_);
        if (!last) {
            base = builder.CreateIntrinsic(
                llvm::Intrinsic::frameaddress, {pointer_}, {builder.getInt32(0)});
        }
        builder.CreateStore(previous, builder.CreateStructGEP(frame_, frame, 0));
        builder.CreateStore(table_, builder.CreateStructGEP(frame_, frame, 1));
        builder.CreateStore(base, builder.CreateStructGEP(frame_, frame, 2));
        builder.CreateStore(builder.getInt32(place), builder.CreateStructGEP(frame_, frame, 4));
        builder.CreateStore(builder.getInt8(frameKind), builder.CreateStructGEP(frame_, frame, 6));
        builder.CreateStore(frame, slot_);
        // The callee reads the frame through the slot.
        call.setTailCallKind(llvm::CallInst::TCK_NoTail);
        if (call.doesNotReturn()) return;
        llvm::IRBuilder<> behind(call.getNextNode());
        behind.SetCurrentDebugLocation(call.getDebugLoc());
        behind.CreateStore(previous, slot_);
    }

    llvm::Module &module_;
    Places &places_;
    llvm::PointerType *pointer_;
    llvm::StructType *frame_ = nullptr;
    llvm::GlobalVariable *slot_ = nullptr;
    llvm::GlobalVariable *table_ = nullptr;
};

// Notes the address behind each call while the code is written, and writes the table at the end.
class CallTable final : public llvm::AsmPrinterHandler {
public:
    CallTable(llvm::AsmPrinter &printer, Places &places) : printer_(printer), places_(places) {}

    void beginFunction(const llvm::MachineFunction *) override {}
    void endFunction(const llvm::MachineFunction *) override {}
    void beginInstruction(const llvm::MachineInstr *instruction) override {
        current_ = instruction;
    }

    void endInstruction() override {
        const auto *instruction = current_;
        current_ = nullptr;
        if (instruction == nullptr || !instruction->isCall()) return;
        if (!entersGenerated(*instruction)) return;
        auto *behind = printer_.OutContext.createTempSymbol();
        printer_.OutStreamer->emitLabel(behind);
        auto &piece = pieces_[printer_.OutStreamer->getCurrentSectionOnly()];
        const auto &caller = instruction->getMF()->getFunction();
        const auto last = caller.hasFnAttribute(linksMark) ? lastPlace : 0;
        piece.emplace_back(behind, places_.at(instruction->getDebugLoc()) | last);
        ++count_;
    }

    void endModule() override {
        auto &stream = *printer_.OutStreamer;
        auto &context = printer_.OutContext;
        stream.switchSection(context.getELFSection(
            ".rodata.fdn_calls", llvm::ELF::SHT_PROGBITS, llvm::ELF::SHF_ALLOC));
        stream.emitValueToAlignment(llvm::Align(8));
        auto *start = context.getOrCreateSymbol(tableName);
        stream.emitLabel(start);
        const auto pieces = static_cast<std::uint32_t>(pieces_.size());
        const std::uint32_t entries = 6 * 4 + pieces * 4;
        const auto places = entries + count_ * 8;
        const auto functions = places + static_cast<std::uint32_t>(places_.places().size()) * 16;
        const auto texts = functions + static_cast<std::uint32_t>(places_.functions().size()) * 12;
        stream.emitInt32(pieces);
        stream.emitInt32(entries);
        stream.emitInt32(places);
        stream.emitInt32(functions);
        stream.emitInt32(texts);
        stream.emitInt32(0);
        for (const auto &piece : pieces_) stream.emitInt32(piece.second.size());
        for (const auto &piece : pieces_) {
            for (const auto &[address, place] : piece.second) {
                auto *here = context.createTempSymbol();
                stream.emitLabel(here);
                printer_.emitLabelDifference(address, here, 4);
                stream.emitInt32(place);
            }
        }
        for (const auto &place : places_.places()) {
            stream.emitInt32(place.function);
            stream.emitInt32(place.line);
            stream.emitInt32(place.column);
            stream.emitInt32(place.caller);
        }
        for (const auto &function : places_.functions()) {
            stream.emitInt32(function.package);
            stream.emitInt32(function.function);
            stream.emitInt32(function.source);
        }
        stream.emitBytes(places_.texts());
    }

private:
    // A frame is linked around a call into C, and a call that cannot fail shows nowhere.
    static bool entersGenerated(const llvm::MachineInstr &instruction) {
        for (const auto &operand : instruction.operands()) {
            if (operand.isSymbol()) return false;
            if (!operand.isGlobal()) continue;
            const auto *function = llvm::dyn_cast<llvm::Function>(operand.getGlobal());
            if (function == nullptr) continue;
            return !function->isDeclaration() && !function->hasFnAttribute(quietMark);
        }
        return true;
    }

    llvm::AsmPrinter &printer_;
    Places &places_;
    const llvm::MachineInstr *current_ = nullptr;
    // The calls of each section, where the addresses rise.
    using Calls = std::vector<std::pair<llvm::MCSymbol *, std::uint32_t>>;
    llvm::MapVector<const llvm::MCSection *, Calls> pieces_;
    std::uint32_t count_ = 0;
};

}

// Takes the mark of a function that cannot fail from every function with a call that can.
static void dropFalseMarks(llvm::Module &module) {
    for (bool changed = true; changed;) {
        changed = false;
        for (auto &function : module) {
            if (function.isDeclaration() || !function.hasFnAttribute(quietMark)) continue;
            const auto fails = [](const llvm::Instruction &instruction) {
                return isPlainCall(instruction) &&
                       !isQuiet(llvm::cast<llvm::CallInst>(instruction));
            };
            if (llvm::none_of(llvm::instructions(function), fails)) continue;
            function.removeFnAttr(quietMark);
            changed = true;
        }
    }
}

// Keeps what a walk over the stack needs while the code is optimized: the chain of base pointers
// and one address for every call. Returns whether the calls of this module leave no frames.
extern "C" std::int32_t foundation_llvm_prepare_calls(void *handle) {
    auto &module = *static_cast<llvm::Module *>(handle);
    if (module.getNamedMetadata(namesKey) == nullptr) return 0;
    // No code names it yet.
    if (auto *slot = module.getNamedGlobal(slotName)) llvm::appendToCompilerUsed(module, {slot});
    dropFalseMarks(module);
    for (auto &function : module) {
        if (function.isDeclaration() || function.hasFnAttribute(quietMark)) continue;
        function.addFnAttr("frame-pointer", "all");
        function.addFnAttr("disable-tail-calls", "true");
        for (auto &block : function) {
            for (auto &instruction : block) {
                if (!isPlainCall(instruction)) continue;
                auto &call = llvm::cast<llvm::CallInst>(instruction);
                if (!isQuiet(call)) call.setCannotMerge();
            }
        }
    }
    return 1;
}

// Writes the object of a prepared module with the table of its calls.
extern "C" std::int32_t foundation_llvm_emit_calls(
    void *targetMachine, void *handle, const std::uint8_t *path, char **message) {
    auto &machine = *static_cast<llvm::TargetMachine *>(targetMachine);
    auto &module = *static_cast<llvm::Module *>(handle);
    const auto fail = [message](const std::string &reason) {
        *message = LLVMCreateMessage(reason.c_str());
        return 1;
    };
    Places places(module);
    Linker linker(module, places);
    if (!linker.ready()) return fail("the module has no frames");
    linker.run();

    std::error_code error;
    const auto *file = reinterpret_cast<const char *>(path);
    llvm::raw_fd_ostream stream(file, error, llvm::sys::fs::OF_None);
    if (error) return fail(error.message());
    llvm::legacy::PassManager passes;
    auto *info = new llvm::MachineModuleInfoWrapperPass(&machine);
    auto *config = machine.createPassConfig(passes);
    config->setDisableVerify(true);
    passes.add(config);
    passes.add(info);
    if (config->addISelPasses()) return fail("the target cannot select instructions");
    config->addMachinePasses();
    config->setInitialized();
    auto streamer = machine.createMCStreamer(
        stream, nullptr, llvm::CodeGenFileType::ObjectFile, info->getMMI().getContext());
    if (!streamer) return fail(llvm::toString(streamer.takeError()));
    auto *printer = machine.getTarget().createAsmPrinter(machine, std::move(*streamer));
    if (printer == nullptr) return fail("the target cannot write objects");
    printer->addAsmPrinterHandler(std::make_unique<CallTable>(*printer, places));
    passes.add(printer);
    passes.add(llvm::createFreeMachineFunctionPass());
    passes.run(module);
    stream.close();
    if (stream.has_error()) {
        const auto reason = stream.error().message();
        stream.clear_error();
        return fail(reason);
    }
    return 0;
}
