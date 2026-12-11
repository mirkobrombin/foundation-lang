#include "foundation/codegen.hpp"
#include "foundation/lower.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iomanip>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

namespace foundation {

namespace {

[[noreturn]] void internalError(const char *message) {
    std::fputs("foundation compiler internal error: ", stderr);
    std::fputs(message, stderr);
    std::fputc('\n', stderr);
    std::abort();
}

FirBinaryOperator assignmentBinary(FirAssignmentOperator operation) {
    switch (operation) {
    case FirAssignmentOperator::Add:
        return FirBinaryOperator::Add;
    case FirAssignmentOperator::Subtract:
        return FirBinaryOperator::Subtract;
    case FirAssignmentOperator::Multiply:
        return FirBinaryOperator::Multiply;
    case FirAssignmentOperator::Divide:
        return FirBinaryOperator::Divide;
    case FirAssignmentOperator::Remainder:
        return FirBinaryOperator::Remainder;
    case FirAssignmentOperator::ShiftLeft:
        return FirBinaryOperator::ShiftLeft;
    case FirAssignmentOperator::ShiftRight:
        return FirBinaryOperator::ShiftRight;
    case FirAssignmentOperator::Assign:
        break;
    }
    internalError("plain assignment has no binary operation");
}

std::string cString(std::string_view value) {
    std::ostringstream out;
    out << '"';
    for (const auto raw : value) {
        const auto byte = static_cast<unsigned char>(raw);
        switch (byte) {
        case '\\':
            out << "\\\\";
            break;
        case '"':
            out << "\\\"";
            break;
        case '\n':
            out << "\\n";
            break;
        case '\r':
            out << "\\r";
            break;
        case '\t':
            out << "\\t";
            break;
        default:
            if (byte >= 0x20 && byte <= 0x7e) {
                out << static_cast<char>(byte);
            } else {
                out << '\\' << std::oct << std::setw(3) << std::setfill('0')
                    << static_cast<unsigned int>(byte) << std::dec;
            }
            break;
        }
    }
    out << '"';
    return out.str();
}

std::string cHeaderGuard(std::string_view identity) {
    std::string guard = "FOUNDATION_";
    guard.reserve(guard.size() + identity.size() + 8);
    for (const auto raw : identity) {
        const auto byte = static_cast<unsigned char>(raw);
        guard.push_back(std::isalnum(byte) != 0
                            ? static_cast<char>(std::toupper(byte))
                            : '_');
    }
    guard += "_C_ABI_H";
    return guard;
}

std::string cTypeTag(const Type &type) {
    switch (type.kind) {
    case TypeKind::Void:
        return "void";
    case TypeKind::Never:
        return "never";
    case TypeKind::I8:
        return "i8";
    case TypeKind::I16:
        return "i16";
    case TypeKind::I32:
        return "i32";
    case TypeKind::I64:
        return "i64";
    case TypeKind::U8:
        return "u8";
    case TypeKind::U16:
        return "u16";
    case TypeKind::U32:
        return "u32";
    case TypeKind::U64:
        return "u64";
    case TypeKind::Isize:
        return "isize";
    case TypeKind::Usize:
        return "usize";
    case TypeKind::F32:
        return "f32";
    case TypeKind::F64:
        return "f64";
    case TypeKind::Bool:
        return "bool";
    case TypeKind::String:
        return "string";
    case TypeKind::Raw:
        return "raw_" +
               (type.arguments.size() == 1 ? cTypeTag(type.arguments.front()) : "invalid");
    case TypeKind::RawConst:
        return "raw_const_" +
               (type.arguments.size() == 1 ? cTypeTag(type.arguments.front()) : "invalid");
    case TypeKind::Array:
        return "array_" + std::to_string(type.declaration) + '_' +
               (type.arguments.size() == 1 ? cTypeTag(type.arguments.front()) : "invalid");
    case TypeKind::Slice:
        return "slice_" +
               (type.arguments.size() == 1 ? cTypeTag(type.arguments.front()) : "invalid");
    case TypeKind::Own:
        return "own_" +
               (type.arguments.size() == 1 ? cTypeTag(type.arguments.front()) : "invalid");
    case TypeKind::View:
        if (type.declaration == 1) {
            return "read_" +
                   (type.arguments.size() == 1 ? cTypeTag(type.arguments.front()) : "invalid");
        }
        if (type.arguments.size() == 1 &&
            type.arguments.front().kind == TypeKind::Contract) {
            return "contract_" + std::to_string(type.arguments.front().declaration);
        }
        return "view_" +
               (type.arguments.size() == 1 ? cTypeTag(type.arguments.front()) : "invalid");
    case TypeKind::Edit:
        if (type.arguments.size() == 1 &&
            type.arguments.front().kind == TypeKind::Contract) {
            return "contract_" + std::to_string(type.arguments.front().declaration);
        }
        return "edit_" +
               (type.arguments.size() == 1 ? cTypeTag(type.arguments.front()) : "invalid");
    case TypeKind::Struct:
        return "struct_" + std::to_string(type.declaration);
    case TypeKind::Enum:
        return "enum_" + std::to_string(type.declaration);
    case TypeKind::Contract:
        return "contract_" + std::to_string(type.declaration);
    case TypeKind::Function: {
        std::string result = isVariadicCFunction(type) ? "c_variadic_function"
                             : isCFunction(type)       ? "c_function"
                                                       : "function";
        for (const auto &argument : type.arguments) {
            result += '_' + cTypeTag(argument);
        }
        return result;
    }
    case TypeKind::Task:
        return "task_" +
               (type.arguments.size() == 1 ? cTypeTag(type.arguments.front()) : "invalid");
    case TypeKind::Channel:
        return "channel_" +
               (type.arguments.size() == 1 ? cTypeTag(type.arguments.front()) : "invalid");
    case TypeKind::Sender:
        return "sender_" +
               (type.arguments.size() == 1 ? cTypeTag(type.arguments.front()) : "invalid");
    case TypeKind::Receiver:
        return "receiver_" +
               (type.arguments.size() == 1 ? cTypeTag(type.arguments.front()) : "invalid");
    case TypeKind::Parameter:
    case TypeKind::Invalid:
        break;
    }
    return "invalid";
}

std::string arrayName(const Type &type) { return "fdn_" + cTypeTag(type); }

std::string sliceName(const Type &type) { return "fdn_" + cTypeTag(type); }

std::string channelDropName(const Type &type) {
    return "fdn_channel_drop_" + cTypeTag(type);
}

std::string cType(const Type &type) {
    switch (type.kind) {
    case TypeKind::Void:
    case TypeKind::Never:
        return "void";
    case TypeKind::I8:
        return "int8_t";
    case TypeKind::I16:
        return "int16_t";
    case TypeKind::I32:
        return "int32_t";
    case TypeKind::I64:
        return "int64_t";
    case TypeKind::U8:
        return "uint8_t";
    case TypeKind::U16:
        return "uint16_t";
    case TypeKind::U32:
        return "uint32_t";
    case TypeKind::U64:
        return "uint64_t";
    case TypeKind::Isize:
        return "intptr_t";
    case TypeKind::Usize:
        return "size_t";
    case TypeKind::F32:
        return "float";
    case TypeKind::F64:
        return "double";
    case TypeKind::Bool:
        return "bool";
    case TypeKind::String:
        return "fdn_string";
    case TypeKind::Raw:
        return type.arguments.size() == 1 ? cType(type.arguments.front()) + " *" : "void *";
    case TypeKind::RawConst:
        if (type.arguments.size() != 1) {
            return "const void *";
        }
        if (type.arguments.front().kind == TypeKind::Raw ||
            type.arguments.front().kind == TypeKind::RawConst) {
            return cType(type.arguments.front()) + " const *";
        }
        return "const " + cType(type.arguments.front()) + " *";
    case TypeKind::Array:
        return arrayName(type);
    case TypeKind::Slice:
        break;
    case TypeKind::Own:
        return type.arguments.size() == 1 ? cType(type.arguments.front()) + " *" : "void *";
    case TypeKind::Edit:
        if (type.arguments.size() == 1 &&
            type.arguments.front().kind == TypeKind::Contract) {
            return "fdn_contract_" + std::to_string(type.arguments.front().declaration);
        }
        if (type.arguments.size() == 1 && type.arguments.front().kind == TypeKind::Slice) {
            return sliceName(type);
        }
        return type.arguments.size() == 1 ? cType(type.arguments.front()) + " *" : "void *";
    case TypeKind::View:
        if (type.arguments.size() == 1 &&
            type.arguments.front().kind == TypeKind::Contract) {
            return "fdn_contract_" + std::to_string(type.arguments.front().declaration);
        }
        if (type.arguments.size() == 1 && type.arguments.front().kind == TypeKind::Slice) {
            return sliceName(type);
        }
        return type.arguments.size() == 1 ? "const " + cType(type.arguments.front()) + " *"
                                          : "const void *";
    case TypeKind::Parameter:
        break;
    case TypeKind::Struct:
        return "fdn_struct_" + std::to_string(type.declaration);
    case TypeKind::Enum:
        return "fdn_enum_" + std::to_string(type.declaration);
    case TypeKind::Contract:
        return "fdn_contract_" + std::to_string(type.declaration);
    case TypeKind::Function:
        return "fdn_" + cTypeTag(type);
    case TypeKind::Task:
        return "fdn_task *";
    case TypeKind::Channel:
        return "fdn_channel_pair";
    case TypeKind::Sender:
    case TypeKind::Receiver:
        return "fdn_channel *";
    case TypeKind::Invalid:
        break;
    }
    return "void";
}

std::string safeName(std::string_view name) {
    std::string result;
    result.reserve(name.size());
    for (const auto value : name) {
        const auto byte = static_cast<unsigned char>(value);
        result.push_back(std::isalnum(byte) != 0 ? value : '_');
    }
    return result;
}

std::string_view unqualifiedName(std::string_view name) {
    const auto separator = name.rfind('.');
    return name.substr(separator == std::string_view::npos ? 0 : separator + 1);
}

std::string traceFunctionName(const FirFunction &function) {
    if (function.testName.has_value()) {
        return "test \"" + *function.testName + '"';
    }
    constexpr std::string_view fieldDefault{"$field_default."};
    if (const auto marker = function.name.find(fieldDefault);
        marker != std::string::npos) {
        return function.name.substr(marker + fieldDefault.size()) + " default";
    }
    if (!function.packageName.empty() &&
        function.name.starts_with(function.packageName + '.')) {
        return function.name.substr(function.packageName.size() + 1);
    }
    return std::string(unqualifiedName(function.name));
}

std::string functionName(const FirProgram &program, FirFunctionId id) {
    if (id == program.main) {
        return "fdn_program_main";
    }
    const auto &function = program.functions[id];
    auto name = "fdn_fn_" + safeName(function.name) + "_" + std::to_string(function.source);
    if (function.generic) {
        name += "_g" + std::to_string(id);
    }
    return name;
}

std::string functionAdapterName(const FirProgram &program, FirFunctionId id) {
    return functionName(program, id) + "_value_adapter";
}

std::vector<Type> variadicExtras(const FirProgram &program, const FirFunction &caller,
                                 const FirCallExpression &call) {
    std::vector<Type> extras;
    const auto fixed = program.functions[call.function].parameters.size();
    for (auto index = fixed; index < call.arguments.size(); ++index) {
        extras.push_back(caller.expressions[call.arguments[index]].type);
    }
    return extras;
}

bool isVariadicCall(const FirProgram &program, const FirCallExpression &call) {
    return call.kind == FirCallKind::Function && call.function < program.functions.size() &&
           program.functions[call.function].variadic &&
           call.arguments.size() > program.functions[call.function].parameters.size();
}

std::string variadicWrapperName(const FirProgram &program, FirFunctionId id,
                                const std::vector<Type> &extras) {
    auto name = functionName(program, id) + "_va";
    for (const auto &extra : extras) {
        name += '_';
        for (const auto character : cType(extra)) {
            name += std::isalnum(static_cast<unsigned char>(character)) != 0 ? character : '_';
        }
    }
    return name;
}

std::string taskFrameName(const FirProgram &program, FirFunctionId id) {
    return functionName(program, id) + "_task_frame";
}

std::string taskPollName(const FirProgram &program, FirFunctionId id) {
    return functionName(program, id) + "_task_poll";
}

std::string taskMoveResultName(const FirProgram &program, FirFunctionId id) {
    return functionName(program, id) + "_task_move_result";
}

std::string taskDropFrameName(const FirProgram &program, FirFunctionId id) {
    return functionName(program, id) + "_task_drop_frame";
}

std::string blockingWorkName(const FirProgram &program, FirFunctionId function,
                             FirExpressionId expression) {
    return functionName(program, function) + "_blocking_" + std::to_string(expression);
}

std::string blockingJobName(FirExpressionId expression) {
    return "fdn_blocking_job_" + std::to_string(expression);
}

std::string callbackStartName(const FirProgram &program, FirFunctionId function,
                              FirExpressionId expression) {
    return functionName(program, function) + "_callback_start_" +
           std::to_string(expression);
}

std::string callbackCancelName(const FirProgram &program, FirFunctionId function,
                               FirExpressionId expression) {
    return functionName(program, function) + "_callback_cancel_" +
           std::to_string(expression);
}

std::string callbackOperationName(FirExpressionId expression) {
    return "fdn_callback_operation_" + std::to_string(expression);
}

std::string closureEnvironmentName(const FirProgram &program, FirFunctionId id) {
    return functionName(program, id) + "_environment";
}

std::string closureDropName(const FirProgram &program, FirFunctionId id) {
    return closureEnvironmentName(program, id) + "_drop";
}

std::string localName(const FirFunction &function, FirLocalId id) {
    return "fdn_local_" + safeName(function.locals[id].name) + "_" + std::to_string(id);
}

std::string fieldName(FirFieldId id) { return "fdn_field_" + std::to_string(id); }

std::string enumTag(FirEnumId type, FirVariantId variant) {
    return "FDN_ENUM_" + std::to_string(type) + "_VARIANT_" + std::to_string(variant);
}

std::string payloadName(FirVariantId variant) {
    return "fdn_payload_" + std::to_string(variant);
}

std::string vtableName(const Type &contract, const Type &concrete) {
    return "fdn_vtable_c" + std::to_string(contract.declaration) + "_s" +
           std::to_string(concrete.declaration);
}

std::string indentation(unsigned int depth) { return std::string(depth * 4, ' '); }

std::vector<std::string> orderArguments(const std::vector<std::string> &arguments,
                                        const std::vector<std::size_t> &parameters) {
    if (parameters.empty()) {
        return arguments;
    }
    if (parameters.size() != arguments.size()) {
        internalError("call argument mapping has the wrong size");
    }
    std::vector<std::string> ordered(arguments.size());
    std::vector<bool> assigned(arguments.size());
    for (std::size_t source = 0; source < arguments.size(); ++source) {
        const auto parameter = parameters[source];
        if (parameter >= ordered.size() || assigned[parameter]) {
            internalError("call argument mapping is invalid");
        }
        ordered[parameter] = arguments[source];
        assigned[parameter] = true;
    }
    return ordered;
}

std::string integerConstant(const FirIntegerExpression &value, Type type) {
    const auto magnitude = std::to_string(value.magnitude);
    if (isUnsignedInteger(type)) {
        const auto macro = type == u8Type    ? "UINT8_C"
                           : type == u16Type ? "UINT16_C"
                           : type == u32Type ? "UINT32_C"
                                             : "UINT64_C";
        const auto constant = std::string(macro) + '(' + magnitude + ')';
        if (type == usizeType) {
            return "((size_t)" + constant + ')';
        }
        return constant;
    }

    if (type == isizeType) {
        if (value.negative &&
            value.magnitude ==
                static_cast<std::uint64_t>(std::numeric_limits<std::intptr_t>::max()) + 1) {
            return "(-INTPTR_MAX - 1)";
        }
        const auto constant = "INT64_C(" + magnitude + ')';
        return value.negative ? "((intptr_t)-" + constant + ')'
                              : "((intptr_t)" + constant + ')';
    }

    const auto macro = type == i8Type    ? "INT8_C"
                       : type == i16Type ? "INT16_C"
                       : type == i32Type ? "INT32_C"
                                         : "INT64_C";
    const auto maximum = type == i8Type    ? UINT64_C(127)
                         : type == i16Type ? UINT64_C(32767)
                         : type == i32Type ? UINT64_C(2147483647)
                                           : UINT64_C(9223372036854775807);
    if (value.negative && value.magnitude == maximum + 1) {
        const auto maximumConstant = std::string(macro) + '(' + std::to_string(maximum) + ')';
        return "(-" + maximumConstant + " - " + std::string(macro) + "(1))";
    }
    const auto constant = std::string(macro) + '(' + magnitude + ')';
    return value.negative ? "(-" + constant + ')' : constant;
}

std::string cMinimum(Type type) {
    switch (type.kind) {
    case TypeKind::I8:
        return "INT8_MIN";
    case TypeKind::I16:
        return "INT16_MIN";
    case TypeKind::I32:
        return "INT32_MIN";
    case TypeKind::I64:
        return "INT64_MIN";
    case TypeKind::Isize:
        return "INTPTR_MIN";
    default:
        return "0";
    }
}

std::string cMaximum(Type type) {
    switch (type.kind) {
    case TypeKind::I8:
        return "INT8_MAX";
    case TypeKind::I16:
        return "INT16_MAX";
    case TypeKind::I32:
        return "INT32_MAX";
    case TypeKind::I64:
        return "INT64_MAX";
    case TypeKind::Isize:
        return "INTPTR_MAX";
    case TypeKind::U8:
        return "UINT8_MAX";
    case TypeKind::U16:
        return "UINT16_MAX";
    case TypeKind::U32:
        return "UINT32_MAX";
    case TypeKind::U64:
        return "UINT64_MAX";
    case TypeKind::Usize:
        return "SIZE_MAX";
    default:
        return "0";
    }
}

std::string integerRangeCondition(Type type, std::string_view value) {
    if (isSignedInteger(type)) {
        return "((long double)(" + std::string(value) + ") >= (long double)" +
               cMinimum(type) + " && (long double)(" + std::string(value) +
               ") < ((long double)" + cMaximum(type) + " + 1.0L))";
    }
    return "((long double)(" + std::string(value) +
           ") >= 0.0L && (long double)(" + std::string(value) +
           ") < ((long double)" + cMaximum(type) + " + 1.0L))";
}

Type substitute(const Type &type, const std::vector<Type> &arguments) {
    if (type.kind == TypeKind::Parameter) {
        return type.declaration < arguments.size() ? arguments[type.declaration] : invalidType;
    }
    auto result = type;
    for (auto &argument : result.arguments) {
        argument = substitute(argument, arguments);
    }
    return result;
}

std::string typeKey(const Type &type) {
    std::string result = std::to_string(static_cast<unsigned int>(type.kind)) + ':' +
                         std::to_string(type.declaration);
    if (!type.arguments.empty()) {
        result += '<';
        for (const auto &argument : type.arguments) {
            result += typeKey(argument) + ';';
        }
        result += '>';
    }
    return result;
}

bool isCopyParameterType(const FirProgram &program, const Type &type) {
    if (isMachineScalar(type) && type != voidType && type != neverType) {
        return true;
    }
    if (type.kind == TypeKind::Raw || type.kind == TypeKind::RawConst) {
        return type.arguments.size() == 1;
    }
    if (isCFunction(type)) {
        return true;
    }
    if (type.kind == TypeKind::Array && type.arguments.size() == 1) {
        return isCopyParameterType(program, type.arguments.front());
    }
    if (type.kind == TypeKind::Struct && type.declaration < program.structs.size()) {
        const auto &declaration = program.structs[type.declaration];
        return !declaration.dropFunction.has_value() &&
               std::all_of(declaration.fields.begin(), declaration.fields.end(),
                           [&](const FirStructField &field) {
                               return isCopyParameterType(program, field.type);
                           });
    }
    if (type.kind == TypeKind::Enum && type.declaration < program.enums.size()) {
        return std::all_of(program.enums[type.declaration].variants.begin(),
                           program.enums[type.declaration].variants.end(),
                           [&](const FirEnumVariant &variant) {
                               return !variant.payload.has_value() ||
                                      isCopyParameterType(program, *variant.payload);
                           });
    }
    return false;
}

class Monomorphizer {
  public:
    explicit Monomorphizer(const FirProgram &source) : source_(source) {}

    FirProgram run() {
        instantiateDataSymbols(std::nullopt);
        result_.main = instantiateFunction(source_.main, {});
        for (std::size_t index = 0; index < source_.functions.size(); ++index) {
            const auto &function = source_.functions[index];
            if (function.cSymbol.has_value() && function.hasBody) {
                static_cast<void>(instantiateFunction(index, {}));
            }
        }
        return std::move(result_);
    }

    FirProgram runPackageInterface(std::string_view packageName) {
        instantiateDataSymbols(packageName);
        for (std::size_t index = 0; index < source_.functions.size(); ++index) {
            const auto &function = source_.functions[index];
            if (function.cSymbol.has_value() && function.hasBody &&
                function.packageName == packageName) {
                static_cast<void>(instantiateFunction(index, {}));
            }
        }
        return std::move(result_);
    }

    void instantiateDataSymbols(std::optional<std::string_view> packageName) {
        for (auto symbol : source_.dataSymbols) {
            if (packageName.has_value() && symbol.kind != FirDataSymbolKind::Import &&
                symbol.packageName != *packageName) {
                symbol.kind = FirDataSymbolKind::Import;
                symbol.initializer.reset();
                symbol.section.reset();
            }
            symbol.type = instantiateType(symbol.type);
            if (symbol.initializer.has_value()) {
                instantiateConstant(*symbol.initializer);
            }
            result_.dataSymbols.push_back(std::move(symbol));
        }
    }

    void instantiateConstant(FirConstant &constant) {
        constant.type = instantiateType(constant.type);
        if (constant.kind == FirConstantKind::Function) {
            constant.function = instantiateFunction(constant.function, {});
        }
        for (auto &element : constant.elements) {
            instantiateConstant(element);
        }
    }

    FirProgram runSourcePackage(std::string_view packageName) {
        preserveSourceTypes_ = true;
        result_.structs = source_.structs;
        result_.enums = source_.enums;
        result_.contracts = source_.contracts;
        result_.attributeDeclarations = source_.attributeDeclarations;
        for (std::size_t index = 0; index < source_.functions.size(); ++index) {
            const auto &function = source_.functions[index];
            if (function.exported && function.hasBody && function.packageName == packageName &&
                function.typeParameterCount == 0) {
                static_cast<void>(instantiateFunction(index, {}));
            }
        }
        instantiateReachableSourceMembers(packageName);
        for (auto &function : result_.functions) {
            if (function.generic && !function.method) {
                function.exported = false;
            }
        }
        return std::move(result_);
    }

  private:
    void collectSourceStructs(const Type &type, std::map<std::string, Type> &types) const {
        for (const auto &argument : type.arguments) {
            collectSourceStructs(argument, types);
        }
        if (type.kind == TypeKind::Struct && type.declaration < source_.structs.size()) {
            const auto key = sourceTypeKey(type);
            if (!types.emplace(key, type).second) {
                return;
            }
            const auto &declaration = source_.structs[type.declaration];
            if (type.arguments.size() != declaration.typeParameterCount) {
                return;
            }
            for (const auto &field : declaration.fields) {
                collectSourceStructs(substitute(field.type, type.arguments), types);
            }
            return;
        }
        if (type.kind != TypeKind::Enum || type.declaration >= source_.enums.size()) {
            return;
        }
        const auto &declaration = source_.enums[type.declaration];
        if (type.arguments.size() != declaration.typeParameterCount) {
            return;
        }
        for (const auto &variant : declaration.variants) {
            if (variant.payload.has_value()) {
                collectSourceStructs(substitute(*variant.payload, type.arguments), types);
            }
        }
    }

    void instantiateReachableSourceMembers(std::string_view packageName) {
        std::set<std::string> handled;
        while (true) {
            std::map<std::string, Type> types;
            for (const auto &function : result_.functions) {
                collectSourceStructs(function.returnType, types);
                for (const auto &local : function.locals) {
                    collectSourceStructs(local.type, types);
                }
                for (const auto &expression : function.expressions) {
                    collectSourceStructs(expression.type, types);
                }
            }

            auto instantiated = false;
            for (const auto &[key, type] : types) {
                if (!handled.insert(key).second || type.declaration >= source_.structs.size()) {
                    continue;
                }
                const auto &owner = source_.structs[type.declaration].name;
                for (FirFunctionId id{}; id < source_.functions.size(); ++id) {
                    const auto &function = source_.functions[id];
                    const auto separator = function.name.rfind('.');
                    if (!function.method || !function.exported || !function.hasBody ||
                        function.packageName != packageName ||
                        function.typeParameterCount != type.arguments.size() ||
                        separator == std::string::npos ||
                        function.name.substr(0, separator) != owner) {
                        continue;
                    }
                    static_cast<void>(instantiateFunction(id, type.arguments));
                    instantiated = true;
                }
            }
            if (!instantiated) {
                return;
            }
        }
    }
    bool isCopySourceParameterType(const Type &type,
                                   std::unordered_set<std::string> &active) const {
        if (isMachineScalar(type) && type != voidType && type != neverType) {
            return true;
        }
        if (type.kind == TypeKind::Raw || type.kind == TypeKind::RawConst) {
            return type.arguments.size() == 1;
        }
        if (isCFunction(type)) {
            return true;
        }
        if (type.kind == TypeKind::Array && type.arguments.size() == 1) {
            return isCopySourceParameterType(type.arguments.front(), active);
        }
        if (type.kind != TypeKind::Struct && type.kind != TypeKind::Enum) {
            return false;
        }

        const auto key = typeKey(type);
        if (!active.insert(key).second) {
            return false;
        }
        const auto removeActive = [&]() { active.erase(key); };

        if (type.kind == TypeKind::Struct) {
            if (type.declaration >= source_.structs.size()) {
                removeActive();
                return false;
            }
            const auto &declaration = source_.structs[type.declaration];
            if (declaration.dropFunction.has_value()) {
                removeActive();
                return false;
            }
            const auto copy = std::all_of(
                declaration.fields.begin(), declaration.fields.end(),
                [&](const FirStructField &field) {
                    return isCopySourceParameterType(
                        substitute(field.type, type.arguments), active);
                });
            removeActive();
            return copy;
        }

        if (type.declaration >= source_.enums.size()) {
            removeActive();
            return false;
        }
        const auto &declaration = source_.enums[type.declaration];
        const auto copy = std::all_of(
            declaration.variants.begin(), declaration.variants.end(),
            [&](const FirEnumVariant &variant) {
                return !variant.payload.has_value() ||
                       isCopySourceParameterType(
                           substitute(*variant.payload, type.arguments), active);
            });
        removeActive();
        return copy;
    }

    bool isCopySourceParameterType(const Type &type) const {
        std::unordered_set<std::string> active;
        return isCopySourceParameterType(type, active);
    }

    bool copyParameterType(const Type &type) const {
        return preserveSourceTypes_ ? isCopySourceParameterType(type)
                                    : isCopyParameterType(result_, type);
    }

    std::string sourceTypeKey(const Type &type) const {
        if (type.kind == TypeKind::View && type.declaration == 1 &&
            type.arguments.size() == 1 &&
            isCopySourceParameterType(type.arguments.front())) {
            return sourceTypeKey(type.arguments.front());
        }
        std::string result;
        if (type.kind == TypeKind::Struct && type.declaration < source_.structs.size()) {
            result = "struct:" + source_.structs[type.declaration].name;
        } else if (type.kind == TypeKind::Enum &&
                   type.declaration < source_.enums.size()) {
            result = "enum:" + source_.enums[type.declaration].name;
        } else if (type.kind == TypeKind::Contract &&
                   type.declaration < source_.contracts.size()) {
            result = "contract:" + source_.contracts[type.declaration].name;
        } else {
            result = std::to_string(static_cast<unsigned int>(type.kind)) + ':' +
                     std::to_string(type.declaration);
        }
        if (!type.arguments.empty()) {
            result += '<';
            for (const auto &argument : type.arguments) {
                result += sourceTypeKey(argument) + ';';
            }
            result += '>';
        }
        return result;
    }

    std::string sourceFunctionKey(FirFunctionId function,
                                  const std::vector<Type> &arguments) const {
        std::string result = std::to_string(function) + '<';
        for (const auto &argument : arguments) {
            result += sourceTypeKey(argument) + ';';
        }
        result += '>';
        return result;
    }

    struct ImplementationMatch {
        Type contract{invalidType};
        std::optional<FirFieldId> delegate;
        bool ambiguous{};
    };

    struct StaticContractTarget {
        FirFunctionId function{};
        std::vector<Type> typeArguments;
        bool contractDefault{};
        Type defaultContract{invalidType};
        std::vector<FirFieldId> delegatePath;
    };

    std::optional<ImplementationMatch> implementedContract(const Type &concrete,
                                                           FirContractId contract) const {
        if (concrete.kind != TypeKind::Struct || concrete.declaration >= source_.structs.size()) {
            return std::nullopt;
        }
        struct Pending {
            Type contract{invalidType};
            std::optional<FirFieldId> delegate;
        };
        std::vector<Pending> pending;
        const auto &declaration = source_.structs[concrete.declaration];
        for (std::size_t index = 0; index < declaration.implementations.size(); ++index) {
            const auto &implementation = declaration.implementations[index];
            if (implementation.kind != TypeKind::Contract) {
                continue;
            }
            const auto delegate = index < declaration.implementationDelegates.size()
                                      ? declaration.implementationDelegates[index]
                                      : std::nullopt;
            pending.push_back({substitute(implementation, concrete.arguments), delegate});
        }
        std::unordered_set<std::string> visited;
        std::optional<ImplementationMatch> result;
        while (!pending.empty()) {
            auto current = std::move(pending.back());
            pending.pop_back();
            const auto key = sourceTypeKey(current.contract) + ':' +
                             (current.delegate.has_value() ? std::to_string(*current.delegate)
                                                           : std::string{"local"});
            if (!visited.emplace(key).second) {
                continue;
            }
            if (current.contract.declaration == contract) {
                if (!result.has_value()) {
                    result = ImplementationMatch{current.contract, current.delegate, false};
                } else if (result->contract != current.contract ||
                           result->delegate != current.delegate) {
                    result->ambiguous = true;
                }
                continue;
            }
            if (current.contract.declaration >= source_.contracts.size()) {
                continue;
            }
            for (const auto &parent : source_.contracts[current.contract.declaration].parents) {
                pending.push_back(
                    {substitute(parent, current.contract.arguments), current.delegate});
            }
        }
        return result;
    }

    std::optional<FirFunctionId> concreteMethod(const Type &concrete,
                                                std::string_view method) const {
        if (concrete.kind != TypeKind::Struct || concrete.declaration >= source_.structs.size()) {
            return std::nullopt;
        }
        const auto name = source_.structs[concrete.declaration].name + '.' + std::string(method);
        for (FirFunctionId function{}; function < source_.functions.size(); ++function) {
            const auto &candidate = source_.functions[function];
            if (candidate.method && candidate.name == name &&
                candidate.typeParameterCount == concrete.arguments.size()) {
                return function;
            }
        }
        return std::nullopt;
    }

    std::optional<StaticContractTarget>
    staticContractTarget(const Type &concrete, const Type &contract, std::size_t method,
                         std::unordered_set<std::string> &active) const {
        if (concrete.kind != TypeKind::Struct || concrete.declaration >= source_.structs.size() ||
            contract.kind != TypeKind::Contract ||
            contract.declaration >= source_.contracts.size() ||
            method >= source_.contracts[contract.declaration].methods.size()) {
            return std::nullopt;
        }
        const auto &required = source_.contracts[contract.declaration].methods[method];
        if (const auto function = concreteMethod(concrete, required.name); function.has_value()) {
            return StaticContractTarget{*function, concrete.arguments, false, invalidType, {}};
        }

        const auto key =
            sourceTypeKey(concrete) + ':' + sourceTypeKey(contract) + ':' + std::to_string(method);
        if (!active.emplace(key).second) {
            return std::nullopt;
        }
        const auto implementation = implementedContract(concrete, contract.declaration);
        if (implementation.has_value() && !implementation->ambiguous &&
            implementation->contract == contract && implementation->delegate.has_value()) {
            const auto field = *implementation->delegate;
            const auto &declaration = source_.structs[concrete.declaration];
            if (field < declaration.fields.size()) {
                const auto delegated =
                    substitute(declaration.fields[field].type, concrete.arguments);
                if (auto target = staticContractTarget(delegated, contract, method, active);
                    target.has_value()) {
                    if (!target->contractDefault) {
                        target->delegatePath.insert(target->delegatePath.begin(), field);
                    }
                    active.erase(key);
                    return target;
                }
            }
        }
        active.erase(key);
        if (!required.defaultFunction.has_value()) {
            return std::nullopt;
        }
        std::vector<Type> typeArguments;
        typeArguments.reserve(required.originArguments.size());
        for (const auto &argument : required.originArguments) {
            typeArguments.push_back(substitute(argument, contract.arguments));
        }
        return StaticContractTarget{
            *required.defaultFunction,
            typeArguments,
            true,
            Type{TypeKind::Contract, required.originContract, typeArguments},
            {}};
    }

    Type instantiateType(const Type &source) {
        if (source.kind == TypeKind::Parameter || source.kind == TypeKind::Invalid) {
            internalError("unresolved type reached monomorphization");
        }
        if (source.kind == TypeKind::Function) {
            Type result{TypeKind::Function,
                        isCFunction(source) ? source.declaration : 0};
            result.arguments.reserve(source.arguments.size());
            for (const auto &argument : source.arguments) {
                result.arguments.push_back(instantiateType(argument));
            }
            return result;
        }
        if (preserveSourceTypes_ &&
            (source.kind == TypeKind::Struct || source.kind == TypeKind::Enum ||
             source.kind == TypeKind::Contract)) {
            Type result{source.kind, source.declaration};
            result.arguments.reserve(source.arguments.size());
            for (const auto &argument : source.arguments) {
                result.arguments.push_back(instantiateType(argument));
            }
            return result;
        }
        if (source.kind == TypeKind::Own || source.kind == TypeKind::View ||
            source.kind == TypeKind::Edit || source.kind == TypeKind::Array ||
            source.kind == TypeKind::Slice || source.kind == TypeKind::Raw ||
            source.kind == TypeKind::RawConst || source.kind == TypeKind::Task ||
            source.kind == TypeKind::Channel || source.kind == TypeKind::Sender ||
            source.kind == TypeKind::Receiver) {
            if (source.arguments.size() != 1) {
                internalError("invalid wrapper type reached monomorphization");
            }
            auto target = instantiateType(source.arguments.front());
            if (source.kind == TypeKind::View && source.declaration == 1 &&
                copyParameterType( target)) {
                return target;
            }
            return Type{source.kind, source.declaration, {std::move(target)}};
        }
        if (source.kind == TypeKind::Contract) {
            const auto key = sourceTypeKey(source);
            if (const auto found = contracts_.find(key); found != contracts_.end()) {
                return Type{TypeKind::Contract, found->second, {}};
            }
            const auto id = result_.contracts.size();
            contracts_.emplace(key, id);
            result_.contracts.emplace_back();
            const auto &declaration = source_.contracts[source.declaration];
            FirContract instance;
            instance.name = declaration.name;
            instance.exported = declaration.exported;
            for (const auto &method : declaration.methods) {
                FirContractMethod target;
                target.receiver = method.receiver;
                target.name = method.name;
                target.returnType =
                    instantiateType(substitute(method.returnType, source.arguments));
                target.parameterNames = method.parameterNames;
                target.readParameters = method.readParameters;
                target.exported = method.exported;
                target.originContract = method.originContract;
                target.originArguments = method.originArguments;
                target.defaultFunction = method.defaultFunction;
                for (std::size_t index = 0; index < method.parameters.size(); ++index) {
                    auto parameter =
                        instantiateType(substitute(method.parameters[index], source.arguments));
                    if (index < method.readParameters.size() && method.readParameters[index] &&
                        parameter.kind == TypeKind::View && parameter.arguments.size() == 1 &&
                        copyParameterType( parameter.arguments.front())) {
                        parameter = parameter.arguments.front();
                    }
                    target.parameters.push_back(parameter);
                }
                instance.methods.push_back(std::move(target));
            }
            for (const auto &parent : declaration.parents) {
                instance.parents.push_back(instantiateType(substitute(parent, source.arguments)));
            }
            result_.contracts[id] = std::move(instance);
            return Type{TypeKind::Contract, id, {}};
        }
        if (source.kind != TypeKind::Struct && source.kind != TypeKind::Enum) {
            return source;
        }

        const auto key = sourceTypeKey(source);
        if (source.kind == TypeKind::Struct) {
            if (const auto found = structs_.find(key); found != structs_.end()) {
                return Type{TypeKind::Struct, found->second, {}};
            }
            const auto id = result_.structs.size();
            structs_.emplace(key, id);
            result_.structs.emplace_back();
            const auto &declaration = source_.structs[source.declaration];
            FirStruct instance;
            instance.name = declaration.name;
            instance.exported = declaration.exported;
            instance.implementationDelegates = declaration.implementationDelegates;
            for (const auto &implementation : declaration.implementations) {
                instance.implementations.push_back(
                    instantiateType(substitute(implementation, source.arguments)));
            }
            for (const auto &field : declaration.fields) {
                instance.fields.push_back({field.name,
                                           instantiateType(
                                               substitute(field.type, source.arguments)),
                                           field.exported, {}, false, field.alignment,
                                           field.bits});
            }
            instance.cLayout = declaration.cLayout;
            instance.cUnion = declaration.cUnion;
            instance.packed = declaration.packed;
            instance.alignment = declaration.alignment;
            if (declaration.flexible.has_value()) {
                instance.flexible = FirFlexibleMember{
                    declaration.flexible->name,
                    instantiateType(substitute(declaration.flexible->element, source.arguments))};
            }
            if (declaration.dropFunction.has_value()) {
                instance.dropFunction =
                    instantiateFunction(*declaration.dropFunction, source.arguments);
            }
            result_.structs[id] = std::move(instance);
            return Type{TypeKind::Struct, id, {}};
        }

        if (const auto found = enums_.find(key); found != enums_.end()) {
            return Type{TypeKind::Enum, found->second, {}};
        }
        const auto id = result_.enums.size();
        enums_.emplace(key, id);
        result_.enums.emplace_back();
        const auto &declaration = source_.enums[source.declaration];
        FirEnum instance;
        instance.name = declaration.name;
        instance.exported = declaration.exported;
        instance.builtin = declaration.builtin;
        for (const auto &variant : declaration.variants) {
            std::optional<Type> payload;
            if (variant.payload.has_value()) {
                const auto substituted = substitute(*variant.payload, source.arguments);
                if (!(declaration.builtin && substituted == voidType)) {
                    payload = instantiateType(substituted);
                }
            }
            instance.variants.push_back(
                {variant.name, std::move(payload), variant.exported, {}});
        }
        result_.enums[id] = std::move(instance);
        return Type{TypeKind::Enum, id, {}};
    }

    struct DefaultReceiverSpecialization {
        Type concrete{invalidType};
        Type contract{invalidType};
    };

    std::optional<FirLocalId> expressionRootLocal(const FirFunction &function,
                                                  FirExpressionId id) const {
        if (id >= function.expressions.size()) {
            return std::nullopt;
        }
        const auto &expression = function.expressions[id].value;
        if (const auto *local = std::get_if<FirLocalExpression>(&expression)) {
            return local->local;
        }
        if (const auto *read = std::get_if<FirReadExpression>(&expression)) {
            return read->local;
        }
        if (const auto *ownership = std::get_if<FirOwnershipExpression>(&expression)) {
            return expressionRootLocal(function, ownership->operand);
        }
        return std::nullopt;
    }

    Type specializeDefaultReceiverType(Type type,
                                       const DefaultReceiverSpecialization &receiver) const {
        if (type == receiver.contract) {
            return receiver.concrete;
        }
        for (auto &argument : type.arguments) {
            argument = specializeDefaultReceiverType(argument, receiver);
        }
        return type;
    }

    void rewriteStaticContractCall(FirFunction &function, FirCallExpression &call,
                                   const Type &concrete, const StaticContractTarget &target,
                                   SourceSpan span) {
        if (call.arguments.empty()) {
            internalError("constrained call has no receiver");
        }
        auto receiver = call.arguments.front();
        auto delegated = concrete;
        std::vector<FirExpression> receiverExpressions;
        for (const auto field : target.delegatePath) {
            if (delegated.kind != TypeKind::Struct ||
                delegated.declaration >= source_.structs.size() ||
                field >= source_.structs[delegated.declaration].fields.size()) {
                internalError("constrained call has an invalid delegate path");
            }
            const auto fieldType = substitute(
                source_.structs[delegated.declaration].fields[field].type, delegated.arguments);
            const auto base = receiver;
            receiver = function.expressions.size() + receiverExpressions.size();
            receiverExpressions.push_back(
                {FirFieldExpression{base, field}, instantiateType(fieldType), span});
            delegated = fieldType;
        }
        if (!target.delegatePath.empty()) {
            const auto &method = source_.functions[target.function];
            if (method.parameters.empty() || method.parameters.front() >= method.locals.size()) {
                internalError("delegated constrained method has no receiver");
            }
            const auto receiverType =
                substitute(method.locals[method.parameters.front()].type, target.typeArguments);
            if ((receiverType.kind == TypeKind::View || receiverType.kind == TypeKind::Edit) &&
                receiverType.arguments.size() == 1) {
                const auto operation = receiverType.kind == TypeKind::Edit
                                           ? FirOwnershipOperator::Edit
                                           : FirOwnershipOperator::View;
                const auto base = receiver;
                receiver = function.expressions.size() + receiverExpressions.size();
                receiverExpressions.push_back(
                    {FirOwnershipExpression{operation, base}, instantiateType(receiverType), span});
            }
        }
        call.arguments.front() = receiver;
        call.function = target.contractDefault
                            ? instantiateFunction(
                                  target.function, target.typeArguments,
                                  DefaultReceiverSpecialization{concrete, target.defaultContract})
                            : instantiateFunction(target.function, target.typeArguments);
        call.kind = FirCallKind::Function;
        call.typeArguments.clear();
        call.constrainedType = invalidType;
        function.expressions.insert(function.expressions.end(),
                                    std::make_move_iterator(receiverExpressions.begin()),
                                    std::make_move_iterator(receiverExpressions.end()));
    }

    FirFunctionId instantiateFunction(FirFunctionId sourceId,
                                      const std::vector<Type> &arguments) {
        return instantiateFunction(sourceId, arguments, std::nullopt);
    }

    FirFunctionId
    instantiateFunction(FirFunctionId sourceId,
        const std::vector<Type> &arguments,
                        std::optional<DefaultReceiverSpecialization> defaultReceiver) { auto key = sourceFunctionKey(sourceId, arguments);
        if (defaultReceiver.has_value()) {
            key += "#default:" + sourceTypeKey(defaultReceiver->concrete) + ':' +
                   sourceTypeKey(defaultReceiver->contract);
        }
        if (const auto found = functions_.find(key); found != functions_.end()) {
            return found->second;
        }
        if (functions_.size() >= 65536) {
            internalError("monomorphization function limit exceeded");
        }

        const auto id = result_.functions.size();
        functions_.emplace(key, id);
        result_.functions.emplace_back();
        auto function = source_.functions[sourceId];
        function.generic = function.generic || defaultReceiver.has_value();
        function.typeParameterCount = 0;
        function.typeParameterConstraints.clear();
        function.returnType = instantiateType(substitute(function.returnType, arguments));
        const auto defaultReceiverLocal =
            defaultReceiver.has_value() && !function.parameters.empty()
                ? std::optional<FirLocalId>{function.parameters.front()}
                : std::nullopt;
        for (std::size_t localIndex = 0; localIndex < function.locals.size(); ++localIndex) {
            auto type = substitute(function.locals[localIndex].type, arguments);
            if (defaultReceiver.has_value() && defaultReceiverLocal == localIndex) {
                type = specializeDefaultReceiverType(type, *defaultReceiver);
            }
            function.locals[localIndex].type = instantiateType(type);
        }
        std::vector<bool> unwrappedReads(function.locals.size());
        for (std::size_t index = 0;
             index < function.parameters.size() && index < function.readParameters.size();
            ++index) {
            const auto local = function.parameters[index];
            if (!function.readParameters[index] || function.cSymbol.has_value() ||
                local >= function.locals.size()) {
                continue;
            }
            auto &type = function.locals[local].type;
            if (type.kind == TypeKind::View && type.arguments.size() == 1 &&
                copyParameterType(type.arguments.front())) {
                type = type.arguments.front();
                unwrappedReads[local] = true;
            }
        }
        std::vector<bool> contractOperands(function.expressions.size());
        for (const auto &expression : function.expressions) {
            if (const auto *contract = std::get_if<FirContractExpression>(&expression.value);
                contract != nullptr && contract->value < contractOperands.size()) {
                contractOperands[contract->value] = true;
            }
        }
        const auto sourceExpressionCount = function.expressions.size();
        for (std::size_t expressionIndex = 0; expressionIndex < sourceExpressionCount;
             ++expressionIndex) {
            auto &expression = function.expressions[expressionIndex];
            const auto sourceType = expression.type;
            auto substitutedType = substitute(sourceType, arguments);
            if (defaultReceiver.has_value() && defaultReceiverLocal.has_value() &&
                expressionRootLocal(function, expressionIndex) == defaultReceiverLocal) {
                substitutedType = specializeDefaultReceiverType(substitutedType, *defaultReceiver);
            }
            if (const auto *ownership = std::get_if<FirOwnershipExpression>(&expression.value);
                ownership != nullptr && ownership->implicitRead &&
                !contractOperands[expressionIndex] && substitutedType.kind == TypeKind::View &&
                substitutedType.declaration != cAbiBorrowQualifier &&
                substitutedType.arguments.size() == 1 &&
                copyParameterType(instantiateType(substitutedType.arguments.front()))) {
                expression.type = instantiateType(substitutedType.arguments.front());
                if (ownership->operand < function.expressions.size()) {
                    auto &operand = function.expressions[ownership->operand].value;
                    if (const auto *read = std::get_if<FirReadExpression>(&operand);
                        read != nullptr &&
                        function.locals[read->local].type.kind != TypeKind::View &&
                        function.locals[read->local].type.kind != TypeKind::Edit) {
                        operand = FirLocalExpression{read->local};
                    }
                }
            } else {
                expression.type = instantiateType(substitutedType);
            }
            if (const auto *local = std::get_if<FirLocalExpression>(&expression.value);
                local != nullptr && local->local < unwrappedReads.size() &&
                unwrappedReads[local->local]) {
                expression.type = function.locals[local->local].type;
            } else if (auto *channel = std::get_if<FirChannelExpression>(&expression.value)) {
                channel->payload = instantiateType(substitute(channel->payload, arguments));
            } else if (const auto *read = std::get_if<FirReadExpression>(&expression.value);
                       read != nullptr && read->local < unwrappedReads.size() &&
                       unwrappedReads[read->local]) {
                expression.type = function.locals[read->local].type;
                expression.value = FirLocalExpression{read->local};
            } else if (auto *functionValue =
                           std::get_if<FirFunctionValueExpression>(&expression.value)) {
                std::vector<Type> valueArguments;
                valueArguments.reserve(functionValue->typeArguments.size());
                for (const auto &argument : functionValue->typeArguments) {
                    valueArguments.push_back(substitute(argument, arguments));
                }
                functionValue->function =
                    instantiateFunction(functionValue->function, valueArguments);
                functionValue->typeArguments.clear();
            } else if (auto *closure = std::get_if<FirClosureExpression>(&expression.value)) {
                closure->function = instantiateFunction(closure->function, arguments);
            } else if (auto *functionCall = std::get_if<FirCallExpression>(&expression.value);
                       functionCall != nullptr && functionCall->kind == FirCallKind::Function) {
                std::vector<Type> callArguments;
                callArguments.reserve(functionCall->typeArguments.size());
                for (const auto &argument : functionCall->typeArguments) {
                    callArguments.push_back(substitute(argument, arguments));
                }
                functionCall->function = instantiateFunction(functionCall->function, callArguments);
                functionCall->typeArguments.clear();
            } else if (auto *blocking = std::get_if<FirBlockingCallExpression>(&expression.value)) {
                blocking->function = instantiateFunction(blocking->function, {});
            } else if (auto *callback = std::get_if<FirCallbackCallExpression>(&expression.value)) {
                callback->function = instantiateFunction(callback->function, {});
            } else if (auto *constrainedCall = std::get_if<FirCallExpression>(&expression.value);
                       constrainedCall != nullptr &&
                       constrainedCall->kind == FirCallKind::Constrained) {
                const auto concrete = substitute(constrainedCall->constrainedType, arguments);
                std::vector<Type> contractArguments;
                contractArguments.reserve(constrainedCall->typeArguments.size());
                for (const auto &argument : constrainedCall->typeArguments) {
                    contractArguments.push_back(substitute(argument, arguments));
                }
                const Type contract{TypeKind::Contract, constrainedCall->contract,
                                    std::move(contractArguments)};
                std::unordered_set<std::string> active;
                const auto target =
                    staticContractTarget(concrete, contract, constrainedCall->method, active);
                if (!target.has_value()) {
                    internalError("constrained call has no static target");
                }
                rewriteStaticContractCall(function, *constrainedCall, concrete, *target,
                                          expression.span);
            } else if (auto *contractCall = std::get_if<FirCallExpression>(&expression.value);
                       contractCall != nullptr && contractCall->kind == FirCallKind::Contract) {
                std::vector<Type> contractArguments;
                contractArguments.reserve(contractCall->typeArguments.size());
                for (const auto &argument : contractCall->typeArguments) {
                    contractArguments.push_back(substitute(argument, arguments));
                }
                const Type sourceContract{TypeKind::Contract, contractCall->contract,
                                          contractArguments};
                const auto receiverRoot =
                    contractCall->arguments.empty()
                        ? std::optional<FirLocalId>{}
                        : expressionRootLocal(function, contractCall->arguments.front());
                if (defaultReceiver.has_value() && defaultReceiverLocal.has_value() &&
                    receiverRoot == defaultReceiverLocal) {
                    std::unordered_set<std::string> active;
                    const auto target = staticContractTarget(
                        defaultReceiver->concrete, sourceContract, contractCall->method, active);
                    if (!target.has_value()) {
                        internalError("default method call has no static target");
                    }
                    rewriteStaticContractCall(function, *contractCall, defaultReceiver->concrete,
                                              *target, expression.span);
                } else {
                    const auto contractType = instantiateType(sourceContract);
                    contractCall->contract = contractType.declaration;
                    contractCall->typeArguments.clear();
                }
            } else if (auto *contractValue =
                           std::get_if<FirContractExpression>(&expression.value)) {
                const auto concrete = substitute(contractValue->concreteType, arguments);
                const auto contractType = substitute(contractValue->contractType, arguments);
                contractValue->concreteType = instantiateType(concrete);
                contractValue->contractType = instantiateType(contractType);
                for (auto &method : contractValue->methods) {
                    std::vector<Type> methodArguments;
                    methodArguments.reserve(method.typeArguments.size());
                    for (const auto &argument : method.typeArguments) {
                        methodArguments.push_back(substitute(argument, arguments));
                    }
                    method.function = instantiateFunction(method.function, methodArguments);
                    method.typeArguments.clear();
                    if (method.contractDefault) {
                        method.defaultContract = instantiateType(
                            substitute(method.defaultContract, arguments));
                    }
                }
            } else if (auto *builtinCall =
                           std::get_if<FirCallExpression>(&expression.value)) {
                for (auto &argument : builtinCall->typeArguments) {
                    argument = instantiateType(substitute(argument, arguments));
                }
            } else if (auto *literal = std::get_if<FirStructExpression>(&expression.value)) {
                literal->type = instantiateType(substitute(literal->type, arguments));
            } else if (auto *constructor = std::get_if<FirEnumExpression>(&expression.value)) {
                constructor->type = instantiateType(substitute(constructor->type, arguments));
            } else if (auto *match = std::get_if<FirMatchExpression>(&expression.value)) {
                match->type = instantiateType(substitute(match->type, arguments));
            }
        }
        for (auto &statement : function.statements) {
            if (auto *destructure =
                    std::get_if<FirStructDestructureStatement>(&statement.value)) {
                destructure->type =
                    instantiateType(substitute(destructure->type, arguments));
            }
        }
        if (function.workflow.has_value()) {
            auto &workflow = *function.workflow;
            workflow.inputType = instantiateType(substitute(workflow.inputType, arguments));
            workflow.successType =
                instantiateType(substitute(workflow.successType, arguments));
            workflow.errorType = instantiateType(substitute(workflow.errorType, arguments));
            workflow.failureType =
                instantiateType(substitute(workflow.failureType, arguments));
            if (workflow.kind == FirWorkflowKind::Saga) {
                workflow.failureDetailsType =
                    instantiateType(substitute(workflow.failureDetailsType, arguments));
            }
            for (auto &step : workflow.steps) {
                std::vector<Type> stepArguments;
                stepArguments.reserve(step.typeArguments.size());
                for (const auto &argument : step.typeArguments) {
                    stepArguments.push_back(substitute(argument, arguments));
                }
                step.function = instantiateFunction(step.function, stepArguments);
                step.typeArguments.clear();
                if (step.compensation.has_value()) {
                    std::vector<Type> compensationArguments;
                    compensationArguments.reserve(step.compensationTypeArguments.size());
                    for (const auto &argument : step.compensationTypeArguments) {
                        compensationArguments.push_back(substitute(argument, arguments));
                    }
                    step.compensation =
                        instantiateFunction(*step.compensation, compensationArguments);
                    step.compensationTypeArguments.clear();
                }
            }
        }
        result_.functions[id] = std::move(function);
        return id;
    }

    const FirProgram &source_;
    FirProgram result_;
    std::unordered_map<std::string, FirStructId> structs_;
    std::unordered_map<std::string, FirEnumId> enums_;
    std::unordered_map<std::string, FirContractId> contracts_;
    std::unordered_map<std::string, FirFunctionId> functions_;
    bool preserveSourceTypes_{};
};

enum class ControlFlow {
    Continues,
    Returns,
    Diverges,
    LoopJump,
};

ControlFlow blockFlow(const FirProgram &program, const FirFunction &function, FirBlockId id);

bool expressionDiverges(const FirProgram &program, const FirFunction &function,
                        FirExpressionId id) {
    const auto &expression = function.expressions[id];
    if (const auto *array = std::get_if<FirArrayExpression>(&expression.value)) {
        return std::any_of(array->elements.begin(), array->elements.end(), [&](const auto element) {
            return expressionDiverges(program, function, element);
        });
    }
    if (std::holds_alternative<FirMoveExpression>(expression.value) ||
        std::holds_alternative<FirReadExpression>(expression.value)) {
        return false;
    }
    if (std::holds_alternative<FirFunctionValueExpression>(expression.value) ||
        std::holds_alternative<FirClosureExpression>(expression.value)) {
        return false;
    }
    if (const auto *unary = std::get_if<FirUnaryExpression>(&expression.value)) {
        return expressionDiverges(program, function, unary->operand);
    }
    if (const auto *ownership = std::get_if<FirOwnershipExpression>(&expression.value)) {
        return expressionDiverges(program, function, ownership->operand);
    }
    if (const auto *spawn = std::get_if<FirSpawnExpression>(&expression.value)) {
        const auto *call = std::get_if<FirCallExpression>(
            &function.expressions[spawn->call].value);
        if (call == nullptr) {
            return false;
        }
        return std::any_of(call->arguments.begin(), call->arguments.end(),
                           [&](const auto argument) {
                               return expressionDiverges(program, function, argument);
                           });
    }
    if (const auto *wait = std::get_if<FirTaskWaitExpression>(&expression.value)) {
        return expressionDiverges(program, function, wait->task);
    }
    if (const auto *blocking = std::get_if<FirBlockingCallExpression>(&expression.value)) {
        return std::any_of(blocking->arguments.begin(), blocking->arguments.end(),
                           [&](const auto argument) {
                               return expressionDiverges(program, function, argument);
                           });
    }
    if (const auto *callback = std::get_if<FirCallbackCallExpression>(&expression.value)) {
        return std::any_of(callback->arguments.begin(), callback->arguments.end(),
                           [&](const auto argument) {
                               return expressionDiverges(program, function, argument);
                           });
    }
    if (const auto *channel = std::get_if<FirChannelExpression>(&expression.value)) {
        return expressionDiverges(program, function, channel->capacity);
    }
    if (const auto *clone =
            std::get_if<FirChannelSenderCloneExpression>(&expression.value)) {
        return expressionDiverges(program, function, clone->sender);
    }
    if (const auto *send = std::get_if<FirChannelSendExpression>(&expression.value)) {
        return send->value.has_value() &&
               expressionDiverges(program, function, *send->value);
    }
    if (std::holds_alternative<FirChannelReceiveExpression>(expression.value)) {
        return false;
    }
    if (const auto *index = std::get_if<FirIndexExpression>(&expression.value)) {
        return expressionDiverges(program, function, index->base) ||
               expressionDiverges(program, function, index->index);
    }
    if (const auto *pointer = std::get_if<FirRawPointerExpression>(&expression.value)) {
        return expressionDiverges(program, function, pointer->base);
    }
    if (const auto *replace = std::get_if<FirReplaceExpression>(&expression.value)) {
        return expressionDiverges(program, function, replace->value) ||
               expressionDiverges(program, function, replace->target);
    }
    if (const auto *binary = std::get_if<FirBinaryExpression>(&expression.value)) {
        if (expressionDiverges(program, function, binary->left)) {
            return true;
        }
        return binary->operation != FirBinaryOperator::And &&
               binary->operation != FirBinaryOperator::Or &&
               expressionDiverges(program, function, binary->right);
    }
    if (const auto *call = std::get_if<FirCallExpression>(&expression.value)) {
        for (const auto argument : call->arguments) {
            if (expressionDiverges(program, function, argument)) {
                return true;
            }
        }
        return call->kind == FirCallKind::Panic ||
               (call->kind == FirCallKind::Function &&
                program.functions[call->function].diverges);
    }
    if (const auto *contract = std::get_if<FirContractExpression>(&expression.value)) {
        return expressionDiverges(program, function, contract->value);
    }
    if (const auto *literal = std::get_if<FirStructExpression>(&expression.value)) {
        return std::any_of(literal->fields.begin(), literal->fields.end(),
                           [&](const FirStructFieldValue &field) {
                               return expressionDiverges(program, function, field.value);
                           });
    }
    if (const auto *field = std::get_if<FirFieldExpression>(&expression.value)) {
        return expressionDiverges(program, function, field->base);
    }
    if (const auto *constructor = std::get_if<FirEnumExpression>(&expression.value)) {
        return constructor->payload.has_value() &&
               expressionDiverges(program, function, *constructor->payload);
    }
    if (const auto *match = std::get_if<FirMatchExpression>(&expression.value)) {
        if (expressionDiverges(program, function, match->value)) {
            return true;
        }
        if (std::any_of(match->arms.begin(), match->arms.end(),
                        [&](const FirMatchArm &arm) {
                            return arm.pattern.has_value() &&
                                   expressionDiverges(program, function, *arm.pattern);
                        })) {
            return true;
        }
        return !match->arms.empty() &&
               std::all_of(match->arms.begin(), match->arms.end(),
                           [&](const FirMatchArm &arm) {
                               const auto flow = blockFlow(program, function, arm.block);
                               return flow == ControlFlow::Diverges ||
                                      (flow == ControlFlow::Continues &&
                                       arm.expression.has_value() &&
                                       expressionDiverges(program, function,
                                                          *arm.expression));
                           });
    }
    if (const auto *conditional =
            std::get_if<FirConditionalExpression>(&expression.value)) {
        if (expressionDiverges(program, function, conditional->condition)) {
            return true;
        }
        const auto thenFlow = blockFlow(program, function, conditional->thenBlock);
        const auto thenDiverges =
            thenFlow == ControlFlow::Diverges ||
            (thenFlow == ControlFlow::Continues &&
             expressionDiverges(program, function, conditional->thenValue));
        const auto elseFlow = blockFlow(program, function, conditional->elseBlock);
        const auto elseDiverges =
            elseFlow == ControlFlow::Diverges ||
            (elseFlow == ControlFlow::Continues &&
             expressionDiverges(program, function, conditional->elseValue));
        return thenDiverges && elseDiverges;
    }
    return false;
}

ControlFlow statementFlow(const FirProgram &program, const FirFunction &function,
                          const FirStatement &statement) {
    if (const auto *variable = std::get_if<FirVariableStatement>(&statement.value)) {
        return expressionDiverges(program, function, variable->initializer)
                   ? ControlFlow::Diverges
                   : ControlFlow::Continues;
    }
    if (const auto *binding = std::get_if<FirLetElseStatement>(&statement.value)) {
        return expressionDiverges(program, function, binding->initializer)
                   ? ControlFlow::Diverges
                   : ControlFlow::Continues;
    }
    if (const auto *binding = std::get_if<FirResultElseStatement>(&statement.value)) {
        return expressionDiverges(program, function, binding->expression)
                   ? ControlFlow::Diverges
                   : ControlFlow::Continues;
    }
    if (const auto *destructure =
            std::get_if<FirStructDestructureStatement>(&statement.value)) {
        return expressionDiverges(program, function, destructure->initializer)
                   ? ControlFlow::Diverges
                   : ControlFlow::Continues;
    }
    if (const auto *assignment = std::get_if<FirAssignmentStatement>(&statement.value)) {
        return expressionDiverges(program, function, assignment->target) ||
                       expressionDiverges(program, function, assignment->value)
                   ? ControlFlow::Diverges
                   : ControlFlow::Continues;
    }
    if (const auto *expression = std::get_if<FirExpressionStatement>(&statement.value)) {
        return expressionDiverges(program, function, expression->expression)
                   ? ControlFlow::Diverges
                   : ControlFlow::Continues;
    }
    if (const auto *discarded = std::get_if<FirDiscardStatement>(&statement.value)) {
        return expressionDiverges(program, function, discarded->expression)
                   ? ControlFlow::Diverges
                   : ControlFlow::Continues;
    }
    if (const auto *returned = std::get_if<FirReturnStatement>(&statement.value)) {
        if (returned->value.has_value() &&
            expressionDiverges(program, function, *returned->value)) {
            return ControlFlow::Diverges;
        }
        return ControlFlow::Returns;
    }
    if (std::holds_alternative<FirBreakStatement>(statement.value) ||
        std::holds_alternative<FirContinueStatement>(statement.value)) {
        return ControlFlow::LoopJump;
    }
    if (const auto *branch = std::get_if<FirIfStatement>(&statement.value)) {
        if (expressionDiverges(program, function, branch->condition)) {
            return ControlFlow::Diverges;
        }
        if (!branch->elseBlock.has_value()) {
            return ControlFlow::Continues;
        }
        const auto thenFlow = blockFlow(program, function, branch->thenBlock);
        const auto elseFlow = blockFlow(program, function, *branch->elseBlock);
        if (thenFlow == ControlFlow::Continues || elseFlow == ControlFlow::Continues) {
            return ControlFlow::Continues;
        }
        if (thenFlow == ControlFlow::Diverges && elseFlow == ControlFlow::Diverges) {
            return ControlFlow::Diverges;
        }
        if (thenFlow == ControlFlow::LoopJump && elseFlow == ControlFlow::LoopJump) {
            return ControlFlow::LoopJump;
        }
        return ControlFlow::Returns;
    }

    if (const auto *selection = std::get_if<FirSelectStatement>(&statement.value)) {
        for (const auto &arm : selection->operations) {
            if (arm.value.has_value() &&
                expressionDiverges(program, function, *arm.value)) {
                return ControlFlow::Diverges;
            }
        }
        std::vector<ControlFlow> flows;
        flows.reserve(selection->operations.size() + 2);
        for (const auto &arm : selection->operations) {
            flows.push_back(blockFlow(program, function, arm.body));
        }
        if (selection->timeout.has_value()) {
            flows.push_back(blockFlow(program, function, selection->timeout->body));
        }
        flows.push_back(blockFlow(program, function, selection->errorBlock));
        if (std::any_of(flows.begin(), flows.end(), [](ControlFlow flow) {
                return flow == ControlFlow::Continues;
            })) {
            return ControlFlow::Continues;
        }
        return std::all_of(flows.begin(), flows.end(), [](ControlFlow flow) {
                   return flow == ControlFlow::Diverges;
               })
                   ? ControlFlow::Diverges
                   : ControlFlow::Returns;
    }
    if (const auto *unsafe = std::get_if<FirUnsafeStatement>(&statement.value)) {
        return blockFlow(program, function, unsafe->body);
    }

    if (const auto *loop = std::get_if<FirForStatement>(&statement.value)) {
        return expressionDiverges(program, function, loop->sequence) ||
                       (loop->next.has_value() &&
                        expressionDiverges(program, function, *loop->next))
                   ? ControlFlow::Diverges
                   : ControlFlow::Continues;
    }
    const auto &loop = std::get<FirWhileStatement>(statement.value);
    return expressionDiverges(program, function, loop.condition) ? ControlFlow::Diverges
                                                                 : ControlFlow::Continues;
}

ControlFlow blockFlow(const FirProgram &program, const FirFunction &function, FirBlockId id) {
    for (const auto statement : function.blocks[id].statements) {
        const auto flow = statementFlow(program, function, function.statements[statement]);
        if (flow != ControlFlow::Continues) {
            return flow;
        }
    }
    return ControlFlow::Continues;
}

void markDivergingFunctions(FirProgram &program) {
    bool changed;
    do {
        changed = false;
        for (auto &function : program.functions) {
            const auto hasReturningPath = std::any_of(
                function.statements.begin(), function.statements.end(),
                [&](const FirStatement &statement) {
                    const auto *returned =
                        std::get_if<FirReturnStatement>(&statement.value);
                    return returned != nullptr &&
                           (!returned->value.has_value() ||
                            !expressionDiverges(program, function,
                                                *returned->value));
                });
            if (function.hasBody && !function.stateTransition.has_value() &&
                !function.stateTimeout.has_value() && !function.workflow.has_value() &&
                !function.diverges && !hasReturningPath &&
                blockFlow(program, function, function.body) == ControlFlow::Diverges) {
                function.diverges = true;
                changed = true;
            }
        }
    } while (changed);
}

bool typeRequiresDrop(const FirProgram &program, const Type &type) {
    if (type.kind == TypeKind::String || type.kind == TypeKind::Own ||
        type.kind == TypeKind::Task || type.kind == TypeKind::Channel ||
        type.kind == TypeKind::Sender || type.kind == TypeKind::Receiver ||
        (type.kind == TypeKind::Function && !isCFunction(type)) ||
        type.kind == TypeKind::Parameter) {
        return true;
    }
    if (type.kind == TypeKind::Array && type.arguments.size() == 1) {
        return typeRequiresDrop(program, type.arguments.front());
    }
    if (type.kind == TypeKind::Struct && type.declaration < program.structs.size()) {
        if (program.structs[type.declaration].dropFunction.has_value()) {
            return true;
        }
        return std::any_of(program.structs[type.declaration].fields.begin(),
                           program.structs[type.declaration].fields.end(),
                           [&](const FirStructField &field) {
                               return typeRequiresDrop(program, field.type);
                           });
    }
    if (type.kind == TypeKind::Enum && type.declaration < program.enums.size()) {
        return std::any_of(program.enums[type.declaration].variants.begin(),
                           program.enums[type.declaration].variants.end(),
                           [&](const FirEnumVariant &variant) {
                               return variant.payload.has_value() &&
                                      typeRequiresDrop(program, *variant.payload);
                           });
    }
    return false;
}

std::string dropName(const Type &type) {
    if (type.kind == TypeKind::Function && !isCFunction(type)) {
        return "fdn_drop_" + cTypeTag(type);
    }
    if (type.kind == TypeKind::Array) {
        return "fdn_drop_" + cTypeTag(type);
    }
    if (type.kind == TypeKind::Struct) {
        return "fdn_drop_struct_" + std::to_string(type.declaration);
    }
    return "fdn_drop_enum_" + std::to_string(type.declaration);
}

std::string moveName(const Type &type) {
    if (type.kind == TypeKind::Function && !isCFunction(type)) {
        return "fdn_move_" + cTypeTag(type);
    }
    if (type.kind == TypeKind::Array) {
        return "fdn_move_" + cTypeTag(type);
    }
    if (type.kind == TypeKind::Struct) {
        return "fdn_move_struct_" + std::to_string(type.declaration);
    }
    return "fdn_move_enum_" + std::to_string(type.declaration);
}

void emitDropValue(std::ostringstream &out, const FirProgram &program, const Type &type,
                   const std::string &value, unsigned int depth) {
    if (!typeRequiresDrop(program, type)) {
        return;
    }
    if (type.kind == TypeKind::Own) {
        out << indentation(depth) << "if (" << value << " != NULL) {\n";
        const auto &target = type.arguments.front();
        if (target.kind == TypeKind::String) {
            out << indentation(depth + 1) << "fdn_string_drop(" << value << ");\n";
        } else if (target.kind == TypeKind::Contract) {
            out << indentation(depth + 1) << value
                << "->fdn_vtable->fdn_drop(" << value << "->fdn_data);\n";
        } else if (target.kind == TypeKind::Array || target.kind == TypeKind::Struct ||
                   target.kind == TypeKind::Enum) {
            if (typeRequiresDrop(program, target)) {
                out << indentation(depth + 1) << dropName(target) << '(' << value << ");\n";
            }
        }
        out << indentation(depth + 1) << "fdn_dealloc(" << value << ");\n";
        out << indentation(depth + 1) << value << " = NULL;\n";
        out << indentation(depth) << "}\n";
        return;
    }
    if (type.kind == TypeKind::String) {
        out << indentation(depth) << "fdn_string_drop(&" << value << ");\n";
        return;
    }
    if (type.kind == TypeKind::Task) {
        out << indentation(depth) << "fdn_task_drop(&" << value << ");\n";
        return;
    }
    if (type.kind == TypeKind::Channel) {
        out << indentation(depth) << "fdn_channel_drop_receiver(&" << value
            << ".fdn_field_1);\n";
        out << indentation(depth) << "fdn_channel_drop_sender(&" << value
            << ".fdn_field_0);\n";
        return;
    }
    if (type.kind == TypeKind::Sender) {
        out << indentation(depth) << "fdn_channel_drop_sender(&" << value << ");\n";
        return;
    }
    if (type.kind == TypeKind::Receiver) {
        out << indentation(depth) << "fdn_channel_drop_receiver(&" << value << ");\n";
        return;
    }
    if (type.kind == TypeKind::Function && !isCFunction(type)) {
        out << indentation(depth) << "if (" << value << ".fdn_drop != NULL) {\n";
        out << indentation(depth + 1) << value << ".fdn_drop(" << value
            << ".fdn_env);\n";
        out << indentation(depth) << "}\n";
        out << indentation(depth) << value << ".fdn_env = NULL;\n";
        out << indentation(depth) << value << ".fdn_call = NULL;\n";
        out << indentation(depth) << value << ".fdn_drop = NULL;\n";
        return;
    }
    if (type.kind == TypeKind::Array || type.kind == TypeKind::Struct ||
        type.kind == TypeKind::Enum) {
        out << indentation(depth) << dropName(type) << "(&" << value << ");\n";
    }
}

void emitMoveAssignment(std::ostringstream &out, const FirProgram &program, const Type &type,
                        const std::string &target, const std::string &source,
                        unsigned int depth) {
    if (type.kind == TypeKind::Own || type.kind == TypeKind::Task ||
        type.kind == TypeKind::Sender || type.kind == TypeKind::Receiver) {
        out << indentation(depth) << target << " = " << source << ";\n";
        out << indentation(depth) << source << " = NULL;\n";
        return;
    }
    if (type.kind == TypeKind::Channel) {
        out << indentation(depth) << target << " = " << source << ";\n";
        out << indentation(depth) << source << ".fdn_field_0 = NULL;\n";
        out << indentation(depth) << source << ".fdn_field_1 = NULL;\n";
        return;
    }
    if (type.kind == TypeKind::String) {
        out << indentation(depth) << target << " = fdn_string_move(&" << source << ");\n";
        return;
    }
    if (type.kind == TypeKind::Function && !isCFunction(type)) {
        out << indentation(depth) << target << " = " << source << ";\n";
        out << indentation(depth) << source << ".fdn_env = NULL;\n";
        out << indentation(depth) << source << ".fdn_call = NULL;\n";
        out << indentation(depth) << source << ".fdn_drop = NULL;\n";
        return;
    }
    if ((type.kind == TypeKind::Array || type.kind == TypeKind::Struct ||
         type.kind == TypeKind::Enum) &&
        typeRequiresDrop(program, type)) {
        out << indentation(depth) << target << " = " << moveName(type) << "(&" << source
            << ");\n";
        return;
    }
    out << indentation(depth) << target << " = " << source << ";\n";
}

std::size_t taskSuspensionCount(const FirFunction &function);
std::string flexibleOffset(const FirProgram &program, FirStructId id);

std::string cCallbackThunkName(const Type &type, std::size_t data, bool once = false) {
    return "fdn_callback_" + cTypeTag(type) + (once ? "_once_" : "_") + std::to_string(data);
}

void emitCCallbackThunks(std::ostringstream &out, const FirProgram &program) {
    std::unordered_set<std::string> emitted;
    for (const auto &function : program.functions) {
        for (const auto &expression : function.expressions) {
            const auto *call = std::get_if<FirCallExpression>(&expression.value);
            if (call == nullptr || call->kind != FirCallKind::CCallback) {
                continue;
            }
            const auto &native = call->typeArguments.front();
            for (const bool once : {false, true}) {
                const auto name = cCallbackThunkName(native, call->local, once);
                if (!emitted.insert(name).second) {
                    continue;
                }
                const auto result = cType(native.arguments.front());
                const auto returnsVoid = native.arguments.front() == voidType;
                const auto dataIndex = call->local + 1U;
                std::string closureParameters = "void *";
                std::string closureArguments = "fdn_box->environment";
                out << "static " << result << ' ' << name << '(';
                for (std::size_t index = 1; index < native.arguments.size(); ++index) {
                    const auto type = cType(native.arguments[index]);
                    const auto argument = "fdn_arg_" + std::to_string(index);
                    if (index != 1) {
                        out << ", ";
                    }
                    out << type << ' ' << argument;
                    if (index != dataIndex) {
                        closureParameters += ", " + type;
                        closureArguments += ", " + argument;
                    }
                }
                out << ") {\n    fdn_callback_box *fdn_box = fdn_arg_" << dataIndex
                    << ";\n    fdn_frame fdn_boundary;\n"
                       "    fdn_frame_push_native(&fdn_boundary, \"cCallback\", \"<native>\", 0, 0);\n    ";
                if (!returnsVoid) {
                    out << result << " fdn_result = ";
                }
                out << "((" << result << " (*)(" << closureParameters << "))fdn_box->invoke)("
                    << closureArguments << ");\n";
                if (once) {
                    out << "    foundation_runtime_callback_box_destroy(fdn_box);\n";
                }
                out << "    fdn_frame_pop(&fdn_boundary);\n";
                if (!returnsVoid) {
                    out << "    return fdn_result;\n";
                }
                out << "}\n\n";
            }
        }
    }
}

class FunctionEmitter {
  public:
    FunctionEmitter(std::ostringstream &out, const FirProgram &program, FirFunctionId functionId,
                    bool taskPoll = false)
        : out_(out), program_(program), function_(program.functions[functionId]),
          functionId_(functionId), taskPoll_(taskPoll) {}

    void omitFrame() { frameless_ = true; }

    void releaseCaptures(unsigned int depth) {
        if (changesCaptures(function_)) {
            out_ << indentation(depth) << "fdn_env_data->fdn_capture_guard = 0;\n";
        }
    }

    bool emitBlock(FirBlockId id, unsigned int depth) {
        for (const auto statement : function_.blocks[id].statements) {
            if (taskPoll_ && emitSuspendingStatement(function_.statements[statement], depth)) {
                continue;
            }
            if (emitStatement(function_.statements[statement], depth)) {
                return true;
            }
        }
        emitDrops(function_.blocks[id].drops, depth);
        return false;
    }

  private:
    struct EmittedCleanup {
        Type type;
        std::string value;
    };

    struct MatchCleanup {
        std::optional<FirLocalId> local;
        Type type;
        std::string value;
    };

    struct EmittedExpression {
        std::string value;
        bool diverges{};
        std::vector<EmittedCleanup> cleanups;

        EmittedExpression(std::string value, bool diverges,
                          std::vector<EmittedCleanup> cleanups = {})
            : value(std::move(value)), diverges(diverges), cleanups(std::move(cleanups)) {}
    };

    EmittedExpression emitExpression(FirExpressionId id, unsigned int depth) {
        const auto &expression = function_.expressions[id];
        if (const auto *integer = std::get_if<FirIntegerExpression>(&expression.value)) {
            return {integerConstant(*integer, expression.type), false};
        }
        if (const auto *floating =
                std::get_if<FirFloatingExpression>(&expression.value)) {
            return {expression.type == f32Type ? floating->text + 'f' : floating->text,
                    false};
        }
        if (const auto *boolean = std::get_if<FirBooleanExpression>(&expression.value)) {
            return {boolean->value ? "true" : "false", false};
        }
        if (const auto *string = std::get_if<FirStringExpression>(&expression.value)) {
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << "fdn_string " << temporary << " = fdn_string_static("
                 << cString(string->value) << ", " << string->value.size() << ");\n";
            return {temporary, false};
        }
        if (const auto *array = std::get_if<FirArrayExpression>(&expression.value)) {
            return emitArray(*array, expression.type, depth);
        }
        if (const auto *local = std::get_if<FirLocalExpression>(&expression.value)) {
            return {localValue(local->local), false};
        }
        if (const auto *read = std::get_if<FirReadExpression>(&expression.value)) {
            const auto &localType = function_.locals[read->local].type;
            if (localType.kind == TypeKind::View && localType.arguments.size() == 1 &&
                (localType.arguments.front().kind == TypeKind::Slice ||
                 localType.arguments.front().kind == TypeKind::Contract)) {
                return {localValue(read->local), false};
            }
            return {"(*" + localValue(read->local) + ')', false};
        }
        if (const auto *moved = std::get_if<FirMoveExpression>(&expression.value)) {
            return emitMove(moved->local, depth);
        }
        if (const auto *function =
                std::get_if<FirFunctionValueExpression>(&expression.value)) {
            return emitFunctionValue(*function, expression.type, depth);
        }
        if (const auto *closure = std::get_if<FirClosureExpression>(&expression.value)) {
            return emitClosure(*closure, expression.type, depth);
        }
        if (const auto *unary = std::get_if<FirUnaryExpression>(&expression.value)) {
            const auto operand = emitExpression(unary->operand, depth);
            if (operand.diverges) {
                return operand;
            }
            if (unary->operation == FirUnaryOperator::Dereference) {
                return {"(*(" + operand.value + "))", false};
            }
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << cType(expression.type) << ' ' << temporary << " = ";
            if (unary->operation == FirUnaryOperator::Negate) {
                if (isFloating(expression.type)) {
                    out_ << '-' << operand.value << ";\n";
                } else {
                    out_ << "fdn_" << cTypeTag(expression.type) << "_negate_at("
                         << operand.value << locationArguments(expression.span) << ");\n";
                }
            } else if (unary->operation == FirUnaryOperator::Not) {
                out_ << '!' << operand.value << ";\n";
            } else if (unary->operation == FirUnaryOperator::BitwiseNot) {
                out_ << '~' << operand.value << ";\n";
            } else if (unary->operation == FirUnaryOperator::Empty) {
                auto type = function_.expressions[unary->operand].type;
                auto member = std::string{"."};
                if ((type.kind == TypeKind::View || type.kind == TypeKind::Edit) &&
                    type.arguments.size() == 1) {
                    if (type.arguments.front().kind != TypeKind::Slice) {
                        member = "->";
                    }
                    type = type.arguments.front();
                }
                if (type.kind == TypeKind::Array) {
                    out_ << type.declaration << " == 0;\n";
                } else if (type.kind == TypeKind::Slice) {
                    out_ << operand.value << member << "fdn_length == 0;\n";
                } else if (type.kind == TypeKind::String) {
                    out_ << operand.value << member << "length == 0;\n";
                } else {
                    internalError("empty test has an unsupported argument");
                }
                dropInspectedTemporary(unary->operand, operand, depth);
            }
            return {temporary, false};
        }
        if (const auto *ownership = std::get_if<FirOwnershipExpression>(&expression.value)) {
            return emitOwnership(*ownership, expression.type, expression.span, depth);
        }
        if (const auto *binary = std::get_if<FirBinaryExpression>(&expression.value)) {
            return emitBinary(*binary, expression.type, expression.span, depth);
        }
        if (const auto *call = std::get_if<FirCallExpression>(&expression.value)) {
            return emitCall(*call, expression.type, expression.span, depth);
        }
        if (const auto *channel = std::get_if<FirChannelExpression>(&expression.value)) {
            return emitChannel(*channel, depth);
        }
        if (const auto *clone =
                std::get_if<FirChannelSenderCloneExpression>(&expression.value)) {
            auto sender = emitExpression(clone->sender, depth);
            if (sender.diverges) {
                return sender;
            }
            const auto result = nextTemporary();
            out_ << indentation(depth) << cType(expression.type) << ' ' << result
                 << " = fdn_channel_clone_sender(" << sender.value << ");\n";
            return {result, false};
        }
        if (std::holds_alternative<FirChannelSendExpression>(expression.value) ||
            std::holds_alternative<FirChannelReceiveExpression>(expression.value)) {
            internalError("suspending channel operation reached expression emission");
        }
        if (const auto *spawn = std::get_if<FirSpawnExpression>(&expression.value)) {
            return emitSpawn(*spawn, depth);
        }
        if (const auto *wait = std::get_if<FirTaskWaitExpression>(&expression.value)) {
            return emitTaskWait(*wait, expression.type, depth);
        }
        if (std::holds_alternative<FirBlockingCallExpression>(expression.value)) {
            internalError("suspending blocking call reached expression emission");
        }
        if (std::holds_alternative<FirCallbackCallExpression>(expression.value)) {
            internalError("suspending callback call reached expression emission");
        }
        if (const auto *contract = std::get_if<FirContractExpression>(&expression.value)) {
            return emitContract(*contract, expression.type, depth);
        }
        if (const auto *literal = std::get_if<FirStructExpression>(&expression.value)) {
            return emitStruct(*literal, depth);
        }
        if (const auto *field = std::get_if<FirFieldExpression>(&expression.value)) {
            auto base = emitExpression(field->base, depth);
            if (base.diverges) {
                return base;
            }

            const auto baseType = function_.expressions[field->base].type;
            const auto pointer = baseType.kind == TypeKind::Own ||
                                 baseType.kind == TypeKind::View ||
                                 baseType.kind == TypeKind::Edit;
            const auto access =
                base.value + (pointer ? "->" : ".") + fieldName(field->field);
            if (isPlaceExpression(field->base) ||
                !typeRequiresDrop(program_, baseType)) {
                base.value = access;
                return base;
            }

            EmittedExpression result{"", false};
            if (typeRequiresDrop(program_, expression.type)) {
                result = emitMoveValue(expression.type, access, depth);
            } else {
                result.value = nextTemporary();
                out_ << indentation(depth) << cType(expression.type) << ' ' << result.value
                     << " = " << access << ";\n";
            }
            emitDropValue(out_, program_, baseType, base.value, depth);
            emitCleanups(base, depth);
            return result;
        }
        if (const auto *index = std::get_if<FirIndexExpression>(&expression.value)) {
            return emitIndex(*index, expression.span, depth);
        }
        if (const auto *pointer = std::get_if<FirRawPointerExpression>(&expression.value)) {
            auto base = emitExpression(pointer->base, depth);
            if (!base.diverges) {
                base.value += ".fdn_data";
            }
            return base;
        }
        if (const auto *replace = std::get_if<FirReplaceExpression>(&expression.value)) {
            return emitReplace(*replace, expression.type, depth);
        }
        if (const auto *constructor = std::get_if<FirEnumExpression>(&expression.value)) {
            return emitEnum(*constructor, depth);
        }
        if (const auto *conditional =
                std::get_if<FirConditionalExpression>(&expression.value)) {
            return emitConditional(*conditional, expression.type, depth);
        }
        return emitMatch(std::get<FirMatchExpression>(expression.value), expression.type,
                         expression.span, depth);
    }

    EmittedExpression emitMove(FirLocalId local, unsigned int depth) {
        const auto &type = function_.locals[local].type;
        const auto source = localValue(local);
        auto result = emitMoveValue(type, source, depth);
        if (taskPoll_ && typeRequiresDrop(program_, type)) {
            out_ << indentation(depth) << localActive(local) << " = false;\n";
        }
        return result;
    }

    EmittedExpression emitSpawn(const FirSpawnExpression &spawn, unsigned int depth) {
        const auto *call = std::get_if<FirCallExpression>(
            &function_.expressions[spawn.call].value);
        if (call == nullptr || call->kind != FirCallKind::Function ||
            call->function >= program_.functions.size() ||
            !program_.functions[call->function].task) {
            internalError("spawn did not lower to a task call");
        }
        std::vector<std::string> arguments;
        arguments.reserve(call->arguments.size());
        for (const auto argument : call->arguments) {
            auto value = emitExpression(argument, depth);
            if (value.diverges) {
                return value;
            }
            arguments.push_back(std::move(value.value));
        }
        const auto orderedArguments = orderArguments(arguments, call->argumentParameters);
        const auto frame = nextTemporary();
        const auto task = nextTemporary();
        out_ << indentation(depth) << "struct " << taskFrameName(program_, call->function)
             << " *" << frame << " = fdn_alloc(sizeof(*" << frame << "));\n";
        for (std::size_t index = 0; index < orderedArguments.size(); ++index) {
            out_ << indentation(depth) << frame << "->fdn_arg_" << index << " = "
                 << orderedArguments[index] << ";\n";
        }
        out_ << indentation(depth) << frame << "->fdn_arguments_active = true;\n";
        if (taskSuspensionCount(program_.functions[call->function]) != 0) {
            out_ << indentation(depth) << frame << "->fdn_state = 0;\n";
            for (std::size_t local = 0;
                 local < program_.functions[call->function].locals.size(); ++local) {
                if (typeRequiresDrop(program_,
                                     program_.functions[call->function].locals[local].type)) {
                    out_ << indentation(depth) << frame << "->fdn_local_" << local
                         << "_active = false;\n";
                }
            }
            for (std::size_t expression = 0;
                 expression < program_.functions[call->function].expressions.size();
                 ++expression) {
                if (std::holds_alternative<FirBlockingCallExpression>(
                        program_.functions[call->function].expressions[expression].value)) {
                    out_ << indentation(depth) << frame << "->"
                         << blockingJobName(expression) << " = NULL;\n";
                }
                if (std::holds_alternative<FirCallbackCallExpression>(
                        program_.functions[call->function].expressions[expression].value)) {
                    out_ << indentation(depth) << frame << "->"
                         << callbackOperationName(expression) << " = NULL;\n";
                }
            }
        }
        if (program_.functions[call->function].returnType != voidType) {
            out_ << indentation(depth) << frame << "->fdn_result_active = false;\n";
        }
        out_ << indentation(depth) << "fdn_task *" << task << " = fdn_task_spawn(" << frame
             << ", &" << taskPollName(program_, call->function) << ", &"
             << taskMoveResultName(program_, call->function) << ", &"
             << taskDropFrameName(program_, call->function) << ");\n";
        return {task, false};
    }

    EmittedExpression emitTaskWait(const FirTaskWaitExpression &wait, const Type &type,
                                   unsigned int depth) {
        auto task = emitExpression(wait.task, depth);
        if (task.diverges) {
            return task;
        }
        if (type == voidType) {
            out_ << indentation(depth) << "fdn_task_wait(&" << task.value << ", NULL);\n";
            return {{}, false};
        }
        const auto result = nextTemporary();
        out_ << indentation(depth) << cType(type) << ' ' << result << ";\n";
        out_ << indentation(depth) << "fdn_task_wait(&" << task.value << ", &" << result
             << ");\n";
        return {result, false};
    }

    EmittedExpression emitChannel(const FirChannelExpression &channel, unsigned int depth) {
        auto capacity = emitExpression(channel.capacity, depth);
        if (capacity.diverges) {
            return capacity;
        }
        const auto result = nextTemporary();
        out_ << indentation(depth) << "fdn_channel_pair " << result << " = {NULL, NULL};\n";
        out_ << indentation(depth) << "fdn_channel_open(";
        if (channel.payload == voidType) {
            out_ << "0";
        } else {
            out_ << "sizeof(" << cType(channel.payload) << ')';
        }
        out_ << ", (size_t)" << capacity.value << ", ";
        if (channel.payload != voidType && typeRequiresDrop(program_, channel.payload)) {
            out_ << '&' << channelDropName(channel.payload);
        } else {
            out_ << "NULL";
        }
        out_ << ", &" << result
             << ".fdn_field_0, &" << result << ".fdn_field_1);\n";
        return {result, false};
    }

    EmittedExpression emitFunctionValue(const FirFunctionValueExpression &function,
                                        const Type &type, unsigned int depth) {
        if (isCFunction(type)) {
            if (function.function >= program_.functions.size() ||
                !program_.functions[function.function].cSymbol.has_value()) {
                internalError("C function value has no C symbol");
            }
            return {*program_.functions[function.function].cSymbol, false};
        }
        const auto temporary = nextTemporary();
        out_ << indentation(depth) << cType(type) << ' ' << temporary << ";\n";
        out_ << indentation(depth) << temporary << ".fdn_env = NULL;\n";
        out_ << indentation(depth) << temporary << ".fdn_call = &"
             << functionAdapterName(program_, function.function) << ";\n";
        out_ << indentation(depth) << temporary << ".fdn_drop = NULL;\n";
        return {temporary, false};
    }

    EmittedExpression emitClosure(const FirClosureExpression &closure, const Type &type,
                                  unsigned int depth) {
        const auto temporary = nextTemporary();
        out_ << indentation(depth) << cType(type) << ' ' << temporary << ";\n";
        const auto &target = program_.functions[closure.function];
        if (closure.captures.empty()) {
            out_ << indentation(depth) << temporary << ".fdn_env = NULL;\n";
            out_ << indentation(depth) << temporary << ".fdn_drop = NULL;\n";
        } else {
            const auto environment = nextTemporary();
            out_ << indentation(depth) << "struct "
                 << closureEnvironmentName(program_, closure.function) << " *" << environment
                 << " = fdn_alloc(sizeof(*" << environment << "));\n";
            std::size_t captureLocal{};
            for (const auto &capture : closure.captures) {
                while (captureLocal < target.locals.size() &&
                       !target.locals[captureLocal].capture) {
                    ++captureLocal;
                }
                if (captureLocal >= target.locals.size()) {
                    internalError("closure capture has no environment field");
                }
                const auto field = "fdn_capture_" + std::to_string(captureLocal);
                const auto source = localValue(capture.local);
                if (capture.mode == FirCaptureMode::Own) {
                    emitMoveAssignment(out_, program_, function_.locals[capture.local].type,
                                       environment + "->" + field, source, depth);
                } else if (capture.mode == FirCaptureMode::View ||
                           capture.mode == FirCaptureMode::Edit) {
                    out_ << indentation(depth) << environment << "->" << field << " = &"
                         << source << ";\n";
                } else {
                    out_ << indentation(depth) << environment << "->" << field << " = "
                         << source << ";\n";
                }
                ++captureLocal;
            }
            if (changesCaptures(target)) {
                out_ << indentation(depth) << environment << "->fdn_capture_guard = 0;\n";
            }
            out_ << indentation(depth) << temporary << ".fdn_env = " << environment << ";\n";
            out_ << indentation(depth) << temporary << ".fdn_drop = &"
                 << closureDropName(program_, closure.function) << ";\n";
        }
        out_ << indentation(depth) << temporary << ".fdn_call = &"
             << functionName(program_, closure.function) << ";\n";
        return {temporary, false};
    }

    EmittedExpression emitMoveValue(const Type &type, const std::string &source,
                                    unsigned int depth) {
        const auto temporary = nextTemporary();
        out_ << indentation(depth) << cType(type) << ' ' << temporary << ";\n";
        emitMoveAssignment(out_, program_, type, temporary, source, depth);
        return {temporary, false};
    }

    EmittedExpression emitOwnership(const FirOwnershipExpression &ownership, const Type &type,
                                    SourceSpan span, unsigned int depth) {
        auto operand = emitExpression(ownership.operand, depth);
        if (operand.diverges) {
            return operand;
        }
        const auto operandType = function_.expressions[ownership.operand].type;
        if (ownership.operation == FirOwnershipOperator::Own) {
            const auto temporary = nextTemporary();
            emitLocation(span, depth);
            out_ << indentation(depth) << cType(type) << ' ' << temporary
                 << " = fdn_alloc(sizeof(*" << temporary << "));\n";
            out_ << indentation(depth) << '*' << temporary << " = " << operand.value << ";\n";
            return {temporary, false};
        }

        if (ownership.operation == FirOwnershipOperator::View &&
            type.kind != TypeKind::View) {
            if (!isPlaceExpression(ownership.operand) &&
                typeRequiresDrop(program_, operandType)) {
                operand.cleanups.push_back({operandType, operand.value});
            }
            return operand;
        }

        if (ownership.operation == FirOwnershipOperator::View &&
            !isPlaceExpression(ownership.operand) &&
            typeRequiresDrop(program_, operandType)) {
            operand.cleanups.push_back({operandType, operand.value});
        }
        if (type.arguments.size() == 1 && type.arguments.front().kind == TypeKind::Slice) {
            if (operandType.kind == TypeKind::Slice) {
                return operand;
            }
            if ((operandType.kind == TypeKind::View || operandType.kind == TypeKind::Edit) &&
                operandType.arguments.size() == 1 &&
                operandType.arguments.front().kind == TypeKind::Slice) {
                return operand;
            }
            auto arrayType = operandType;
            auto pointer = false;
            if (arrayType.kind == TypeKind::Own && arrayType.arguments.size() == 1) {
                const auto ownedArray = arrayType.arguments.front();
                arrayType = ownedArray;
                pointer = true;
            }
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << cType(type) << ' ' << temporary << ";\n";
            out_ << indentation(depth) << temporary << ".fdn_data = " << operand.value
                 << (pointer ? "->fdn_data;\n" : ".fdn_data;\n");
            out_ << indentation(depth) << temporary << ".fdn_length = " << arrayType.declaration
                 << ";\n";
            return {temporary, false, std::move(operand.cleanups)};
        }
        if (operandType.kind == TypeKind::Own || operandType.kind == TypeKind::View ||
            operandType.kind == TypeKind::Edit) {
            if (operandType.kind == TypeKind::Own && operandType.arguments.size() == 1 &&
                operandType.arguments.front().kind == TypeKind::Contract) {
                return {"*" + operand.value, false, std::move(operand.cleanups)};
            }
            return operand;
        }
        return {"&" + operand.value, false, std::move(operand.cleanups)};
    }

    EmittedExpression emitArray(const FirArrayExpression &array, const Type &type,
                                unsigned int depth) {
        std::vector<std::string> elements;
        elements.reserve(array.elements.size());
        for (const auto element : array.elements) {
            auto value = emitExpression(element, depth);
            if (value.diverges) {
                return value;
            }
            elements.push_back(std::move(value.value));
        }
        const auto temporary = nextTemporary();
        out_ << indentation(depth) << cType(type) << ' ' << temporary << " = {0};\n";
        for (std::size_t index = 0; index < elements.size(); ++index) {
            out_ << indentation(depth) << temporary << ".fdn_data[" << index
                 << "] = " << elements[index] << ";\n";
        }
        return {temporary, false};
    }

    EmittedExpression emitIndex(const FirIndexExpression &index, SourceSpan span,
                                unsigned int depth) {
        const auto base = emitExpression(index.base, depth);
        if (base.diverges) {
            return base;
        }
        const auto value = emitExpression(index.index, depth);
        if (value.diverges) {
            return value;
        }
        const auto &sourceType = function_.expressions[index.base].type;
        auto sequence = sourceType;
        auto access = base.value;
        if (sequence.kind == TypeKind::Own && sequence.arguments.size() == 1) {
            const auto ownedSequence = sequence.arguments.front();
            sequence = ownedSequence;
            access += "->fdn_data";
        } else if ((sequence.kind == TypeKind::View || sequence.kind == TypeKind::Edit) &&
                   sequence.arguments.size() == 1) {
            const auto borrowedSequence = sequence.arguments.front();
            sequence = borrowedSequence;
            access += ".fdn_data";
        } else {
            access += ".fdn_data";
        }
        const auto length = sequence.kind == TypeKind::Array ? std::to_string(sequence.declaration)
                                                             : base.value + ".fdn_length";
        const auto checked = nextTemporary();
        out_ << indentation(depth) << "size_t " << checked << " = fdn_bounds_check_at("
             << value.value << ", " << length << locationArguments(span) << ");\n";
        return {access + '[' + checked + ']', false};
    }

    EmittedExpression emitReplace(const FirReplaceExpression &replace, const Type &type,
                                  unsigned int depth) {
        const auto value = emitExpression(replace.value, depth);
        if (value.diverges) {
            return value;
        }
        const auto target = emitExpression(replace.target, depth);
        if (target.diverges) {
            return target;
        }
        const auto previous = nextTemporary();
        out_ << indentation(depth) << cType(type) << ' ' << previous << ";\n";
        emitMoveAssignment(out_, program_, type, previous, target.value, depth);
        emitMoveAssignment(out_, program_, type, target.value, value.value, depth);
        return {previous, false};
    }

    std::string emitArithmetic(FirBinaryOperator operation, const Type &type, std::string_view left,
                               std::string_view right, SourceSpan span, unsigned int depth) {
        if (operation == FirBinaryOperator::Add && type == stringType) {
            emitLocation(span, depth);
        }
        const auto checked = locationArguments(span);
        const auto temporary = nextTemporary();
        out_ << indentation(depth) << cType(type) << ' ' << temporary << " = ";
        switch (operation) {
        case FirBinaryOperator::Add:
            if (type == stringType) {
                out_ << "fdn_string_concat(" << left << ", " << right << ')';
            } else if (type.kind == TypeKind::Raw || type.kind == TypeKind::RawConst ||
                       isFloating(type)) {
                out_ << left << " + " << right;
            } else {
                out_ << "fdn_" << cTypeTag(type) << "_add_at(" << left << ", " << right << checked << ')';
            }
            break;
        case FirBinaryOperator::Subtract:
            if (type.kind == TypeKind::Raw || type.kind == TypeKind::RawConst || isFloating(type)) {
                out_ << left << " - " << right;
            } else {
                out_ << "fdn_" << cTypeTag(type) << "_subtract_at(" << left << ", " << right << checked << ')';
            }
            break;
        case FirBinaryOperator::Multiply:
            if (isFloating(type)) {
                out_ << left << " * " << right;
            } else {
                out_ << "fdn_" << cTypeTag(type) << "_multiply_at(" << left << ", " << right << checked << ')';
            }
            break;
        case FirBinaryOperator::Divide:
            if (isFloating(type)) {
                out_ << left << " / " << right;
            } else {
                out_ << "fdn_" << cTypeTag(type) << "_divide_at(" << left << ", " << right << checked << ')';
            }
            break;
        case FirBinaryOperator::Remainder:
            out_ << "fdn_" << cTypeTag(type) << "_remainder_at(" << left << ", " << right << checked << ')';
            break;
        case FirBinaryOperator::ShiftLeft:
            out_ << "fdn_" << cTypeTag(type) << "_shift_left_at(" << left << ", " << right << checked << ')';
            break;
        case FirBinaryOperator::ShiftRight:
            out_ << "fdn_" << cTypeTag(type) << "_shift_right_at(" << left << ", " << right << checked << ')';
            break;
        case FirBinaryOperator::BitwiseAnd:
            out_ << left << " & " << right;
            break;
        case FirBinaryOperator::BitwiseXor:
            out_ << left << " ^ " << right;
            break;
        case FirBinaryOperator::BitwiseOr:
            out_ << left << " | " << right;
            break;
        default:
            internalError("non-arithmetic operation reached arithmetic code generation");
        }
        out_ << ";\n";
        return temporary;
    }

    EmittedExpression emitBinary(const FirBinaryExpression &binary, const Type &type,
                                 SourceSpan span, unsigned int depth) {
        const auto left = emitExpression(binary.left, depth);
        if (left.diverges) {
            return left;
        }
        if (binary.operation == FirBinaryOperator::And ||
            binary.operation == FirBinaryOperator::Or) {
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << "bool " << temporary << " = " << left.value << ";\n";
            const auto condition =
                binary.operation == FirBinaryOperator::And ? temporary : "!" + temporary;
            out_ << indentation(depth) << "if (" << condition << ") {\n";
            const auto right = emitExpression(binary.right, depth + 1);
            if (!right.diverges) {
                out_ << indentation(depth + 1) << temporary << " = "
                 << right.value << ";\n";
            }
            out_ << indentation(depth) << "}\n";
            return {temporary, false};
        }

        if (expressionDiverges(program_, function_, binary.right)) {
            discardValue(left, depth);
            return emitExpression(binary.right, depth);
        }
        const auto right = emitExpression(binary.right, depth);
        if (right.diverges) {
            return right;
        }
        if (binary.operation == FirBinaryOperator::Add ||
            binary.operation == FirBinaryOperator::Subtract ||
            binary.operation == FirBinaryOperator::Multiply ||
            binary.operation == FirBinaryOperator::Divide ||
            binary.operation == FirBinaryOperator::Remainder ||
            binary.operation == FirBinaryOperator::ShiftLeft ||
            binary.operation == FirBinaryOperator::ShiftRight ||
            binary.operation == FirBinaryOperator::BitwiseAnd ||
            binary.operation == FirBinaryOperator::BitwiseXor ||
            binary.operation == FirBinaryOperator::BitwiseOr) {
            const auto temporary =
                emitArithmetic(binary.operation, type, left.value, right.value, span, depth);
            dropInspectedTemporary(binary.left, left, depth);
            dropInspectedTemporary(binary.right, right, depth);
            return {temporary, false};
        }
        const auto temporary = nextTemporary();
        out_ << indentation(depth) << cType(type) << ' ' << temporary << " = ";
        switch (binary.operation) {
        case FirBinaryOperator::Add:
        case FirBinaryOperator::Subtract:
        case FirBinaryOperator::Multiply:
        case FirBinaryOperator::Divide:
        case FirBinaryOperator::Remainder:
        case FirBinaryOperator::ShiftLeft:
        case FirBinaryOperator::ShiftRight:
        case FirBinaryOperator::BitwiseAnd:
        case FirBinaryOperator::BitwiseXor:
        case FirBinaryOperator::BitwiseOr:
            internalError("arithmetic operation bypassed arithmetic code generation");
        case FirBinaryOperator::Equal:
            if (function_.expressions[binary.left].type == stringType) {
                out_ << "fdn_string_equal(" << left.value << ", " << right.value << ')';
            } else {
                out_ << left.value << " == " << right.value;
            }
            break;
        case FirBinaryOperator::NotEqual:
            if (function_.expressions[binary.left].type == stringType) {
                out_ << "!fdn_string_equal(" << left.value << ", " << right.value << ')';
            } else {
                out_ << left.value << " != " << right.value;
            }
            break;
        case FirBinaryOperator::Less:
            out_ << left.value << " < " << right.value;
            break;
        case FirBinaryOperator::LessEqual:
            out_ << left.value << " <= " << right.value;
            break;
        case FirBinaryOperator::Greater:
            out_ << left.value << " > " << right.value;
            break;
        case FirBinaryOperator::GreaterEqual:
            out_ << left.value << " >= " << right.value;
            break;
        case FirBinaryOperator::And:
        case FirBinaryOperator::Or:
            break;
        }
        out_ << ";\n";
        dropInspectedTemporary(binary.left, left, depth);
        dropInspectedTemporary(binary.right, right, depth);
        return {temporary, false};
    }

    EmittedExpression emitNumericConversion(const FirCallExpression &call, const Type &type,
                                            std::string_view argument, unsigned int depth) {
        if (call.typeArguments.size() != 2) {
            internalError("numeric conversion has invalid type metadata");
        }
        const auto source = call.typeArguments[0];
        const auto target = call.typeArguments[1];
        if (type == target) {
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << cType(target) << ' ' << temporary << " = ("
                 << cType(target) << ")(" << argument << ");\n";
            return {temporary, false};
        }
        if (type.kind != TypeKind::Enum || type.declaration >= program_.enums.size() ||
            program_.enums[type.declaration].name != "Result" ||
            program_.enums[type.declaration].variants.size() != 2 ||
            !program_.enums[type.declaration].variants[0].payload.has_value() ||
            !program_.enums[type.declaration].variants[1].payload.has_value()) {
            internalError("fallible numeric conversion has invalid Result type");
        }
        const auto errorType = *program_.enums[type.declaration].variants[1].payload;
        if (errorType.kind != TypeKind::Enum || errorType.declaration >= program_.enums.size() ||
            program_.enums[errorType.declaration].name != "NumberError" ||
            program_.enums[errorType.declaration].variants.size() != 3) {
            internalError("fallible numeric conversion has invalid NumberError type");
        }

        const auto result = nextTemporary();
        const auto converted = nextTemporary();
        out_ << indentation(depth) << cType(type) << ' ' << result << " = {0};\n";
        out_ << indentation(depth) << cType(target) << ' ' << converted << " = {0};\n";

        const auto emitSuccess = [&] {
            out_ << indentation(depth + 1) << result << ".fdn_data."
                 << payloadName(0) << " = " << converted << ";\n";
            out_ << indentation(depth + 1) << result << ".fdn_tag = "
                 << enumTag(type.declaration, 0) << ";\n";
        };
        const auto emitFailure = [&](std::size_t variant, unsigned int failureDepth) {
            const auto error = nextTemporary();
            out_ << indentation(failureDepth) << cType(errorType) << ' ' << error
                 << " = {0};\n";
            out_ << indentation(failureDepth) << error << ".fdn_tag = "
                 << enumTag(errorType.declaration, variant) << ";\n";
            out_ << indentation(failureDepth) << result << ".fdn_data."
                 << payloadName(1) << " = " << error << ";\n";
            out_ << indentation(failureDepth) << result << ".fdn_tag = "
                 << enumTag(type.declaration, 1) << ";\n";
        };

        if (isInteger(source) && isInteger(target)) {
            std::string condition;
            if (isSignedInteger(source) && isSignedInteger(target)) {
                condition = "((intmax_t)(" + std::string(argument) + ") >= (intmax_t)" +
                            cMinimum(target) + " && (intmax_t)(" + std::string(argument) +
                            ") <= (intmax_t)" + cMaximum(target) + ')';
            } else if (isSignedInteger(source)) {
                condition = "((intmax_t)(" + std::string(argument) +
                            ") >= 0 && (uintmax_t)(" + std::string(argument) +
                            ") <= (uintmax_t)" + cMaximum(target) + ')';
            } else {
                condition = "((uintmax_t)(" + std::string(argument) +
                            ") <= (uintmax_t)" + cMaximum(target) + ')';
            }
            out_ << indentation(depth) << "if (" << condition << ") {\n";
            out_ << indentation(depth + 1) << converted << " = (" << cType(target)
                 << ")(" << argument << ");\n";
            emitSuccess();
            out_ << indentation(depth) << "} else {\n";
            emitFailure(0, depth + 1);
            out_ << indentation(depth) << "}\n";
            return {result, false};
        }

        if (isFloating(source) && isInteger(target)) {
            out_ << indentation(depth) << "if (!isfinite(" << argument << ")) {\n";
            emitFailure(1, depth + 1);
            out_ << indentation(depth) << "} else if (!"
                 << integerRangeCondition(target, argument) << ") {\n";
            emitFailure(0, depth + 1);
            out_ << indentation(depth) << "} else {\n";
            out_ << indentation(depth + 1) << converted << " = (" << cType(target)
                 << ")(" << argument << ");\n";
            out_ << indentation(depth + 1) << "if ((" << cType(source) << ")"
                 << converted << " == " << argument << ") {\n";
            emitSuccess();
            out_ << indentation(depth + 1) << "} else {\n";
            emitFailure(2, depth + 2);
            out_ << indentation(depth + 1) << "}\n";
            out_ << indentation(depth) << "}\n";
            return {result, false};
        }

        out_ << indentation(depth) << "if (";
        if (isFloating(source)) {
            out_ << "!isfinite(" << argument << ")";
        } else {
            out_ << "false";
        }
        out_ << ") {\n";
        emitFailure(1, depth + 1);
        out_ << indentation(depth) << "} else {\n";
        out_ << indentation(depth + 1) << converted << " = (" << cType(target)
             << ")(" << argument << ");\n";
        if (isFloating(target)) {
            out_ << indentation(depth + 1) << "if (!isfinite(" << converted << ")) {\n";
            emitFailure(0, depth + 2);
            out_ << indentation(depth + 1) << "} else if (";
        } else {
            out_ << indentation(depth + 1) << "if (";
        }
        if (isInteger(source)) {
            out_ << integerRangeCondition(source, converted) << " && (" << cType(source)
                 << ")" << converted << " == " << argument;
        } else {
            out_ << '(' << cType(source) << ')' << converted << " == " << argument;
        }
        out_ << ") {\n";
        emitSuccess();
        out_ << indentation(depth + 1) << "} else {\n";
        emitFailure(2, depth + 2);
        out_ << indentation(depth + 1) << "}\n";
        out_ << indentation(depth) << "}\n";
        return {result, false};
    }

    EmittedExpression emitCall(const FirCallExpression &call, const Type &type, SourceSpan span,
                               unsigned int depth) {
        if (call.kind == FirCallKind::CString) {
            if (call.arguments.size() != 1 || !call.typeArguments.empty()) {
                internalError("cString has invalid arguments");
            }
            const auto *literal = std::get_if<FirStringExpression>(
                &function_.expressions[call.arguments.front()].value);
            if (literal == nullptr) {
                internalError("cString argument is not a string literal");
            }
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << "const uint8_t *" << temporary
                 << " = (const uint8_t *)" << cString(literal->value) << ";\n";
            return {temporary, false};
        }
        std::vector<EmittedExpression> emittedArguments;
        std::vector<std::string> arguments;
        emittedArguments.reserve(call.arguments.size());
        arguments.reserve(call.arguments.size());
        for (const auto argument : call.arguments) {
            if (expressionDiverges(program_, function_, argument)) {
                for (auto current = emittedArguments.rbegin();
                     current != emittedArguments.rend(); ++current) {
                    emitCleanups(*current, depth);
                    discardValue(*current, depth);
                }
                return emitExpression(argument, depth);
            }
            auto emitted = emitExpression(argument, depth);
            if (emitted.diverges) {
                return emitted;
            }
            arguments.push_back(emitted.value);
            emittedArguments.push_back(std::move(emitted));
        }
        const auto orderedArguments = orderArguments(arguments, call.argumentParameters);

        if (call.kind == FirCallKind::Contract && !contractCallConsumesReceiver(call) &&
            !call.arguments.empty() && !isPlaceExpression(call.arguments.front())) {
            const auto &receiverType = function_.expressions[call.arguments.front()].type;
            if (receiverType.kind == TypeKind::Own) {
                emittedArguments.front().cleanups.push_back(
                    {receiverType, arguments.front()});
            }
        }

        if (call.kind == FirCallKind::CCallback) {
            const auto &closure = arguments.front();
            const auto temporary = nextTemporary();
            const auto indent = indentation(depth);
            const auto field = temporary + "->";
            const auto data = field + fieldName(1);
            const auto destroy = field + fieldName(2);
            const auto box = field + fieldName(3) + '.';
            out_ << indent << cType(type) << ' ' << temporary << " = fdn_alloc(sizeof(*"
                 << temporary << "));\n"
                 << indent << '*' << temporary << " = (" << cType(type.arguments.front())
                 << "){0};\n"
                 << indent << field << fieldName(0) << " = "
                 << cCallbackThunkName(call.typeArguments.front(), call.local) << ";\n"
                 << indent << data << " = fdn_callback_box_new(" << closure
                 << ".fdn_env, (void (*)(void))" << closure << ".fdn_call, " << closure
                 << ".fdn_drop);\n"
                 << indent << destroy << " = foundation_runtime_callback_box_destroy;\n"
                 << indent << box << "fdn_drop_active = true;\n"
                 << indent << box << fieldName(0) << " = " << destroy << ";\n"
                 << indent << box << fieldName(1) << " = " << data << ";\n"
                 << indent << field << fieldName(4) << " = "
                 << cCallbackThunkName(call.typeArguments.front(), call.local, true) << ";\n";
            return {temporary, false};
        }
        if (call.kind == FirCallKind::Constrained) {
            internalError("C backend received an unresolved constrained call");
        }

        if (call.kind == FirCallKind::Null) {
            if (!orderedArguments.empty()) {
                internalError("null has value arguments");
            }
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << cType(type) << ' ' << temporary << " = NULL;\n";
            return {temporary, false};
        }
        if (call.kind == FirCallKind::IsNull) {
            if (orderedArguments.size() != 1) {
                internalError("isNull does not have one argument");
            }
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << "bool " << temporary << " = "
                 << orderedArguments.front() << " == NULL;\n";
            return {temporary, false};
        }
        if (call.kind == FirCallKind::SizeOf) {
            if (!orderedArguments.empty() || call.typeArguments.size() != 1) {
                internalError("sizeOf has invalid arguments");
            }
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << "size_t " << temporary << " = sizeof("
                 << cType(call.typeArguments.front()) << ");\n";
            return {temporary, false};
        }
        if (call.kind == FirCallKind::AlignOf) {
            if (!orderedArguments.empty() || call.typeArguments.size() != 1) {
                internalError("alignOf has invalid arguments");
            }
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << "size_t " << temporary << " = _Alignof("
                 << cType(call.typeArguments.front()) << ");\n";
            return {temporary, false};
        }
        if (call.kind == FirCallKind::OffsetOf) {
            if (!orderedArguments.empty() || call.typeArguments.size() != 1 ||
                call.fieldPath.empty()) {
                internalError("offsetOf has invalid arguments");
            }
            const auto &queried = call.typeArguments.front();
            const auto temporary = nextTemporary();
            if (queried.kind == TypeKind::Struct &&
                queried.declaration < program_.structs.size() &&
                program_.structs[queried.declaration].flexible.has_value() &&
                call.fieldPath.size() == 1 &&
                call.fieldPath.front() == program_.structs[queried.declaration].fields.size()) {
                out_ << indentation(depth) << "size_t " << temporary << " = "
                     << flexibleOffset(program_, queried.declaration) << ";\n";
                return {temporary, false};
            }
            std::string member;
            for (const auto field : call.fieldPath) {
                member += (member.empty() ? "" : ".") + fieldName(field);
            }
            out_ << indentation(depth) << "size_t " << temporary << " = offsetof("
                 << cType(queried) << ", " << member << ");\n";
            return {temporary, false};
        }
        if (call.kind == FirCallKind::Syscall) {
            std::vector<std::string> words;
            if (call.fieldPath.size() == 2) {
                const auto number = "FDN_SYSCALL_NR(" +
                                    std::to_string(static_cast<long long>(call.fieldPath[0]) - 1) +
                                    ", " +
                                    std::to_string(static_cast<long long>(call.fieldPath[1]) - 1) +
                                    ")";
                out_ << indentation(depth) << "_Static_assert(" << number
                     << " >= 0, \"the system call is not available on this architecture\");\n";
                words.push_back(number);
            }
            for (const auto &argument : orderedArguments) {
                words.push_back("(intptr_t)" + argument);
            }
            if (words.empty() || words.size() > 7) {
                internalError("syscall has invalid arguments");
            }
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << "intptr_t " << temporary << " = fdn_syscall(";
            for (std::size_t index = 0; index < 7; ++index) {
                out_ << (index == 0 ? "" : ", ");
                out_ << (index < words.size() ? words[index] : std::string("0"));
            }
            out_ << ");\n";
            return {temporary, false};
        }
        if (call.kind == FirCallKind::AddressOf) {
            if (orderedArguments.size() != 1) {
                internalError("addressOf has invalid arguments");
            }
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << cType(type) << ' ' << temporary << " = &("
                 << orderedArguments.front() << ");\n";
            return {temporary, false};
        }
        if (call.kind == FirCallKind::DataAddress) {
            if (call.function >= program_.dataSymbols.size()) {
                internalError("C data symbol is unknown");
            }
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << cType(type) << ' ' << temporary << " = ("
                 << cType(type) << ")&" << program_.dataSymbols[call.function].cSymbol << ";\n";
            return {temporary, false};
        }
        if (call.kind == FirCallKind::VolatileRead) {
            if (orderedArguments.size() != 1) {
                internalError("volatileRead has invalid arguments");
            }
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << cType(type) << ' ' << temporary << " = *(volatile "
                 << cType(type) << " *)" << orderedArguments.front() << ";\n";
            return {temporary, false};
        }
        if (call.kind == FirCallKind::VolatileWrite) {
            if (orderedArguments.size() != 2) {
                internalError("volatileWrite has invalid arguments");
            }
            const auto &valueType = function_.expressions[call.arguments[1]].type;
            out_ << indentation(depth) << "*(volatile " << cType(valueType) << " *)"
                 << orderedArguments[0] << " = " << orderedArguments[1] << ";\n";
            return {"", false};
        }
        if (call.kind == FirCallKind::PointerFromAddress ||
            call.kind == FirCallKind::PointerAddress) {
            if (orderedArguments.size() != 1) {
                internalError("pointer address conversion has invalid arguments");
            }
            const auto temporary = nextTemporary();
            out_ << indentation(depth) << cType(type) << ' ' << temporary << " = ("
                 << cType(type) << ")(uintptr_t)" << orderedArguments.front() << ";\n";
            return {temporary, false};
        }
        if (call.kind == FirCallKind::CopyMemory || call.kind == FirCallKind::SetMemory) {
            if (orderedArguments.size() != 3) {
                internalError("memory operation has invalid arguments");
            }
            out_ << indentation(depth)
                 << (call.kind == FirCallKind::CopyMemory ? "fdn_memory_copy((void *)"
                                                           : "fdn_memory_set((void *)")
                 << orderedArguments[0]
                 << (call.kind == FirCallKind::CopyMemory ? ", (const void *)" : ", ")
                 << orderedArguments[1] << ", (size_t)" << orderedArguments[2] << ");\n";
            return {"", false};
        }
        if (call.kind == FirCallKind::PointerCast) {
            if (orderedArguments.size() != 1 || call.typeArguments.size() != 2) {
                internalError("pointerCast has invalid arguments");
            }
            const auto temporary = nextTemporary();
            if (isCFunction(type)) {
                const auto source = nextTemporary();
                const auto &sourceType = function_.expressions[call.arguments.front()].type;
                out_ << indentation(depth) << cType(sourceType) << ' ' << source << " = "
                     << orderedArguments.front() << ";\n";
                out_ << indentation(depth) << cType(type) << ' ' << temporary << " = NULL;\n";
                out_ << indentation(depth) << "_Static_assert(sizeof(" << temporary
                     << ") == sizeof(" << source
                     << "), \"incompatible function pointer representation\");\n";
                out_ << indentation(depth) << "memcpy(&" << temporary << ", &" << source
                     << ", sizeof(" << temporary << "));\n";
            } else {
                out_ << indentation(depth) << cType(type) << ' ' << temporary << " = ("
                     << cType(type) << ")" << orderedArguments.front() << ";\n";
            }
            return {temporary, false};
        }
        if (call.kind == FirCallKind::NumericConversion) {
            if (orderedArguments.size() != 1) {
                internalError("numeric conversion does not have one argument");
            }
            return emitNumericConversion(call, type, orderedArguments.front(), depth);
        }

        emitLocation(span, depth);
        std::ostringstream invocation;
        if (call.kind == FirCallKind::Contract) {
            if (orderedArguments.empty()) {
                internalError("contract call has no receiver");
            }
            const auto receiverType = function_.expressions[call.arguments.front()].type;
            const auto member = receiverType.kind == TypeKind::Own ? "->" : ".";
            invocation << orderedArguments.front() << member << "fdn_vtable->fdn_method_"
                       << call.method
                       << '(';
            invocation << orderedArguments.front() << member << "fdn_data";
            for (std::size_t index = 1; index < orderedArguments.size(); ++index) {
                invocation << ", " << orderedArguments[index];
            }
            invocation << ')';
        } else if (call.kind == FirCallKind::FunctionValue) {
            const auto callable = localValue(call.local);
            auto localType = function_.locals[call.local].type;
            const auto pointer = localType.kind == TypeKind::View ||
                                 localType.kind == TypeKind::Edit;
            if (pointer && localType.arguments.size() == 1) {
                localType = localType.arguments.front();
            }
            if (isCFunction(localType)) {
                invocation << (pointer ? "(*" + callable + ')' : callable) << '(';
                for (std::size_t index{}; index < orderedArguments.size(); ++index) {
                    if (index)
                        invocation << ", ";
                    invocation << orderedArguments[index];
                }
                invocation << ')';
            } else {
                const auto member = pointer ? "->" : ".";
                invocation << callable << member << "fdn_call(" << callable << member
                           << "fdn_env";
                for (const auto &argument : orderedArguments) {
                    invocation << ", " << argument;
                }
                invocation << ')';
            }
        } else if (call.kind == FirCallKind::Print) {
            invocation << "fdn_println";
        } else if (call.kind == FirCallKind::Panic) {
            invocation << "fdn_panic";
        } else if (call.kind == FirCallKind::Len) {
            if (orderedArguments.size() != 1) {
                internalError("len call does not have one argument");
            }
            auto sequence = function_.expressions[call.arguments.front()].type;
            auto member = std::string{"."};
            if ((sequence.kind == TypeKind::View || sequence.kind == TypeKind::Edit) &&
                sequence.arguments.size() == 1) {
                if (sequence.arguments.front().kind != TypeKind::Slice) {
                    member = "->";
                }
                sequence = sequence.arguments.front();
            }
            if (sequence.kind == TypeKind::Array) {
                invocation << "((size_t)" << sequence.declaration << ')';
            } else if (sequence.kind == TypeKind::Slice) {
                invocation << orderedArguments.front() << member << "fdn_length";
            } else if (sequence.kind == TypeKind::String) {
                invocation << orderedArguments.front() << member << "length";
            } else {
                internalError("len call has an unsupported argument");
            }
        } else if (isVariadicCall(program_, call)) {
            invocation << variadicWrapperName(program_, call.function,
                                              variadicExtras(program_, function_, call));
        } else {
            invocation << functionName(program_, call.function);
        }
        if (call.kind != FirCallKind::Contract &&
            call.kind != FirCallKind::FunctionValue && call.kind != FirCallKind::Len) {
            invocation << '(';
            for (std::size_t index = 0; index < orderedArguments.size(); ++index) {
                if (index != 0) {
                    invocation << ", ";
                }
                invocation << orderedArguments[index];
            }
            invocation << ')';
        }

        if (call.kind == FirCallKind::Panic ||
            (call.kind == FirCallKind::Function &&
             program_.functions[call.function].diverges)) {
            out_ << indentation(depth) << invocation.str() << ";\n";
            return {{}, true};
        }
        if (type == voidType) {
            out_ << indentation(depth) << invocation.str() << ";\n";
            if (contractCallConsumesReceiver(call)) {
                out_ << indentation(depth) << "fdn_dealloc(" << arguments.front() << ");\n";
                out_ << indentation(depth) << arguments.front() << " = NULL;\n";
            }
            for (auto current = emittedArguments.rbegin();
                 current != emittedArguments.rend(); ++current) {
                emitCleanups(*current, depth);
            }
            for (std::size_t index = 0;
                 index < call.arguments.size() && index < call.argumentDrops.size(); ++index) {
                if (call.argumentDrops[index]) {
                    emitDropValue(out_, program_, function_.expressions[call.arguments[index]].type,
                                  arguments[index], depth);
                }
            }
            return {{}, false};
        }
        const auto temporary = nextTemporary();
        out_ << indentation(depth) << cType(type) << ' ' << temporary << " = "
             << invocation.str() << ";\n";
        if (contractCallConsumesReceiver(call)) {
            out_ << indentation(depth) << "fdn_dealloc(" << arguments.front() << ");\n";
            out_ << indentation(depth) << arguments.front() << " = NULL;\n";
        }
        for (auto current = emittedArguments.rbegin(); current != emittedArguments.rend();
             ++current) {
            emitCleanups(*current, depth);
        }
        return {temporary, false};
    }

    bool contractCallConsumesReceiver(const FirCallExpression &call) const {
        return call.kind == FirCallKind::Contract && call.contract < program_.contracts.size() &&
               call.method < program_.contracts[call.contract].methods.size() &&
               program_.contracts[call.contract].methods[call.method].receiver ==
                   FirReceiverKind::Own;
    }

    EmittedExpression emitContract(const FirContractExpression &contract, const Type &type,
                                   unsigned int depth) {
        auto value = emitExpression(contract.value, depth);
        if (value.diverges) {
            return value;
        }
        const auto temporary = nextTemporary();
        if (type.kind == TypeKind::Own) {
            out_ << indentation(depth) << cType(type) << ' ' << temporary
                 << " = fdn_alloc(sizeof(*" << temporary << "));\n";
            out_ << indentation(depth) << temporary << "->fdn_data = (void *)" << value.value
                 << ";\n";
            out_ << indentation(depth) << temporary << "->fdn_vtable = &"
                 << vtableName(contract.contractType, contract.concreteType) << ";\n";
        } else {
            out_ << indentation(depth) << cType(type) << ' ' << temporary << ";\n";
            out_ << indentation(depth) << temporary << ".fdn_data = (void *)" << value.value
                 << ";\n";
            out_ << indentation(depth) << temporary << ".fdn_vtable = &"
                 << vtableName(contract.contractType, contract.concreteType) << ";\n";
        }
        return {temporary, false, std::move(value.cleanups)};
    }

    EmittedExpression emitStruct(const FirStructExpression &literal, unsigned int depth) {
        std::vector<std::string> values;
        values.reserve(literal.fields.size());
        for (const auto &field : literal.fields) {
            if (expressionDiverges(program_, function_, field.value)) {
                for (const auto &value : values) {
                    discardValue({value, false}, depth);
                }
                return emitExpression(field.value, depth);
            }
            auto value = emitExpression(field.value, depth);
            if (value.diverges) {
                return value;
            }
            values.push_back(std::move(value.value));
        }

        const auto temporary = nextTemporary();
        out_ << indentation(depth) << cType(literal.type) << ' ' << temporary << " = {0};\n";
        if (literal.type.kind == TypeKind::Struct &&
            literal.type.declaration < program_.structs.size() &&
            program_.structs[literal.type.declaration].cUnion) {
            out_ << indentation(depth) << "fdn_memory_set((void *)&" << temporary << ", 0, sizeof("
                 << temporary << "));\n";
        }
        if (literal.type.kind == TypeKind::Struct &&
            literal.type.declaration < program_.structs.size() &&
            program_.structs[literal.type.declaration].dropFunction.has_value()) {
            out_ << indentation(depth) << temporary << ".fdn_drop_active = true;\n";
        }
        for (std::size_t index = 0; index < literal.fields.size(); ++index) {
            if (literal.type.kind == TypeKind::Struct &&
                literal.type.declaration < program_.structs.size()) {
                const auto &field =
                    program_.structs[literal.type.declaration].fields[literal.fields[index].field];
                if (field.bits != 0) {
                    emitBitfieldCheck(field.type, field.bits, values[index],
                                      function_.expressions[literal.fields[index].value].span,
                                      depth);
                }
            }
            out_ << indentation(depth) << temporary << '.'
                 << fieldName(literal.fields[index].field) << " = " << values[index] << ";\n";
        }
        return {temporary, false};
    }

    EmittedExpression emitEnum(const FirEnumExpression &constructor, unsigned int depth) {
        std::optional<std::string> payloadValue;
        if (constructor.payload.has_value()) {
            auto payload = emitExpression(*constructor.payload, depth);
            if (payload.diverges) {
                return payload;
            }
            payloadValue = std::move(payload.value);
        }

        const auto temporary = nextTemporary();
        out_ << indentation(depth) << cType(constructor.type) << ' ' << temporary
             << " = {0};\n";
        if (payloadValue.has_value()) {
            out_ << indentation(depth) << temporary << ".fdn_data."
                 << payloadName(constructor.variant) << " = " << *payloadValue << ";\n";
        }
        out_ << indentation(depth) << temporary << ".fdn_tag = "
             << enumTag(constructor.type.declaration, constructor.variant) << ";\n";
        return {temporary, false};
    }

    EmittedExpression emitMatch(const FirMatchExpression &match, const Type &type, SourceSpan span,
                                unsigned int depth) {
        auto value = emitExpression(match.value, depth);
        if (value.diverges) {
            return value;
        }
        if (taskPoll_ && match.valueStorage.has_value()) {
            const auto storage = *match.valueStorage;
            const auto &storageType = function_.locals[storage].type;
            emitMoveAssignment(out_, program_, storageType, localValue(storage), value.value,
                               depth);
            activateLocal(storage, depth);
            value.value = localValue(storage);
        }
        const auto allExit =
            !match.arms.empty() &&
            std::all_of(match.arms.begin(), match.arms.end(), [&](const FirMatchArm &arm) {
                return blockFlow(program_, function_, arm.block) != ControlFlow::Continues ||
                       (arm.expression.has_value() &&
                        expressionDiverges(program_, function_, *arm.expression));
            });
        const auto diverges = allExit || type == neverType;
        std::string temporary;
        if (type != voidType && !diverges) {
            temporary = nextTemporary();
            out_ << indentation(depth) << cType(type) << ' ' << temporary << " = {0};\n";
        }

        std::vector<std::optional<EmittedExpression>> patterns;
        patterns.reserve(match.arms.size());
        for (const auto &arm : match.arms) {
            patterns.push_back(arm.pattern.has_value()
                                   ? std::optional<EmittedExpression>{
                                         emitExpression(*arm.pattern, depth)}
                                   : std::nullopt);
        }

        const auto matched = nextTemporary();
        const auto done = "fdn_match_done_" + matched;
        auto needsDoneLabel = false;
        out_ << indentation(depth) << "bool " << matched << " = false;\n";
        const auto valueType = function_.expressions[match.value].type;
        const auto valueAccess =
            valueType.kind == TypeKind::View || valueType.kind == TypeKind::Edit
                ? value.value + "->"
                : value.value + ".";
        for (std::size_t index = 0; index < match.arms.size(); ++index) {
            const auto &arm = match.arms[index];
            const auto payload = arm.wildcard
                                     ? std::string{}
                                     : valueAccess + "fdn_data." + payloadName(arm.variant);
            out_ << indentation(depth) << "if (!" << matched;
            if (!arm.wildcard) {
                out_ << " && " << valueAccess << "fdn_tag == "
                     << enumTag(match.type.declaration, arm.variant);
            }
            if (!arm.wildcard && patterns[index].has_value()) {
                const auto patternType = function_.expressions[*arm.pattern].type;
                out_ << " && ";
                if (patternType == stringType) {
                    out_ << "fdn_string_equal(" << payload << ", "
                         << patterns[index]->value << ')';
                } else {
                    out_ << payload << " == " << patterns[index]->value;
                }
            }
            out_ << ") {\n";

            auto armDepth = depth + 1;
            if (arm.guardBinding.has_value()) {
                const auto local = *arm.guardBinding;
                const auto &localType = function_.locals[local].type;
                const auto &payloadType = function_.locals[*arm.binding].type;
                out_ << indentation(armDepth);
                if (!taskPoll_) {
                    out_ << cType(localType) << ' ';
                }
                out_ << localValue(local) << " = ";
                if (localType.kind != TypeKind::View || payloadType.kind == TypeKind::Own ||
                    payloadType.kind == TypeKind::View || payloadType.kind == TypeKind::Edit ||
                    (localType.arguments.size() == 1 &&
                     (localType.arguments.front().kind == TypeKind::Slice ||
                      localType.arguments.front().kind == TypeKind::Contract))) {
                    out_ << payload;
                } else {
                    out_ << "&(" << payload << ')';
                }
                out_ << ";\n";
            }

            std::optional<EmittedExpression> guard;
            if (arm.guard.has_value()) {
                guard = emitExpression(*arm.guard, armDepth);
                out_ << indentation(armDepth) << "if (" << guard->value << ") {\n";
                ++armDepth;
            }

            out_ << indentation(armDepth) << matched << " = true;\n";
            if (arm.binding.has_value()) {
                const auto local = *arm.binding;
                const auto &localType = function_.locals[local].type;
                const auto declaredPayload =
                    program_.enums[match.type.declaration].variants[arm.variant].payload;
                const auto payloadType =
                    declaredPayload.has_value()
                        ? substitute(*declaredPayload, match.type.arguments)
                        : invalidType;
                if (typeRequiresDrop(program_, localType)) {
                    const auto moved = emitMoveValue(localType, payload,
                                                     armDepth);
                    out_ << indentation(armDepth);
                    if (!taskPoll_) {
                        out_ << cType(localType) << ' ';
                    }
                    out_ << localValue(local) << " = " << moved.value << ";\n";
                } else {
                    out_ << indentation(armDepth);
                    if (!taskPoll_) {
                        out_ << cType(localType) << ' ';
                    }
                    out_ << localValue(local) << " = ";
                    if (localType.kind == TypeKind::View &&
                        payloadType.kind != TypeKind::Own &&
                        payloadType.kind != TypeKind::View &&
                        payloadType.kind != TypeKind::Edit) {
                        out_ << "&(" << payload << ')';
                    } else {
                        out_ << payload;
                    }
                    out_ << ";\n";
                }
                activateLocal(local, armDepth);
                out_ << indentation(armDepth) << "(void)" << localValue(local)
                     << ";\n";
            }
            const auto cleanupDepth = matchCleanups_.size();
            matchCleanups_.push_back(
                {taskPoll_ ? match.valueStorage : std::nullopt,
                 function_.expressions[match.value].type, value.value});
            auto armExits = false;
            for (const auto statement : function_.blocks[arm.block].statements) {
                if (taskPoll_ && emitSuspendingStatement(function_.statements[statement],
                                                         armDepth)) {
                    continue;
                }
                if (emitStatement(function_.statements[statement], armDepth)) {
                    armExits = true;
                    break;
                }
            }
            const auto armValue =
                armExits
                    ? EmittedExpression{"", true}
                    : (arm.expression.has_value()
                           ? emitExpression(*arm.expression, armDepth)
                           : EmittedExpression{"", false});
            if (!armExits && !armValue.diverges) {
                if (type != voidType && type != neverType) {
                    out_ << indentation(armDepth) << temporary << " = " << armValue.value
                         << ";\n";
                }
                emitDrops(arm.drops, armDepth);
                if (taskPoll_ && match.valueStorage.has_value()) {
                    emitLocalDrop(*match.valueStorage, armDepth);
                } else {
                    emitDropValue(out_, program_, function_.expressions[match.value].type,
                                  value.value, armDepth);
                }
                if (guard.has_value()) {
                    emitCleanups(*guard, armDepth);
                }
                out_ << indentation(armDepth) << "goto " << done << ";\n";
                needsDoneLabel = true;
            }
            matchCleanups_.resize(cleanupDepth);
            if (guard.has_value()) {
                --armDepth;
                out_ << indentation(armDepth) << "}\n";
                emitCleanups(*guard, armDepth);
            }
            out_ << indentation(depth) << "}\n";
        }
        out_ << indentation(depth) << "if (!" << matched << ") {\n";
        emitLocation(span, depth + 1);
        out_ << indentation(depth + 1) << "fdn_invalid_enum_tag();\n";
        out_ << indentation(depth) << "}\n";
        if (diverges) {
            out_ << indentation(depth) << "fdn_panic_cstr(\"unreachable match\");\n";
        }
        if (needsDoneLabel) {
            out_ << done << ":;\n";
        }
        return {diverges ? std::string{} : temporary, diverges};
    }

    EmittedExpression emitConditional(const FirConditionalExpression &conditional,
                                      const Type &type, unsigned int depth) {
        const auto condition = emitExpression(conditional.condition, depth);
        if (condition.diverges) {
            return condition;
        }

        const auto temporary = type == voidType ? std::string{} : nextTemporary();
        if (!temporary.empty()) {
            out_ << indentation(depth) << cType(type) << ' ' << temporary << ";\n";
        }
        const auto emitBranch = [&](FirBlockId block, FirExpressionId value,
                                    unsigned int branchDepth) {
            for (const auto statement : function_.blocks[block].statements) {
                if (taskPoll_ &&
                    emitSuspendingStatement(function_.statements[statement], branchDepth)) {
                    continue;
                }
                if (emitStatement(function_.statements[statement], branchDepth)) {
                    return true;
                }
            }
            const auto result = emitExpression(value, branchDepth);
            if (result.diverges) {
                return true;
            }
            if (!temporary.empty()) {
                out_ << indentation(branchDepth) << temporary << " = " << result.value
                     << ";\n";
            } else {
                discardValue(result, branchDepth);
            }
            emitCleanups(result, branchDepth);
            emitDrops(function_.blocks[block].drops, branchDepth);
            return false;
        };

        out_ << indentation(depth) << "if (" << condition.value << ") {\n";
        const auto thenExits =
            emitBranch(conditional.thenBlock, conditional.thenValue, depth + 1);
        out_ << indentation(depth) << "} else {\n";
        const auto elseExits =
            emitBranch(conditional.elseBlock, conditional.elseValue, depth + 1);
        out_ << indentation(depth) << "}\n";
        return {thenExits && elseExits ? std::string{} : temporary,
                thenExits && elseExits};
    }

    bool emitSuspendingStatement(const FirStatement &statement, unsigned int depth) {
        if (const auto *selection = std::get_if<FirSelectStatement>(&statement.value)) {
            emitSelect(*selection, statement.span, depth);
            return true;
        }
        std::optional<FirLocalId> resultLocal;
        bool discarded = false;
        FirExpressionId expression;
        const auto *letElse = std::get_if<FirLetElseStatement>(&statement.value);
        const auto *resultElse = std::get_if<FirResultElseStatement>(&statement.value);
        if (const auto *variable = std::get_if<FirVariableStatement>(&statement.value)) {
            expression = variable->initializer;
            resultLocal = variable->local;
        } else if (const auto *expressionStatement =
                       std::get_if<FirExpressionStatement>(&statement.value)) {
            expression = expressionStatement->expression;
        } else if (const auto *discardStatement =
                       std::get_if<FirDiscardStatement>(&statement.value)) {
            expression = discardStatement->expression;
            discarded = true;
        } else if (letElse != nullptr) {
            expression = letElse->initializer;
        } else if (resultElse != nullptr) {
            expression = resultElse->expression;
        } else {
            return false;
        }
        if ((letElse != nullptr || resultElse != nullptr) &&
            !std::holds_alternative<FirChannelSendExpression>(
                function_.expressions[expression].value) &&
            !std::holds_alternative<FirChannelReceiveExpression>(
                function_.expressions[expression].value)) {
            return false;
        }
        const auto *blocking =
            std::get_if<FirBlockingCallExpression>(&function_.expressions[expression].value);
        if (blocking != nullptr) {
            if (blocking->arguments.size() != blocking->argumentStorages.size()) {
                internalError("blocking call has invalid argument storage");
            }
            for (std::size_t index = 0; index < blocking->arguments.size(); ++index) {
                const auto argument = emitExpression(blocking->arguments[index], depth);
                if (argument.diverges) {
                    return true;
                }
                const auto parameter = blocking->argumentParameters.empty()
                                           ? index
                                           : blocking->argumentParameters[index];
                if (parameter >= blocking->argumentStorages.size()) {
                    internalError("blocking call argument mapping is invalid");
                }
                out_ << indentation(depth) << localValue(blocking->argumentStorages[parameter])
                     << " = " << argument.value << ";\n";
                activateLocal(blocking->argumentStorages[parameter], depth);
            }

            const auto state = ++taskState_;
            out_ << indentation(depth) << "fdn_frame->fdn_state = " << state << ";\n";
            out_ << "fdn_task_state_" << state << ":\n";
            emitLocation(function_.expressions[expression].span, depth);
            out_ << indentation(depth) << "if (!fdn_blocking_poll(&fdn_frame->"
                 << blockingJobName(expression) << ", fdn_frame, &"
                 << blockingWorkName(program_, functionId_, expression) << ")) {\n";
            out_ << indentation(depth + 1)
                 << "fdn_task_cancellation_leave(fdn_previous_cancellation);\n";
            out_ << indentation(depth + 1) << "fdn_frame_pop(&fdn_frame_current);\n";
            out_ << indentation(depth + 1) << "return FDN_TASK_PENDING;\n";
            out_ << indentation(depth) << "}\n";

            if (blocking->resultStorage.has_value()) {
                const auto storage = *blocking->resultStorage;
                const auto &type = function_.locals[storage].type;
                if (resultLocal.has_value()) {
                    emitMoveAssignment(out_, program_, type, localValue(*resultLocal),
                                       localValue(storage), depth);
                    if (typeRequiresDrop(program_, type)) {
                        out_ << indentation(depth) << localActive(storage) << " = false;\n";
                    }
                    activateLocal(*resultLocal, depth);
                    out_ << indentation(depth) << "(void)" << localValue(*resultLocal)
                         << ";\n";
                } else if (discarded) {
                    emitDropValue(out_, program_, type, localValue(storage), depth);
                    if (typeRequiresDrop(program_, type)) {
                        out_ << indentation(depth) << localActive(storage) << " = false;\n";
                    }
                } else {
                    out_ << indentation(depth) << "(void)" << localValue(storage) << ";\n";
                }
            }
            return true;
        }
        const auto *callback =
            std::get_if<FirCallbackCallExpression>(&function_.expressions[expression].value);
        if (callback != nullptr) {
            if (callback->arguments.size() != callback->argumentStorages.size()) {
                internalError("callback call has invalid argument storage");
            }
            for (std::size_t index = 0; index < callback->arguments.size(); ++index) {
                const auto argument = emitExpression(callback->arguments[index], depth);
                if (argument.diverges) {
                    return true;
                }
                const auto parameter = callback->argumentParameters.empty()
                                           ? index
                                           : callback->argumentParameters[index];
                if (parameter >= callback->argumentStorages.size()) {
                    internalError("callback call argument mapping is invalid");
                }
                out_ << indentation(depth) << localValue(callback->argumentStorages[parameter])
                     << " = " << argument.value << ";\n";
                activateLocal(callback->argumentStorages[parameter], depth);
            }

            const auto state = ++taskState_;
            out_ << indentation(depth) << "fdn_frame->fdn_state = " << state << ";\n";
            out_ << "fdn_task_state_" << state << ":\n";
            emitLocation(function_.expressions[expression].span, depth);
            out_ << indentation(depth) << "if (!fdn_reactor_poll(&fdn_frame->"
                 << callbackOperationName(expression) << ", fdn_frame, &"
                 << callbackStartName(program_, functionId_, expression) << ", ";
            const auto &target = program_.functions[callback->function];
            if (target.callbackCancelSymbol.has_value()) {
                out_ << '&' << callbackCancelName(program_, functionId_, expression);
            } else {
                out_ << "NULL";
            }
            out_ << ", &" << localValue(callback->resultStorage) << ")) {\n";
            out_ << indentation(depth + 1)
                 << "fdn_task_cancellation_leave(fdn_previous_cancellation);\n";
            out_ << indentation(depth + 1) << "fdn_frame_pop(&fdn_frame_current);\n";
            out_ << indentation(depth + 1) << "return FDN_TASK_PENDING;\n";
            out_ << indentation(depth) << "}\n";

            if (resultLocal.has_value()) {
                emitMoveAssignment(out_, program_, i32Type, localValue(*resultLocal),
                                   localValue(callback->resultStorage), depth);
                out_ << indentation(depth) << "(void)" << localValue(*resultLocal) << ";\n";
            } else {
                out_ << indentation(depth) << "(void)"
                     << localValue(callback->resultStorage) << ";\n";
            }
            return true;
        }
        const auto *wait =
            std::get_if<FirTaskWaitExpression>(&function_.expressions[expression].value);
        if (wait != nullptr) {
            const auto *task =
                std::get_if<FirMoveExpression>(&function_.expressions[wait->task].value);
            if (task == nullptr) {
                internalError("suspending task wait does not consume a local handle");
            }
            if (!resultLocal.has_value() && function_.expressions[expression].type != voidType) {
                internalError("standalone suspending task wait has a result");
            }

            const auto state = ++taskState_;
            out_ << indentation(depth) << "fdn_frame->fdn_state = " << state << ";\n";
            out_ << "fdn_task_state_" << state << ":\n";
            emitLocation(function_.expressions[expression].span, depth);
            out_ << indentation(depth) << "if (!fdn_task_poll_wait(&"
                 << localValue(task->local) << ", ";
            if (resultLocal.has_value()) {
                out_ << '&' << localValue(*resultLocal);
            } else {
                out_ << "NULL";
            }
            out_ << ")) {\n";
            out_ << indentation(depth + 1)
                 << "fdn_task_cancellation_leave(fdn_previous_cancellation);\n";
            out_ << indentation(depth + 1) << "fdn_frame_pop(&fdn_frame_current);\n";
            out_ << indentation(depth + 1) << "return FDN_TASK_PENDING;\n";
            out_ << indentation(depth) << "}\n";
            if (typeRequiresDrop(program_, function_.locals[task->local].type)) {
                out_ << indentation(depth) << localActive(task->local) << " = false;\n";
            }
            if (resultLocal.has_value()) {
                activateLocal(*resultLocal, depth);
                out_ << indentation(depth) << "(void)" << localValue(*resultLocal) << ";\n";
            }
            static_cast<void>(discarded);
            return true;
        }

        const auto *send =
            std::get_if<FirChannelSendExpression>(&function_.expressions[expression].value);
        const auto *receive =
            std::get_if<FirChannelReceiveExpression>(&function_.expressions[expression].value);
        if (send == nullptr && receive == nullptr) {
            return false;
        }

        const auto resultStorage =
            send != nullptr ? send->resultStorage : receive->resultStorage;
        const auto &resultType = function_.locals[resultStorage].type;
        if (resultType.kind != TypeKind::Enum || resultType.declaration >= program_.enums.size() ||
            program_.enums[resultType.declaration].variants.size() != 2 ||
            !program_.enums[resultType.declaration].variants[1].payload.has_value()) {
            internalError("channel operation has an invalid Result type");
        }
        const auto errorType =
            *program_.enums[resultType.declaration].variants[1].payload;
        if (errorType.kind != TypeKind::Enum || errorType.declaration >= program_.enums.size() ||
            program_.enums[errorType.declaration].variants.size() < 2) {
            internalError("channel operation has an invalid ChannelError type");
        }

        if (send != nullptr && send->value.has_value()) {
            if (!send->valueStorage.has_value()) {
                internalError("channel send is missing persistent value storage");
            }
            const auto value = emitExpression(*send->value, depth);
            if (!value.diverges) {
                emitMoveAssignment(out_, program_,
                                   function_.locals[*send->valueStorage].type,
                                   localValue(*send->valueStorage), value.value, depth);
                activateLocal(*send->valueStorage, depth);
            }
        }

        const auto state = ++taskState_;
        out_ << indentation(depth) << "fdn_frame->fdn_state = " << state << ";\n";
        out_ << "fdn_task_state_" << state << ":\n";
        emitLocation(function_.expressions[expression].span, depth);
        const auto status = nextTemporary();
        out_ << indentation(depth) << "fdn_channel_status " << status << " = ";
        if (send != nullptr) {
            out_ << "fdn_channel_poll_send(" << localValue(send->sender) << ", ";
            if (send->valueStorage.has_value()) {
                out_ << '&' << localValue(*send->valueStorage);
            } else {
                out_ << "NULL";
            }
        } else {
            out_ << "fdn_channel_poll_receive(" << localValue(receive->receiver) << ", ";
            if (program_.enums[resultType.declaration].variants[0].payload.has_value()) {
                out_ << '&' << localValue(resultStorage) << ".fdn_data."
                     << payloadName(0);
            } else {
                out_ << "NULL";
            }
        }
        out_ << ");\n";
        out_ << indentation(depth) << "if (" << status << " == FDN_CHANNEL_PENDING) {\n";
        out_ << indentation(depth + 1)
             << "fdn_task_cancellation_leave(fdn_previous_cancellation);\n";
        out_ << indentation(depth + 1) << "fdn_frame_pop(&fdn_frame_current);\n";
        out_ << indentation(depth + 1) << "return FDN_TASK_PENDING;\n";
        out_ << indentation(depth) << "}\n";

        if (send != nullptr && send->valueStorage.has_value()) {
            const auto storage = *send->valueStorage;
            if (typeRequiresDrop(program_, function_.locals[storage].type)) {
                out_ << indentation(depth) << "if (" << status
                     << " == FDN_CHANNEL_READY) {\n";
                out_ << indentation(depth + 1) << localActive(storage) << " = false;\n";
                out_ << indentation(depth) << "} else {\n";
                emitLocalDrop(storage, depth + 1);
                out_ << indentation(depth) << "}\n";
            }
        }

        out_ << indentation(depth) << "if (" << status << " == FDN_CHANNEL_READY) {\n";
        out_ << indentation(depth + 1) << localValue(resultStorage) << ".fdn_tag = "
             << enumTag(resultType.declaration, 0) << ";\n";
        out_ << indentation(depth) << "} else {\n";
        out_ << indentation(depth + 1) << localValue(resultStorage) << ".fdn_data."
             << payloadName(1) << ".fdn_tag = (" << status
             << " == FDN_CHANNEL_CLOSED ? " << enumTag(errorType.declaration, 0) << " : "
             << enumTag(errorType.declaration, 1) << ");\n";
        out_ << indentation(depth + 1) << localValue(resultStorage) << ".fdn_tag = "
             << enumTag(resultType.declaration, 1) << ";\n";
        out_ << indentation(depth) << "}\n";
        activateLocal(resultStorage, depth);

        if (resultLocal.has_value()) {
            emitMoveAssignment(out_, program_, resultType, localValue(*resultLocal),
                               localValue(resultStorage), depth);
            if (typeRequiresDrop(program_, resultType)) {
                out_ << indentation(depth) << localActive(resultStorage) << " = false;\n";
            }
            activateLocal(*resultLocal, depth);
            out_ << indentation(depth) << "(void)" << localValue(*resultLocal) << ";\n";
        } else if (discarded) {
            if (typeRequiresDrop(program_, resultType)) {
                emitLocalDrop(resultStorage, depth);
            } else {
                out_ << indentation(depth) << "(void)" << localValue(resultStorage) << ";\n";
            }
        } else if (letElse != nullptr || resultElse != nullptr) {
            emitChannelElse(resultStorage, resultType, letElse, resultElse, depth);
        } else {
            internalError("channel Result is neither bound nor discarded");
        }
        return true;
    }

    void emitChannelElse(FirLocalId resultStorage, const Type &resultType,
                         const FirLetElseStatement *letElse,
                         const FirResultElseStatement *resultElse, unsigned int depth) {
        const auto storage = localValue(resultStorage);
        const auto errorLocal = letElse != nullptr ? letElse->errorLocal : resultElse->errorLocal;
        const auto elseBlock = letElse != nullptr ? letElse->elseBlock : resultElse->elseBlock;
        const auto owned = typeRequiresDrop(program_, resultType);
        out_ << indentation(depth) << "if (" << storage << ".fdn_tag == "
             << enumTag(resultType.declaration, 1) << ") {\n";
        out_ << indentation(depth + 1) << localValue(errorLocal) << " = " << storage
             << ".fdn_data." << payloadName(1) << ";\n";
        if (owned) {
            out_ << indentation(depth + 1) << localActive(resultStorage) << " = false;\n";
        }
        activateLocal(errorLocal, depth + 1);
        out_ << indentation(depth + 1) << "(void)" << localValue(errorLocal) << ";\n";
        static_cast<void>(emitBlock(elseBlock, depth + 1));
        out_ << indentation(depth) << "}\n";
        if (resultElse != nullptr) {
            if (owned) {
                emitLocalDrop(resultStorage, depth);
            } else {
                out_ << indentation(depth) << "(void)" << storage << ";\n";
            }
            return;
        }
        out_ << indentation(depth) << localValue(letElse->local) << " = " << storage
             << ".fdn_data." << payloadName(0) << ";\n";
        if (owned) {
            out_ << indentation(depth) << localActive(resultStorage) << " = false;\n";
        }
        activateLocal(letElse->local, depth);
        out_ << indentation(depth) << "(void)" << localValue(letElse->local) << ";\n";
    }

    void emitSelectSendCleanup(const FirSelectStatement &selection,
                               std::optional<std::size_t> selected,
                               unsigned int depth) {
        for (std::size_t index = 0; index < selection.operations.size(); ++index) {
            const auto &arm = selection.operations[index];
            if (!arm.send || !arm.valueStorage.has_value()) {
                continue;
            }
            const auto storage = *arm.valueStorage;
            if (!typeRequiresDrop(program_, function_.locals[storage].type)) {
                continue;
            }
            if (selected.has_value() && *selected == index) {
                out_ << indentation(depth) << localActive(storage) << " = false;\n";
            } else {
                emitLocalDrop(storage, depth);
            }
        }
    }

    void emitSelect(const FirSelectStatement &selection, SourceSpan span,
                    unsigned int depth) {
        for (const auto &arm : selection.operations) {
            if (!arm.send || !arm.value.has_value()) {
                continue;
            }
            if (!arm.valueStorage.has_value()) {
                internalError("select send is missing persistent value storage");
            }
            const auto value = emitExpression(*arm.value, depth);
            if (!value.diverges) {
                emitMoveAssignment(out_, program_,
                                   function_.locals[*arm.valueStorage].type,
                                   localValue(*arm.valueStorage), value.value, depth);
                activateLocal(*arm.valueStorage, depth);
            }
        }

        std::optional<EmittedExpression> timeoutDuration;
        if (selection.timeout.has_value() &&
            selection.timeout->duration.has_value()) {
            timeoutDuration = emitExpression(*selection.timeout->duration, depth);
        }

        const auto now = nextTemporary();
        if (selection.timeout.has_value()) {
            out_ << indentation(depth) << "uint64_t " << now
                 << " = fdn_monotonic_nanoseconds();\n";
            out_ << indentation(depth) << localValue(selection.deadlineStorage) << " = ";
            if (timeoutDuration.has_value()) {
                out_ << timeoutDuration->value << " > UINT64_MAX - " << now
                     << " ? UINT64_MAX : " << now << " + "
                     << timeoutDuration->value << ";\n";
            } else if (selection.timeout->nanoseconds == UINT64_MAX) {
                out_ << "UINT64_MAX;\n";
            } else {
                out_ << "UINT64_C(" << selection.timeout->nanoseconds << ") > UINT64_MAX - "
                     << now << " ? UINT64_MAX : " << now << " + UINT64_C("
                     << selection.timeout->nanoseconds << ");\n";
            }
        } else {
            out_ << indentation(depth) << localValue(selection.deadlineStorage)
                 << " = UINT64_MAX;\n";
        }

        const auto state = ++taskState_;
        out_ << indentation(depth) << "fdn_frame->fdn_state = " << state << ";\n";
        out_ << "fdn_task_state_" << state << ":\n";
        emitLocation(span, depth);
        const auto cases = nextTemporary();
        out_ << indentation(depth) << "fdn_channel_select_case " << cases << '['
             << selection.operations.size() << "];\n";
        for (std::size_t index = 0; index < selection.operations.size(); ++index) {
            const auto &arm = selection.operations[index];
            out_ << indentation(depth) << cases << '[' << index << "].channel = "
                 << localValue(arm.endpoint) << ";\n";
            out_ << indentation(depth) << cases << '[' << index << "].kind = "
                 << (arm.send ? "FDN_CHANNEL_SELECT_SEND" : "FDN_CHANNEL_SELECT_RECEIVE")
                 << ";\n";
            out_ << indentation(depth) << cases << '[' << index << "].value = ";
            if (arm.send) {
                if (arm.valueStorage.has_value()) {
                    out_ << '&' << localValue(*arm.valueStorage);
                } else {
                    out_ << "NULL";
                }
            } else {
                const auto &resultType = function_.locals[arm.resultStorage].type;
                if (resultType.kind == TypeKind::Enum &&
                    resultType.declaration < program_.enums.size() &&
                    program_.enums[resultType.declaration].variants[0].payload.has_value()) {
                    out_ << '&' << localValue(arm.resultStorage) << ".fdn_data."
                         << payloadName(0);
                } else {
                    out_ << "NULL";
                }
            }
            out_ << ";\n";
        }
        const auto selected = nextTemporary();
        const auto status = nextTemporary();
        out_ << indentation(depth) << "size_t " << selected << " = SIZE_MAX;\n";
        out_ << indentation(depth) << "fdn_channel_status " << status
             << " = fdn_channel_poll_select(fdn_frame, " << cases << ", "
             << selection.operations.size() << ", "
             << localValue(selection.deadlineStorage) << ", &" << selected << ");\n";
        out_ << indentation(depth) << "if (" << status << " == FDN_CHANNEL_PENDING) {\n";
        out_ << indentation(depth + 1)
             << "fdn_task_cancellation_leave(fdn_previous_cancellation);\n";
        out_ << indentation(depth + 1) << "fdn_frame_pop(&fdn_frame_current);\n";
        out_ << indentation(depth + 1) << "return FDN_TASK_PENDING;\n";
        out_ << indentation(depth) << "}\n";

        out_ << indentation(depth) << "if (" << status << " == FDN_CHANNEL_TIMEOUT) {\n";
        emitSelectSendCleanup(selection, std::nullopt, depth + 1);
        if (selection.timeout.has_value()) {
            static_cast<void>(emitBlock(selection.timeout->body, depth + 1));
        } else {
            out_ << indentation(depth + 1)
                 << "fdn_panic_cstr(\"select reached an unavailable timeout\");\n";
        }
        out_ << indentation(depth) << "} else if (" << status
             << " != FDN_CHANNEL_READY) {\n";
        const auto &errorType = function_.locals[selection.errorLocal].type;
        out_ << indentation(depth + 1) << localValue(selection.errorLocal)
             << ".fdn_tag = (" << status << " == FDN_CHANNEL_CLOSED ? "
             << enumTag(errorType.declaration, 0) << " : "
             << enumTag(errorType.declaration, 1) << ");\n";
        emitSelectSendCleanup(selection, std::nullopt, depth + 1);
        static_cast<void>(emitBlock(selection.errorBlock, depth + 1));
        out_ << indentation(depth) << "} else {\n";
        out_ << indentation(depth + 1) << "switch (" << selected << ") {\n";
        for (std::size_t index = 0; index < selection.operations.size(); ++index) {
            const auto &arm = selection.operations[index];
            out_ << indentation(depth + 1) << "case " << index << ": {\n";
            if (arm.binding.has_value()) {
                const auto binding = *arm.binding;
                const auto payload = localValue(arm.resultStorage) + ".fdn_data." +
                                     payloadName(0);
                emitMoveAssignment(out_, program_, function_.locals[binding].type,
                                   localValue(binding), payload, depth + 2);
                activateLocal(binding, depth + 2);
            }
            emitSelectSendCleanup(selection, index, depth + 2);
            const auto exits = emitBlock(arm.body, depth + 2);
            if (!exits) {
                out_ << indentation(depth + 2) << "break;\n";
            }
            out_ << indentation(depth + 1) << "}\n";
        }
        out_ << indentation(depth + 1) << "default:\n";
        out_ << indentation(depth + 2) << "fdn_panic_cstr(\"invalid select branch\");\n";
        out_ << indentation(depth + 1) << "}\n";
        out_ << indentation(depth) << "}\n";
    }

    bool emitStatement(const FirStatement &statement, unsigned int depth) {
        if (const auto *variable = std::get_if<FirVariableStatement>(&statement.value)) {
            const auto initializer = emitExpression(variable->initializer, depth);
            if (initializer.diverges) {
                return true;
            }
            out_ << indentation(depth);
            if (!taskPoll_) {
                out_ << cType(function_.locals[variable->local].type) << ' ';
            }
            out_ << localValue(variable->local) << " = " << initializer.value << ";\n";
            activateLocal(variable->local, depth);
            out_ << indentation(depth) << "(void)" << localValue(variable->local)
                 << ";\n";
            return false;
        }
        if (const auto *binding = std::get_if<FirLetElseStatement>(&statement.value)) {
            const auto initializer = emitExpression(binding->initializer, depth);
            if (initializer.diverges) {
                return true;
            }
            const auto resultType = function_.expressions[binding->initializer].type;
            out_ << indentation(depth) << "if (" << initializer.value << ".fdn_tag == "
                 << enumTag(resultType.declaration, 1) << ") {\n";
            out_ << indentation(depth + 1);
            if (!taskPoll_) {
                out_ << cType(function_.locals[binding->errorLocal].type) << ' ';
            }
            out_ << localValue(binding->errorLocal) << " = " << initializer.value
                 << ".fdn_data." << payloadName(1) << ";\n";
            activateLocal(binding->errorLocal, depth + 1);
            out_ << indentation(depth + 1) << "(void)"
                 << localValue(binding->errorLocal) << ";\n";
            static_cast<void>(emitBlock(binding->elseBlock, depth + 1));
            out_ << indentation(depth) << "}\n";
            out_ << indentation(depth);
            if (!taskPoll_) {
                out_ << cType(function_.locals[binding->local].type) << ' ';
            }
            out_ << localValue(binding->local) << " = " << initializer.value
                 << ".fdn_data." << payloadName(0) << ";\n";
            activateLocal(binding->local, depth);
            out_ << indentation(depth) << "(void)" << localValue(binding->local) << ";\n";
            return false;
        }
        if (const auto *binding = std::get_if<FirResultElseStatement>(&statement.value)) {
            const auto initializer = emitExpression(binding->expression, depth);
            if (initializer.diverges) {
                return true;
            }
            const auto resultType = function_.expressions[binding->expression].type;
            out_ << indentation(depth) << "if (" << initializer.value << ".fdn_tag == "
                 << enumTag(resultType.declaration, 1) << ") {\n";
            out_ << indentation(depth + 1);
            if (!taskPoll_) {
                out_ << cType(function_.locals[binding->errorLocal].type) << ' ';
            }
            out_ << localValue(binding->errorLocal) << " = " << initializer.value
                 << ".fdn_data." << payloadName(1) << ";\n";
            activateLocal(binding->errorLocal, depth + 1);
            out_ << indentation(depth + 1) << "(void)"
                 << localValue(binding->errorLocal) << ";\n";
            static_cast<void>(emitBlock(binding->elseBlock, depth + 1));
            out_ << indentation(depth) << "}\n";
            return false;
        }
        if (const auto *destructure =
                std::get_if<FirStructDestructureStatement>(&statement.value)) {
            const auto initializer = emitExpression(destructure->initializer, depth);
            if (initializer.diverges) {
                return true;
            }
            const auto access = initializer.value + (destructure->owned ? "->" : ".");
            for (const auto &binding : destructure->bindings) {
                const auto &type = function_.locals[binding.local].type;
                const auto moved = emitMoveValue(type, access + fieldName(binding.field), depth);
                out_ << indentation(depth);
                if (!taskPoll_) {
                    out_ << cType(type) << ' ';
                }
                out_ << localValue(binding.local) << " = " << moved.value << ";\n";
                activateLocal(binding.local, depth);
                out_ << indentation(depth) << "(void)" << localValue(binding.local) << ";\n";
            }
            emitDropValue(out_, program_, function_.expressions[destructure->initializer].type,
                          initializer.value, depth);
            return false;
        }
        if (const auto *assignment = std::get_if<FirAssignmentStatement>(&statement.value)) {
            if (const auto bits = bitfieldWidth(assignment->target); bits != 0) {
                const auto type = function_.expressions[assignment->target].type;
                const auto compound = assignment->operation != FirAssignmentOperator::Assign;
                std::optional<EmittedExpression> first;
                if (!compound) {
                    first = emitExpression(assignment->value, depth);
                    if (first->diverges) {
                        return true;
                    }
                }
                const auto target = emitExpression(assignment->target, depth);
                if (target.diverges) {
                    return true;
                }
                const auto value = compound ? emitExpression(assignment->value, depth) : *first;
                if (value.diverges) {
                    return true;
                }
                auto result = value.value;
                if (assignment->operation != FirAssignmentOperator::Assign) {
                    const auto previous = nextTemporary();
                    out_ << indentation(depth) << cType(type) << ' ' << previous << " = "
                         << target.value << ";\n";
                    result = emitArithmetic(assignmentBinary(assignment->operation), type,
                                            previous, value.value, statement.span, depth);
                }
                emitBitfieldCheck(type, bits, result, statement.span, depth);
                out_ << indentation(depth) << target.value << " = " << result << ";\n";
                return false;
            }
            if (assignment->operation != FirAssignmentOperator::Assign) {
                const auto target = emitExpression(assignment->target, depth);
                if (target.diverges) {
                    return true;
                }
                const auto type = function_.expressions[assignment->target].type;
                const auto address = nextTemporary();
                out_ << indentation(depth) << cType(type) << " *" << address << " = &("
                     << target.value << ");\n";
                const auto value = emitExpression(assignment->value, depth);
                if (value.diverges) {
                    return true;
                }
                const auto result =
                    emitArithmetic(assignmentBinary(assignment->operation), type, "*" + address,
                                   value.value, statement.span, depth);
                if (type == stringType) {
                    emitDropValue(out_, program_, type, "*" + address, depth);
                }
                out_ << indentation(depth) << '*' << address << " = " << result << ";\n";
                dropInspectedTemporary(assignment->value, value, depth);
                return false;
            }
            const auto value = emitExpression(assignment->value, depth);
            if (value.diverges) {
                return true;
            }
            const auto target = emitExpression(assignment->target, depth);
            if (target.diverges) {
                return true;
            }
            const auto *targetLocal =
                std::get_if<FirLocalExpression>(&function_.expressions[assignment->target].value);
            if (taskPoll_ && targetLocal != nullptr) {
                emitLocalDrop(targetLocal->local, depth);
            } else {
                emitDropValue(out_, program_, function_.expressions[assignment->target].type,
                              target.value, depth);
            }
            out_ << indentation(depth) << target.value << " = " << value.value << ";\n";
            if (targetLocal != nullptr) {
                activateLocal(targetLocal->local, depth);
            }
            return false;
        }
        if (const auto *expression = std::get_if<FirExpressionStatement>(&statement.value)) {
            const auto value = emitExpression(expression->expression, depth);
            if (value.diverges) {
                return true;
            }
            if (!value.value.empty()) {
                out_ << indentation(depth) << "(void)" << value.value << ";\n";
            }
            return false;
        }
        if (const auto *discarded = std::get_if<FirDiscardStatement>(&statement.value)) {
            const auto value = emitExpression(discarded->expression, depth);
            if (value.diverges) {
                return true;
            }
            const auto &type = function_.expressions[discarded->expression].type;
            if (typeRequiresDrop(program_, type)) {
                emitDropValue(out_, program_, type, value.value, depth);
            } else if (!value.value.empty()) {
                out_ << indentation(depth) << "(void)" << value.value << ";\n";
            }
            return false;
        }
        if (const auto *returned = std::get_if<FirReturnStatement>(&statement.value)) {
            if (returned->value.has_value()) {
                const auto value = emitExpression(*returned->value, depth);
                if (value.diverges) {
                    return true;
                }
                auto result = value.value;
                if (!returned->drops.empty() || !matchCleanups_.empty()) {
                    result = nextTemporary();
                    out_ << indentation(depth)
                         << cType(function_.expressions[*returned->value].type) << ' ' << result
                         << " = " << value.value << ";\n";
                }
                emitDrops(returned->drops, depth);
                emitMatchDrops(0, depth);
                if (taskPoll_) {
                    emitMoveAssignment(out_, program_, function_.returnType,
                                       "fdn_frame->fdn_result", result, depth);
                    out_ << indentation(depth) << "fdn_frame->fdn_result_active = true;\n";
                    out_ << indentation(depth)
                         << "fdn_task_cancellation_leave(fdn_previous_cancellation);\n";
                    out_ << indentation(depth) << "fdn_frame_pop(&fdn_frame_current);\n";
                    out_ << indentation(depth) << "return FDN_TASK_READY;\n";
                    return true;
                }
                releaseCaptures(depth);
                if (!frameless_) {
                    out_ << indentation(depth) << "fdn_frame_pop(&fdn_frame_current);\n";
                }
                out_ << indentation(depth) << "return " << result << ";\n";
            } else {
                emitDrops(returned->drops, depth);
                emitMatchDrops(0, depth);
                if (taskPoll_) {
                    out_ << indentation(depth)
                         << "fdn_task_cancellation_leave(fdn_previous_cancellation);\n";
                    out_ << indentation(depth) << "fdn_frame_pop(&fdn_frame_current);\n";
                    out_ << indentation(depth) << "return FDN_TASK_READY;\n";
                    return true;
                }
                releaseCaptures(depth);
                if (!frameless_) {
                    out_ << indentation(depth) << "fdn_frame_pop(&fdn_frame_current);\n";
                }
                out_ << indentation(depth) << "return;\n";
            }
            return true;
        }
        if (const auto *jump = std::get_if<FirBreakStatement>(&statement.value)) {
            emitDrops(jump->drops, depth);
            emitMatchDrops(loopCleanupDepths_.back(), depth);
            out_ << indentation(depth) << "break;\n";
            return true;
        }
        if (const auto *jump = std::get_if<FirContinueStatement>(&statement.value)) {
            emitDrops(jump->drops, depth);
            emitMatchDrops(loopCleanupDepths_.back(), depth);
            out_ << indentation(depth) << "continue;\n";
            return true;
        }
        if (const auto *branch = std::get_if<FirIfStatement>(&statement.value)) {
            const auto condition = emitExpression(branch->condition, depth);
            if (condition.diverges) {
                return true;
            }
            out_ << indentation(depth) << "if (" << condition.value << ") {\n";
            const auto thenExits = emitBlock(branch->thenBlock, depth + 1);
            out_ << indentation(depth) << '}';
            auto elseExits = false;
            if (branch->elseBlock.has_value()) {
                out_ << " else {\n";
                elseExits = emitBlock(*branch->elseBlock, depth + 1);
                out_ << indentation(depth) << '}';
            }
            out_ << '\n';
            return branch->elseBlock.has_value() && thenExits && elseExits;
        }
        if (const auto *unsafe = std::get_if<FirUnsafeStatement>(&statement.value)) {
            out_ << indentation(depth) << "{\n";
            const auto exits = emitBlock(unsafe->body, depth + 1);
            out_ << indentation(depth) << "}\n";
            return exits;
        }

        if (const auto *loop = std::get_if<FirForStatement>(&statement.value)) {
            const auto sequence = emitExpression(loop->sequence, depth);
            if (sequence.diverges) {
                return true;
            }
            const auto &sequenceType = function_.locals[loop->sequenceStorage].type;
            out_ << indentation(depth);
            if (!taskPoll_) {
                out_ << cType(sequenceType) << ' ';
            }
            out_ << localValue(loop->sequenceStorage) << " = " << sequence.value << ";\n";
            activateLocal(loop->sequenceStorage, depth);

            if (!taskPoll_) {
                out_ << indentation(depth) << "size_t " << localValue(loop->index)
                     << ";\n";
            }
            if (loop->next.has_value()) {
                out_ << indentation(depth) << "for (" << localValue(loop->index)
                     << " = (size_t)0; ; " << localValue(loop->index)
                     << " = fdn_usize_add(" << localValue(loop->index)
                     << ", (size_t)1)) {\n";
                const auto next = emitExpression(*loop->next, depth + 1);
                if (next.diverges) {
                    out_ << indentation(depth) << "}\n";
                    return true;
                }
                const auto &optionType = function_.expressions[*loop->next].type;
                out_ << indentation(depth + 1) << "if (" << next.value << ".fdn_tag == "
                     << enumTag(optionType.declaration, 0) << ") {\n";
                emitDropValue(out_, program_, optionType, next.value, depth + 2);
                out_ << indentation(depth + 2) << "break;\n";
                out_ << indentation(depth + 1) << "}\n";
                out_ << indentation(depth + 1) << "if (" << next.value << ".fdn_tag != "
                     << enumTag(optionType.declaration, 1) << ") {\n";
                emitLocation(statement.span, depth + 2);
                out_ << indentation(depth + 2) << "fdn_invalid_enum_tag();\n";
                out_ << indentation(depth + 1) << "}\n";

                const auto &valueType = function_.locals[loop->value].type;
                const auto payload =
                    next.value + ".fdn_data." + payloadName(1);
                auto assignedValue = payload;
                if (typeRequiresDrop(program_, valueType)) {
                    assignedValue = emitMoveValue(valueType, payload, depth + 1).value;
                }
                out_ << indentation(depth + 1);
                if (!taskPoll_) {
                    out_ << cType(valueType) << ' ';
                }
                out_ << localValue(loop->value) << " = " << assignedValue << ";\n";
                activateLocal(loop->value, depth + 1);
                emitDropValue(out_, program_, optionType, next.value, depth + 1);
                out_ << indentation(depth + 1) << "(void)" << localValue(loop->value)
                     << ";\n";
                loopCleanupDepths_.push_back(matchCleanups_.size());
                static_cast<void>(emitBlock(loop->body, depth + 1));
                loopCleanupDepths_.pop_back();
                out_ << indentation(depth) << "}\n";
                if (loop->ownsSequence) {
                    emitLocalDrop(loop->sequenceStorage, depth);
                }
                emitCleanups(sequence, depth);
                return false;
            }
            out_ << indentation(depth) << "for (" << localValue(loop->index)
                 << " = (size_t)0; " << localValue(loop->index) << " < "
                 << localValue(loop->sequenceStorage) << ".fdn_length; "
                 << localValue(loop->index) << " = fdn_usize_add("
                 << localValue(loop->index) << ", (size_t)1)) {\n";

            const auto &valueType = function_.locals[loop->value].type;
            out_ << indentation(depth + 1);
            if (!taskPoll_) {
                out_ << cType(valueType) << ' ';
            }
            out_ << localValue(loop->value) << " = ";
            if (valueType.kind == TypeKind::View || valueType.kind == TypeKind::Edit) {
                out_ << '&';
            }
            out_ << localValue(loop->sequenceStorage) << ".fdn_data["
                 << localValue(loop->index) << "];\n";
            out_ << indentation(depth + 1) << "(void)" << localValue(loop->value) << ";\n";
            loopCleanupDepths_.push_back(matchCleanups_.size());
            static_cast<void>(emitBlock(loop->body, depth + 1));
            loopCleanupDepths_.pop_back();
            out_ << indentation(depth) << "}\n";
            emitCleanups(sequence, depth);
            return false;
        }

        const auto &loop = std::get<FirWhileStatement>(statement.value);
        out_ << indentation(depth) << "while (true) {\n";
        const auto condition = emitExpression(loop.condition, depth + 1);
        if (condition.diverges) {
            out_ << indentation(depth) << "}\n";
            return true;
        }
        out_ << indentation(depth + 1) << "if (!" << condition.value << ") {\n";
        out_ << indentation(depth + 2) << "break;\n";
        out_ << indentation(depth + 1) << "}\n";
        loopCleanupDepths_.push_back(matchCleanups_.size());
        static_cast<void>(emitBlock(loop.body, depth + 1));
        loopCleanupDepths_.pop_back();
        out_ << indentation(depth) << "}\n";
        return false;
    }

    std::string locationArguments(SourceSpan span) const {
        return ", &fdn_frame_current, " + std::to_string(span.line) + ", " +
               std::to_string(span.column);
    }

    std::uint8_t bitfieldWidth(FirExpressionId id) const {
        const auto *field = std::get_if<FirFieldExpression>(&function_.expressions[id].value);
        if (field == nullptr) {
            return 0;
        }
        auto base = function_.expressions[field->base].type;
        if ((base.kind == TypeKind::Own || base.kind == TypeKind::View ||
             base.kind == TypeKind::Edit) &&
            base.arguments.size() == 1) {
            base = base.arguments.front();
        }
        if (base.kind != TypeKind::Struct || base.declaration >= program_.structs.size() ||
            field->field >= program_.structs[base.declaration].fields.size()) {
            return 0;
        }
        return program_.structs[base.declaration].fields[field->field].bits;
    }

    void emitBitfieldCheck(const Type &type, std::uint8_t bits, const std::string &value,
                           SourceSpan span, unsigned int depth) {
        const auto width = bits;
        if (isSignedInteger(type)) {
            if (width >= 64) {
                return;
            }
            const auto limit = "(INT64_C(1) << " + std::to_string(width - 1) + ")";
            out_ << indentation(depth) << "if ((int64_t)(" << value << ") < -" << limit
                 << " || (int64_t)(" << value << ") > " << limit << " - 1) {\n";
        } else {
            if (width >= 64) {
                return;
            }
            out_ << indentation(depth) << "if ((uint64_t)(" << value << ") > (UINT64_C(1) << "
                 << static_cast<unsigned>(width) << ") - 1) {\n";
        }
        emitLocation(span, depth + 1);
        out_ << indentation(depth + 1)
             << "fdn_panic_cstr(\"arithmetic error: bitfield overflow\");\n";
        out_ << indentation(depth) << "}\n";
    }

    void emitLocation(SourceSpan span, unsigned int depth) {
        if (frameless_) {
            return;
        }
        out_ << indentation(depth) << "fdn_frame_location(&fdn_frame_current, " << span.line
             << ", " << span.column << ");\n";
    }

    void emitDrops(const std::vector<FirLocalId> &drops, unsigned int depth) {
        for (const auto local : drops) {
            emitLocalDrop(local, depth);
        }
    }

    void emitMatchDrops(std::size_t first, unsigned int depth) {
        for (auto index = matchCleanups_.size(); index > first; --index) {
            const auto &cleanup = matchCleanups_[index - 1];
            if (cleanup.local.has_value()) {
                emitLocalDrop(*cleanup.local, depth);
            } else {
                emitDropValue(out_, program_, cleanup.type, cleanup.value, depth);
            }
        }
    }

    std::string localValue(FirLocalId local) const {
        const auto &declaration = function_.locals[local];
        if (!declaration.capture) {
            return taskPoll_ ? "fdn_frame->fdn_local_" + std::to_string(local)
                             : localName(function_, local);
        }
        const auto field = "fdn_env_data->fdn_capture_" + std::to_string(local);
        if (declaration.captureMode == FirCaptureMode::View ||
            declaration.captureMode == FirCaptureMode::Edit) {
            return "(*" + field + ')';
        }
        return field;
    }

    std::string localActive(FirLocalId local) const {
        return "fdn_frame->fdn_local_" + std::to_string(local) + "_active";
    }

    void activateLocal(FirLocalId local, unsigned int depth) {
        if (taskPoll_ && typeRequiresDrop(program_, function_.locals[local].type)) {
            out_ << indentation(depth) << localActive(local) << " = true;\n";
        }
    }

    void emitLocalDrop(FirLocalId local, unsigned int depth) {
        const auto &type = function_.locals[local].type;
        if (!taskPoll_ || !typeRequiresDrop(program_, type)) {
            emitDropValue(out_, program_, type, localValue(local), depth);
            return;
        }
        out_ << indentation(depth) << "if (" << localActive(local) << ") {\n";
        emitDropValue(out_, program_, type, localValue(local), depth + 1);
        out_ << indentation(depth + 1) << localActive(local) << " = false;\n";
        out_ << indentation(depth) << "}\n";
    }

    void discardValue(const EmittedExpression &expression, unsigned int depth) {
        if (!expression.value.empty()) {
            out_ << indentation(depth) << "(void)" << expression.value << ";\n";
        }
    }

    void emitCleanups(const EmittedExpression &expression, unsigned int depth) {
        for (auto cleanup = expression.cleanups.rbegin();
             cleanup != expression.cleanups.rend(); ++cleanup) {
            emitDropValue(out_, program_, cleanup->type, cleanup->value, depth);
        }
    }

    bool isPlaceExpression(FirExpressionId id) const {
        const auto &expression = function_.expressions[id].value;
        if (std::holds_alternative<FirLocalExpression>(expression) ||
            std::holds_alternative<FirReadExpression>(expression)) {
            return true;
        }
        if (const auto *field = std::get_if<FirFieldExpression>(&expression)) {
            return isPlaceExpression(field->base);
        }
        if (const auto *index = std::get_if<FirIndexExpression>(&expression)) {
            return isPlaceExpression(index->base);
        }
        return false;
    }

    void dropInspectedTemporary(FirExpressionId id, const EmittedExpression &expression,
                                unsigned int depth) {
        emitCleanups(expression, depth);
        const auto &type = function_.expressions[id].type;
        if (!isPlaceExpression(id) && typeRequiresDrop(program_, type)) {
            emitDropValue(out_, program_, type, expression.value, depth);
        }
    }

    std::string nextTemporary() { return "fdn_tmp_" + std::to_string(temporary_++); }

    std::ostringstream &out_;
    const FirProgram &program_;
    const FirFunction &function_;
    FirFunctionId functionId_{};
    std::size_t temporary_{};
    std::size_t taskState_{};
    std::vector<MatchCleanup> matchCleanups_;
    std::vector<std::size_t> loopCleanupDepths_;
    bool taskPoll_{};
    bool frameless_{};
};

std::string cFieldDeclarator(const Type &type, const std::string &name, bool nativeArrays) {
    if (!nativeArrays || type.kind != TypeKind::Array) {
        return cType(type) + ' ' + name;
    }
    std::string dimensions;
    auto element = type;
    while (element.kind == TypeKind::Array && element.arguments.size() == 1) {
        dimensions += '[' + std::to_string(element.declaration) + ']';
        element = element.arguments.front();
    }
    return cType(element) + ' ' + name + dimensions;
}

std::vector<Type> layoutMemberTypes(const FirStruct &type) {
    std::vector<Type> result;
    result.reserve(type.fields.size() + 1);
    for (const auto &field : type.fields) {
        result.push_back(field.type);
    }
    if (type.flexible.has_value()) {
        result.push_back(type.flexible->element);
    }
    return result;
}

std::string flexibleOffset(const FirProgram &program, FirStructId id) {
    const auto &declaration = program.structs[id];
    const auto type = "struct fdn_struct_" + std::to_string(id);
    const auto last = fieldName(declaration.fields.size() - 1);
    const auto end = "(offsetof(" + type + ", " + last + ") + sizeof(((" + type + " *)0)->" +
                     last + "))";
    if (declaration.packed) {
        return end;
    }
    const auto alignment = "_Alignof(" + cType(declaration.flexible->element) + ")";
    return "((" + end + " + " + alignment + " - 1) / " + alignment + " * " + alignment + ")";
}

std::string fieldAlignment(const FirProgram &program, FirStructId id, std::size_t field,
                           bool nativeArrays) {
    const auto &declaration = program.structs[id];
    std::string result;
    if (declaration.fields[field].alignment != 0) {
        result += "FDN_ALIGNAS(" + std::to_string(declaration.fields[field].alignment) + ") ";
    }
    if (field != 0) {
        return result;
    }
    if (declaration.alignment != 0) {
        result += "FDN_ALIGNAS(" + std::to_string(declaration.alignment) + ") ";
    }
    if (declaration.flexible.has_value() && !nativeArrays && !declaration.packed) {
        result += "FDN_ALIGNAS(" + cType(declaration.flexible->element) + ") FDN_ALIGNAS(" +
                  cType(declaration.fields[field].type) + ") ";
    }
    return result;
}

void emitStructDefinition(std::ostringstream &out, const FirProgram &program, FirStructId id,
                          bool nativeArrays = false) {
    const auto &type = program.structs[id];
    auto aligned = false;
    for (std::size_t field = 0; field < type.fields.size(); ++field) {
        aligned = aligned || !fieldAlignment(program, id, field, nativeArrays).empty();
    }
    if (aligned) {
        out << "#if defined(_MSC_VER)\n#pragma warning(push)\n#pragma warning(disable : 4324 5273 5274)\n"
               "#endif\n";
    }
    if (type.packed) {
        out << "FDN_PACKED_BEGIN\n";
    }
    out << (type.cUnion ? "union" : "struct") << " fdn_struct_" << id << " {\n";
    if (type.dropFunction.has_value()) {
        out << "    bool fdn_drop_active;\n";
    }
    if (type.fields.empty()) {
        out << "    uint8_t fdn_unit;\n";
    }
    const auto publicNames = nativeArrays && type.cLayout;
    for (std::size_t field = 0; field < type.fields.size(); ++field) {
        const auto &declaration = type.fields[field];
        const auto alignment = fieldAlignment(program, id, field, nativeArrays);
        const auto exportedName = declaration.exported && declaration.name != fieldName(field);
        if (declaration.bits != 0) {
            out << "    FDN_BITFIELD " << cType(declaration.type) << ' '
                << (publicNames && exportedName ? declaration.name : fieldName(field)) << " : "
                << static_cast<unsigned>(declaration.bits) << ";\n";
        } else if (publicNames) {
            out << "    " << alignment
                << cFieldDeclarator(declaration.type,
                                    exportedName ? declaration.name : fieldName(field), true)
                << ";\n";
        } else if (exportedName && !type.cLayout) {
            out << "    " << alignment << "union {\n";
            out << "        " << cFieldDeclarator(declaration.type, fieldName(field), nativeArrays)
                << ";\n";
            out << "        "
                << cFieldDeclarator(declaration.type, declaration.name, nativeArrays) << ";\n";
            out << "    };\n";
        } else {
            out << "    " << alignment
                << cFieldDeclarator(declaration.type, fieldName(field), nativeArrays) << ";\n";
        }
    }
    if (type.flexible.has_value() && nativeArrays) {
        out << "    " << cType(type.flexible->element) << ' ' << type.flexible->name << "[];\n";
    }
    out << (type.packed ? "} FDN_PACKED;\nFDN_PACKED_END\n" : "};\n");
    if (aligned) {
        out << "#if defined(_MSC_VER)\n#pragma warning(pop)\n#endif\n";
    }
    out << '\n';
}

std::string cConstant(const FirProgram &program, const FirConstant &constant) {
    switch (constant.kind) {
    case FirConstantKind::Zero:
        return constant.type.kind == TypeKind::Struct || constant.type.kind == TypeKind::Array
                   ? "{0}"
                   : "0";
    case FirConstantKind::Integer:
        return integerConstant(FirIntegerExpression{constant.magnitude, constant.negative},
                               constant.type);
    case FirConstantKind::Floating:
        return constant.type == f32Type ? constant.text + 'f' : constant.text;
    case FirConstantKind::Boolean:
        return constant.boolean ? "true" : "false";
    case FirConstantKind::Null:
        return "NULL";
    case FirConstantKind::CString:
        return "(const uint8_t *)" + cString(constant.text);
    case FirConstantKind::Function:
        return "(" + cType(constant.type) + ")" + *program.functions[constant.function].cSymbol;
    case FirConstantKind::Array: {
        std::string result = "{ .fdn_data = { ";
        for (std::size_t index = 0; index < constant.elements.size(); ++index) {
            result += (index == 0 ? "" : ", ") + cConstant(program, constant.elements[index]);
        }
        return result + " } }";
    }
    case FirConstantKind::Struct: {
        std::string result = "{ ";
        auto first = true;
        for (std::size_t field = 0; field < constant.elements.size(); ++field) {
            if (constant.elements[field].kind == FirConstantKind::Zero) {
                continue;
            }
            result += (first ? "." : ", .") + fieldName(field) + " = " +
                      cConstant(program, constant.elements[field]);
            first = false;
        }
        return first ? "{0}" : result + " }";
    }
    }
    return "0";
}

void emitDataSymbols(std::ostringstream &out, const FirProgram &program) {
    for (const auto &symbol : program.dataSymbols) {
        if (symbol.kind == FirDataSymbolKind::Import) {
            out << "extern " << (symbol.threadLocal ? "FDN_DATA_THREAD_LOCAL " : "")
                << cType(symbol.type) << ' ' << symbol.cSymbol << ";\n";
            continue;
        }
        if (symbol.section.has_value()) {
            out << "FDN_DATA_SECTION(" << cString(*symbol.section) << ")\n";
        }
        out << (symbol.threadLocal ? "FDN_DATA_THREAD_LOCAL " : "") << "FDN_DATA_USED "
            << (symbol.kind == FirDataSymbolKind::Constant ? "const " : "") << cType(symbol.type)
            << ' ' << symbol.cSymbol << " = "
            << (symbol.initializer.has_value() ? cConstant(program, *symbol.initializer) : "{0}")
            << ";\n";
    }
    if (!program.dataSymbols.empty()) {
        out << '\n';
    }
}

void emitDataSymbolMacros(std::ostringstream &out, const FirProgram &program) {
    if (program.dataSymbols.empty()) {
        return;
    }
    out << "#if defined(_MSC_VER)\n"
           "#define FDN_DATA_THREAD_LOCAL __declspec(thread)\n"
           "#define FDN_DATA_USED\n"
           "#define FDN_DATA_SECTION(name) __pragma(section(name, read, write)) "
           "__declspec(allocate(name))\n"
           "#else\n"
           "#define FDN_DATA_THREAD_LOCAL _Thread_local\n"
           "#define FDN_DATA_USED __attribute__((used))\n"
           "#define FDN_DATA_SECTION(name) __attribute__((section(name)))\n"
           "#endif\n\n";
}

void emitEnumDefinition(std::ostringstream &out, const FirProgram &program, FirEnumId id) {
    out << "enum {\n";
    for (std::size_t variant = 0; variant < program.enums[id].variants.size(); ++variant) {
        out << "    " << enumTag(id, variant) << " = " << variant;
        out << (variant + 1 == program.enums[id].variants.size() ? "\n" : ",\n");
    }
    out << "};\n";
    out << "struct fdn_enum_" << id << " {\n";
    out << "    int32_t fdn_tag;\n";
    bool hasPayload = false;
    for (const auto &variant : program.enums[id].variants) {
        hasPayload = hasPayload || variant.payload.has_value();
    }
    if (hasPayload) {
        out << "    union {\n";
        for (std::size_t variant = 0; variant < program.enums[id].variants.size(); ++variant) {
            if (program.enums[id].variants[variant].payload.has_value()) {
                out << "        " << cType(*program.enums[id].variants[variant].payload) << ' '
                    << payloadName(variant) << ";\n";
            }
        }
        out << "    } fdn_data;\n";
    }
    out << "};\n\n";
}

void emitContractDefinition(std::ostringstream &out, const FirProgram &program,
                            FirContractId id) {
    out << "struct fdn_contract_" << id << "_vtable {\n";
    out << "    void (*fdn_drop)(void *);\n";
    for (std::size_t method = 0; method < program.contracts[id].methods.size(); ++method) {
        const auto &declaration = program.contracts[id].methods[method];
        out << "    " << cType(declaration.returnType) << " (*fdn_method_" << method
            << ")(void *";
        for (const auto &parameter : declaration.parameters) {
            out << ", " << cType(parameter);
        }
        out << ");\n";
    }
    out << "};\n";
    out << "struct fdn_contract_" << id << " {\n";
    out << "    void *fdn_data;\n";
    out << "    const struct fdn_contract_" << id << "_vtable *fdn_vtable;\n";
    out << "};\n\n";
}

void collectFunctionType(const Type &type, std::unordered_map<std::string, Type> &functions) {
    if (type.kind == TypeKind::Function) {
        functions.emplace(typeKey(type), type);
    }
    for (const auto &argument : type.arguments) {
        collectFunctionType(argument, functions);
    }
}

std::vector<Type> orderFunctionTypes(std::unordered_map<std::string, Type> found) {
    std::vector<Type> result;
    result.reserve(found.size());
    for (auto &[key, type] : found) {
        static_cast<void>(key);
        result.push_back(std::move(type));
    }
    std::sort(result.begin(), result.end(), [](const Type &left, const Type &right) {
        return typeKey(left) < typeKey(right);
    });
    std::unordered_map<std::string, std::size_t> indexes;
    for (std::size_t index{}; index < result.size(); ++index) {
        indexes.emplace(typeKey(result[index]), index);
    }
    std::vector<unsigned char> state(result.size());
    std::vector<Type> ordered;
    ordered.reserve(result.size());
    const auto visit = [&](const auto &self, std::size_t index) -> void {
        if (state[index] == 2) {
            return;
        }
        if (state[index] == 1) {
            internalError("recursive function type reached C emission");
        }
        state[index] = 1;
        std::set<std::size_t> dependencies;
        const auto collectDependencies = [&](const auto &collect, const Type &type) -> void {
            for (const auto &argument : type.arguments) {
                if (argument.kind == TypeKind::Function) {
                    const auto found = indexes.find(typeKey(argument));
                    if (found != indexes.end()) {
                        dependencies.insert(found->second);
                    }
                } else {
                    collect(collect, argument);
                }
            }
        };
        collectDependencies(collectDependencies, result[index]);
        for (const auto dependency : dependencies) {
            self(self, dependency);
        }
        state[index] = 2;
        ordered.push_back(result[index]);
    };
    for (std::size_t index{}; index < result.size(); ++index) {
        visit(visit, index);
    }
    return ordered;
}

std::vector<Type> collectFunctionTypes(const FirProgram &program) {
    std::unordered_map<std::string, Type> found;
    for (const auto &type : program.structs) {
        for (const auto &member : layoutMemberTypes(type)) {
            collectFunctionType(member, found);
        }
    }
    for (const auto &type : program.enums) {
        for (const auto &variant : type.variants) {
            if (variant.payload.has_value()) {
                collectFunctionType(*variant.payload, found);
            }
        }
    }
    for (const auto &function : program.functions) {
        collectFunctionType(function.returnType, found);
        for (const auto &local : function.locals) {
            collectFunctionType(local.type, found);
        }
        for (const auto &expression : function.expressions) {
            collectFunctionType(expression.type, found);
        }
    }
    return orderFunctionTypes(std::move(found));
}

void emitFunctionTypeDefinition(std::ostringstream &out, const Type &type) {
    if (type.arguments.empty()) {
        internalError("function type has no result");
    }
    if (isCFunction(type)) {
        out << "typedef " << cType(type.arguments.front()) << " (*" << cType(type) << ")(";
        if (type.arguments.size() == 1) {
            out << "void";
        } else {
            for (std::size_t index = 1; index < type.arguments.size(); ++index) {
                if (index != 1)
                    out << ", ";
                out << cType(type.arguments[index]);
            }
            if (isVariadicCFunction(type)) {
                out << ", ...";
            }
        }
        out << ");\n\n";
        return;
    }
    out << "struct " << cType(type) << " {\n";
    out << "    void *fdn_env;\n";
    out << "    " << cType(type.arguments.front()) << " (*fdn_call)(void *";
    for (std::size_t index = 1; index < type.arguments.size(); ++index) {
        out << ", " << cType(type.arguments[index]);
    }
    out << ");\n";
    out << "    void (*fdn_drop)(void *);\n";
    out << "};\n\n";
}

void emitClosureEnvironmentDefinition(std::ostringstream &out, const FirProgram &program,
                                      FirFunctionId id) {
    const auto &function = program.functions[id];
    if (!function.closure ||
        std::none_of(function.locals.begin(), function.locals.end(),
                     [](const FirLocal &local) { return local.capture; })) {
        return;
    }
    out << "struct " << closureEnvironmentName(program, id) << " {\n";
    for (std::size_t local = 0; local < function.locals.size(); ++local) {
        const auto &capture = function.locals[local];
        if (!capture.capture) {
            continue;
        }
        out << "    ";
        if (capture.captureMode == FirCaptureMode::View) {
            out << "const ";
        }
        out << cType(capture.type);
        if (capture.captureMode == FirCaptureMode::View ||
            capture.captureMode == FirCaptureMode::Edit) {
            out << " *";
        } else {
            out << ' ';
        }
        out << "fdn_capture_" << local << ";\n";
    }
    if (changesCaptures(function)) {
        out << "    unsigned char fdn_capture_guard;\n";
    }
    out << "};\n\n";
}

void emitClosureDrop(std::ostringstream &out, const FirProgram &program, FirFunctionId id) {
    const auto &function = program.functions[id];
    if (!function.closure ||
        std::none_of(function.locals.begin(), function.locals.end(),
                     [](const FirLocal &local) { return local.capture; })) {
        return;
    }
    const auto environment = closureEnvironmentName(program, id);
    out << "static void " << closureDropName(program, id) << "(void *fdn_raw) {\n";
    out << "    struct " << environment << " *fdn_env = (struct " << environment
        << " *)fdn_raw;\n";
    for (std::size_t local = function.locals.size(); local-- > 0;) {
        const auto &capture = function.locals[local];
        if (!capture.capture || capture.captureMode == FirCaptureMode::View ||
            capture.captureMode == FirCaptureMode::Edit) {
            continue;
        }
        emitDropValue(out, program, capture.type,
                      "fdn_env->fdn_capture_" + std::to_string(local), 1);
    }
    out << "    fdn_dealloc(fdn_env);\n";
    out << "}\n\n";
}

struct ContractUse {
    Type contract{invalidType};
    Type concrete{invalidType};
    std::vector<FirContractMethodTarget> methods;
};

std::string contractTargetData(const FirProgram &program, const ContractUse &use,
                               const FirContractMethodTarget &target) {
    auto data = std::string("fdn_data");
    auto type = use.concrete;
    for (const auto field : target.delegatePath) {
        if (type.kind != TypeKind::Struct || type.declaration >= program.structs.size() ||
            field >= program.structs[type.declaration].fields.size()) {
            internalError("contract delegation path is invalid");
        }
        data = "&((" + cType(type) + " *)" + data + ")->" + fieldName(field);
        type = program.structs[type.declaration].fields[field].type;
    }
    return data;
}

std::size_t contractMethodIndex(const FirContract &contract, std::string_view name) {
    for (std::size_t index = 0; index < contract.methods.size(); ++index) {
        if (contract.methods[index].name == name) {
            return index;
        }
    }
    internalError("default contract method is missing from the effective contract");
}

std::string defaultSelfVtableName(std::string_view table, std::size_t method) {
    return std::string(table) + "_m" + std::to_string(method) + "_self";
}

void emitDefaultSelfVtable(std::ostringstream &out, const FirProgram &program,
                           const ContractUse &use, const FirContractMethodTarget &target,
                           std::string_view table, std::size_t methodIndex) {
    if (target.defaultContract.kind != TypeKind::Contract ||
        target.defaultContract.declaration >= program.contracts.size()) {
        internalError("default method contract is invalid");
    }
    const auto &effective = program.contracts[use.contract.declaration];
    const auto &origin = program.contracts[target.defaultContract.declaration];
    const auto selfTable = defaultSelfVtableName(table, methodIndex);
    for (std::size_t method = 0; method < origin.methods.size(); ++method) {
        const auto &declaration = origin.methods[method];
        const auto effectiveMethod = contractMethodIndex(effective, declaration.name);
        out << "static " << cType(declaration.returnType) << ' ' << selfTable << "_m" << method
            << "(void *fdn_data";
        for (std::size_t parameter = 0; parameter < declaration.parameters.size(); ++parameter) {
            out << ", " << cType(declaration.parameters[parameter]) << " fdn_arg_" << parameter;
        }
        out << ") {\n    ";
        if (declaration.returnType != voidType) {
            out << "return ";
        }
        out << table << "_m" << effectiveMethod << "(fdn_data";
        for (std::size_t parameter = 0; parameter < declaration.parameters.size(); ++parameter) {
            out << ", fdn_arg_" << parameter;
        }
        out << ");\n}\n";
    }
    out << "static const struct fdn_contract_" << target.defaultContract.declaration
        << "_vtable " << selfTable << " = {\n";
    out << "    " << table << "_drop";
    out << (origin.methods.empty() ? "\n" : ",\n");
    for (std::size_t method = 0; method < origin.methods.size(); ++method) {
        out << "    " << selfTable << "_m" << method;
        out << (method + 1 == origin.methods.size() ? "\n" : ",\n");
    }
    out << "};\n";
}

std::vector<ContractUse> collectContractUses(const FirProgram &program) {
    std::vector<ContractUse> uses;
    std::unordered_map<std::string, std::size_t> found;
    for (const auto &function : program.functions) {
        for (const auto &expression : function.expressions) {
            const auto *contract = std::get_if<FirContractExpression>(&expression.value);
            if (contract == nullptr) {
                continue;
            }
            const auto key = typeKey(contract->contractType) + ':' +
                             typeKey(contract->concreteType);
            if (found.emplace(key, uses.size()).second) {
                uses.push_back(
                    {contract->contractType, contract->concreteType, contract->methods});
            }
        }
    }
    return uses;
}

void emitContractAdapters(std::ostringstream &out, const FirProgram &program,
                          const ContractUse &use) {
    const auto &contract = program.contracts[use.contract.declaration];
    if (use.methods.size() != contract.methods.size()) {
        internalError("contract adapter method count mismatch");
    }
    const auto table = vtableName(use.contract, use.concrete);
    out << "static void " << table << "_drop(void *fdn_data) {\n";
    out << "    if (fdn_data == NULL) {\n";
    out << "        return;\n";
    out << "    }\n";
    if (typeRequiresDrop(program, use.concrete)) {
        out << "    " << dropName(use.concrete) << "((" << cType(use.concrete)
            << " *)fdn_data);\n";
    }
    out << "    fdn_dealloc(fdn_data);\n";
    out << "}\n";
    for (std::size_t method = 0; method < contract.methods.size(); ++method) {
        const auto &declaration = contract.methods[method];
        out << "static " << cType(declaration.returnType) << ' ' << table << "_m" << method
            << "(void *fdn_data";
        for (std::size_t parameter = 0; parameter < declaration.parameters.size(); ++parameter) {
            out << ", " << cType(declaration.parameters[parameter]) << " fdn_arg_" << parameter;
        }
        out << ");\n";
    }
    for (std::size_t method = 0; method < contract.methods.size(); ++method) {
        const auto &declaration = contract.methods[method];
        const auto &target = use.methods[method];
        const auto implementation = target.function;
        if (implementation >= program.functions.size() ||
            program.functions[implementation].parameters.empty()) {
            internalError("contract adapter implementation is invalid");
        }
        const auto &function = program.functions[implementation];
        const auto adapter = table + "_m" + std::to_string(method);
        if (target.contractDefault) {
            emitDefaultSelfVtable(out, program, use, target, table, method);
        }
        out << "static " << cType(declaration.returnType) << ' ' << adapter
            << "(void *fdn_data";
        for (std::size_t parameter = 0; parameter < declaration.parameters.size(); ++parameter) {
            out << ", " << cType(declaration.parameters[parameter]) << " fdn_arg_" << parameter;
        }
        out << ") {\n";
        if (target.contractDefault) {
            out << "    struct fdn_contract_" << target.defaultContract.declaration
                << " fdn_self = {fdn_data, &" << defaultSelfVtableName(table, method)
                << "};\n";
            out << "    ";
            if (declaration.returnType != voidType && !function.diverges) {
                out << "return ";
            }
            out << functionName(program, implementation) << "(fdn_self";
        } else {
            out << "    ";
            if (declaration.returnType != voidType && !function.diverges) {
                out << "return ";
            }
            out << functionName(program, implementation) << "(("
                << cType(function.locals[function.parameters.front()].type) << ")"
                << contractTargetData(program, use, target);
        }
        for (std::size_t parameter = 0; parameter < declaration.parameters.size(); ++parameter) {
            out << ", fdn_arg_" << parameter;
        }
        out << ");\n";
        out << "}\n";
    }
    out << "static const struct fdn_contract_" << use.contract.declaration << "_vtable "
        << table << " = {\n";
    out << "    " << table << "_drop";
    out << (contract.methods.empty() ? "\n" : ",\n");
    for (std::size_t method = 0; method < contract.methods.size(); ++method) {
        out << "    " << table << "_m" << method;
        out << (method + 1 == contract.methods.size() ? "\n" : ",\n");
    }
    out << "};\n\n";
}

void collectSequenceType(const Type &type, std::unordered_map<std::string, Type> &arrays,
                         std::unordered_map<std::string, Type> &slices) {
    if (type.kind == TypeKind::Array) {
        arrays.emplace(typeKey(type), type);
    }
    if ((type.kind == TypeKind::View || type.kind == TypeKind::Edit) &&
        type.arguments.size() == 1 && type.arguments.front().kind == TypeKind::Slice) {
        slices.emplace(typeKey(type), type);
    }
    for (const auto &argument : type.arguments) {
        collectSequenceType(argument, arrays, slices);
    }
}

void collectSequenceTypes(const FirProgram &program, std::vector<Type> &arrays,
                          std::vector<Type> &slices) {
    std::unordered_map<std::string, Type> arrayTypes;
    std::unordered_map<std::string, Type> sliceTypes;
    for (const auto &type : program.structs) {
        for (const auto &member : layoutMemberTypes(type)) {
            collectSequenceType(member, arrayTypes, sliceTypes);
        }
    }
    for (const auto &type : program.enums) {
        for (const auto &variant : type.variants) {
            if (variant.payload.has_value()) {
                collectSequenceType(*variant.payload, arrayTypes, sliceTypes);
            }
        }
    }
    for (const auto &type : program.contracts) {
        for (const auto &method : type.methods) {
            collectSequenceType(method.returnType, arrayTypes, sliceTypes);
            for (const auto &parameter : method.parameters) {
                collectSequenceType(parameter, arrayTypes, sliceTypes);
            }
        }
    }
    for (const auto &function : program.functions) {
        collectSequenceType(function.returnType, arrayTypes, sliceTypes);
        for (const auto &local : function.locals) {
            collectSequenceType(local.type, arrayTypes, sliceTypes);
        }
        for (const auto &expression : function.expressions) {
            collectSequenceType(expression.type, arrayTypes, sliceTypes);
        }
    }
    for (auto &[key, type] : arrayTypes) {
        static_cast<void>(key);
        arrays.push_back(std::move(type));
    }
    for (auto &[key, type] : sliceTypes) {
        static_cast<void>(key);
        slices.push_back(std::move(type));
    }
    const auto byKey = [](const Type &left, const Type &right) {
        return typeKey(left) < typeKey(right);
    };
    std::sort(arrays.begin(), arrays.end(), byKey);
    std::sort(slices.begin(), slices.end(), byKey);
}

void emitArrayDefinition(std::ostringstream &out, const Type &type) {
    out << "struct " << arrayName(type) << " {\n";
    out << "    " << cType(type.arguments.front()) << " fdn_data["
        << (type.declaration == 0 ? 1 : type.declaration) << "];\n";
    out << "};\n\n";
}

void emitSliceDefinition(std::ostringstream &out, const Type &type) {
    const auto &slice = type.arguments.front();
    const auto &element = slice.arguments.front();
    out << "typedef struct " << sliceName(type) << " {\n";
    out << "    ";
    if (type.kind == TypeKind::View) {
        out << "const ";
    }
    out << cType(element) << " *fdn_data;\n";
    out << "    size_t fdn_length;\n";
    out << "} " << sliceName(type) << ";\n\n";
}

void emitOwnershipPrototypes(std::ostringstream &out, const FirProgram &program,
                             const std::vector<Type> &arrays) {
    for (const auto &type : arrays) {
        if (!typeRequiresDrop(program, type)) {
            continue;
        }
        out << "static inline FDN_MAYBE_UNUSED void " << dropName(type) << '(' << cType(type)
            << " *value);\n";
        out << "static inline FDN_MAYBE_UNUSED " << cType(type) << ' ' << moveName(type) << '('
            << cType(type) << " *value);\n";
    }
    for (std::size_t id = 0; id < program.structs.size(); ++id) {
        const Type type{TypeKind::Struct, id};
        if (!typeRequiresDrop(program, type)) {
            continue;
        }
        out << "static inline FDN_MAYBE_UNUSED void " << dropName(type) << '(' << cType(type)
            << " *value);\n";
        out << "static inline FDN_MAYBE_UNUSED " << cType(type) << ' ' << moveName(type) << '('
            << cType(type)
            << " *value);\n";
    }
    for (std::size_t id = 0; id < program.enums.size(); ++id) {
        const Type type{TypeKind::Enum, id};
        if (!typeRequiresDrop(program, type)) {
            continue;
        }
        out << "static inline FDN_MAYBE_UNUSED void " << dropName(type) << '(' << cType(type)
            << " *value);\n";
        out << "static inline FDN_MAYBE_UNUSED " << cType(type) << ' ' << moveName(type) << '('
            << cType(type)
            << " *value);\n";
    }
    out << '\n';
}

void emitArrayOwnership(std::ostringstream &out, const FirProgram &program, const Type &type) {
    if (!typeRequiresDrop(program, type)) {
        return;
    }
    const auto &element = type.arguments.front();
    out << "static inline FDN_MAYBE_UNUSED void " << dropName(type) << '(' << cType(type)
        << " *value) {\n";
    if (type.declaration != 0) {
        out << "    for (size_t fdn_index = " << type.declaration
            << "; fdn_index-- > 0;) {\n";
        emitDropValue(out, program, element, "value->fdn_data[fdn_index]", 2);
        out << "    }\n";
    } else {
        out << "    (void)value;\n";
    }
    out << "}\n\n";

    out << "static inline FDN_MAYBE_UNUSED " << cType(type) << ' ' << moveName(type) << '('
        << cType(type) << " *value) {\n";
    out << "    " << cType(type) << " result = {0};\n";
    if (type.declaration != 0) {
        out << "    for (size_t fdn_index = 0; fdn_index < " << type.declaration
            << "; ++fdn_index) {\n";
        emitMoveAssignment(out, program, element, "result.fdn_data[fdn_index]",
                           "value->fdn_data[fdn_index]", 2);
        out << "    }\n";
    } else {
        out << "    (void)value;\n";
    }
    out << "    return result;\n";
    out << "}\n\n";
}

void emitStructOwnership(std::ostringstream &out, const FirProgram &program, FirStructId id) {
    const Type type{TypeKind::Struct, id};
    if (!typeRequiresDrop(program, type)) {
        return;
    }

    out << "static inline FDN_MAYBE_UNUSED void " << dropName(type) << '(' << cType(type)
        << " *value) {\n";
    if (program.structs[id].dropFunction.has_value()) {
        out << "    if (!value->fdn_drop_active) {\n";
        out << "        return;\n";
        out << "    }\n";
        out << "    value->fdn_drop_active = false;\n";
        out << "    " << functionName(program, *program.structs[id].dropFunction)
            << "(value);\n";
        out << "    value->fdn_drop_active = false;\n";
    }
    for (std::size_t field = program.structs[id].fields.size(); field-- > 0;) {
        emitDropValue(out, program, program.structs[id].fields[field].type,
                      "value->" + fieldName(field), 1);
    }
    out << "}\n\n";

    out << "static inline FDN_MAYBE_UNUSED " << cType(type) << ' ' << moveName(type) << '('
        << cType(type)
        << " *value) {\n";
    out << "    " << cType(type) << " result = {0};\n";
    if (program.structs[id].dropFunction.has_value()) {
        out << "    result.fdn_drop_active = value->fdn_drop_active;\n";
        out << "    value->fdn_drop_active = false;\n";
    }
    for (std::size_t field = 0; field < program.structs[id].fields.size(); ++field) {
        emitMoveAssignment(out, program, program.structs[id].fields[field].type,
                           "result." + fieldName(field), "value->" + fieldName(field), 1);
    }
    out << "    return result;\n";
    out << "}\n\n";
}

void emitEnumOwnership(std::ostringstream &out, const FirProgram &program, FirEnumId id) {
    const Type type{TypeKind::Enum, id};
    if (!typeRequiresDrop(program, type)) {
        return;
    }

    out << "static inline FDN_MAYBE_UNUSED void " << dropName(type) << '(' << cType(type)
        << " *value) {\n";
    out << "    switch (value->fdn_tag) {\n";
    for (std::size_t variant = 0; variant < program.enums[id].variants.size(); ++variant) {
        out << "    case " << enumTag(id, variant) << ":\n";
        const auto &payload = program.enums[id].variants[variant].payload;
        if (payload.has_value() && typeRequiresDrop(program, *payload)) {
            emitDropValue(out, program, *payload,
                          "value->fdn_data." + payloadName(variant), 2);
        }
        out << "        break;\n";
    }
    out << "    default:\n";
    out << "        fdn_invalid_enum_tag();\n";
    out << "    }\n";
    out << "}\n\n";

    out << "static inline FDN_MAYBE_UNUSED " << cType(type) << ' ' << moveName(type) << '('
        << cType(type)
        << " *value) {\n";
    out << "    " << cType(type) << " result = {0};\n";
    out << "    result.fdn_tag = value->fdn_tag;\n";
    out << "    switch (value->fdn_tag) {\n";
    for (std::size_t variant = 0; variant < program.enums[id].variants.size(); ++variant) {
        out << "    case " << enumTag(id, variant) << ":\n";
        const auto &payload = program.enums[id].variants[variant].payload;
        if (payload.has_value()) {
            emitMoveAssignment(out, program, *payload,
                               "result.fdn_data." + payloadName(variant),
                               "value->fdn_data." + payloadName(variant), 2);
        }
        out << "        break;\n";
    }
    out << "    default:\n";
    out << "        fdn_invalid_enum_tag();\n";
    out << "    }\n";
    out << "    return result;\n";
    out << "}\n\n";
}

void emitOwnershipDefinitions(std::ostringstream &out, const FirProgram &program,
                              const std::vector<Type> &arrays) {
    for (const auto &type : arrays) {
        emitArrayOwnership(out, program, type);
    }
    for (std::size_t id = 0; id < program.structs.size(); ++id) {
        emitStructOwnership(out, program, id);
    }
    for (std::size_t id = 0; id < program.enums.size(); ++id) {
        emitEnumOwnership(out, program, id);
    }
}

std::vector<Type> collectChannelPayloadTypes(const FirProgram &program) {
    std::map<std::string, Type> found;
    for (const auto &function : program.functions) {
        for (const auto &expression : function.expressions) {
            const auto *channel = std::get_if<FirChannelExpression>(&expression.value);
            if (channel != nullptr && channel->payload != voidType &&
                typeRequiresDrop(program, channel->payload)) {
                found.emplace(cTypeTag(channel->payload), channel->payload);
            }
        }
    }
    std::vector<Type> result;
    result.reserve(found.size());
    for (const auto &[key, type] : found) {
        static_cast<void>(key);
        result.push_back(type);
    }
    return result;
}

void emitChannelPayloadDrops(std::ostringstream &out, const FirProgram &program,
                             const std::vector<Type> &payloads) {
    for (const auto &payload : payloads) {
        out << "static FDN_MAYBE_UNUSED void " << channelDropName(payload)
            << "(void *fdn_value) {\n";
        out << "    " << cType(payload) << " *fdn_payload = fdn_value;\n";
        emitDropValue(out, program, payload, "*fdn_payload", 1);
        out << "}\n\n";
    }
}

std::optional<std::size_t>
typeNode(const FirProgram &program, const Type &type,
         const std::unordered_map<std::string, std::size_t> &arrayNodes) {
    if (type.kind == TypeKind::Struct) {
        return type.declaration;
    }
    if (type.kind == TypeKind::Enum) {
        return program.structs.size() + type.declaration;
    }
    if (type.kind == TypeKind::Array) {
        const auto found = arrayNodes.find(typeKey(type));
        return found == arrayNodes.end() ? std::nullopt : std::optional<std::size_t>{found->second};
    }
    return std::nullopt;
}

void emitSignature(std::ostringstream &out, const FirProgram &program, FirFunctionId id) {
    const auto &function = program.functions[id];
    if (id == program.main && !function.testName.has_value()) {
        out << "static int32_t " << functionName(program, id) << '(';
        if (function.parameters.empty()) {
            out << "void";
        } else {
            for (std::size_t index = 0; index < function.parameters.size(); ++index) {
                if (index != 0) {
                    out << ", ";
                }
                const auto local = function.parameters[index];
                out << cType(function.locals[local].type) << ' '
                    << localName(function, local);
            }
        }
        out << ')';
        return;
    }

    if (function.closure) {
        out << cType(function.returnType) << ' ' << functionName(program, id)
            << "(void *fdn_env";
        for (const auto parameter : function.parameters) {
            out << ", " << cType(function.locals[parameter].type) << ' '
                << localName(function, parameter);
        }
        out << ')';
        return;
    }

    if (function.diverges) {
        out << "_Noreturn void ";
    } else {
        out << cType(function.returnType) << ' ';
    }
    out << functionName(program, id) << '(';
    if (function.parameters.empty()) {
        out << "void";
    } else {
        for (std::size_t index = 0; index < function.parameters.size(); ++index) {
            if (index != 0) {
                out << ", ";
            }
            const auto local = function.parameters[index];
            out << cType(function.locals[local].type) << ' ' << localName(function, local);
        }
    }
    out << ')';
}

std::size_t taskSuspensionCount(const FirFunction &function) {
    const auto expressions = static_cast<std::size_t>(
        std::count_if(function.expressions.begin(), function.expressions.end(),
                      [](const FirExpression &expression) {
                          return std::holds_alternative<FirTaskWaitExpression>(expression.value) ||
                                 std::holds_alternative<FirBlockingCallExpression>(
                                     expression.value) ||
                                 std::holds_alternative<FirCallbackCallExpression>(
                                     expression.value) ||
                                 std::holds_alternative<FirChannelSendExpression>(
                                     expression.value) ||
                                 std::holds_alternative<FirChannelReceiveExpression>(
                                     expression.value);
                      }));
    const auto selections = static_cast<std::size_t>(
        std::count_if(function.statements.begin(), function.statements.end(),
                      [](const FirStatement &statement) {
                          return std::holds_alternative<FirSelectStatement>(statement.value);
                      }));
    return expressions + selections;
}

void emitTaskFrameDefinition(std::ostringstream &out, const FirProgram &program,
                             FirFunctionId id) {
    const auto &function = program.functions[id];
    if (!function.task) {
        return;
    }
    const auto frame = taskFrameName(program, id);
    const auto suspensions = taskSuspensionCount(function);
    out << "struct " << frame << " {\n";
    for (std::size_t index = 0; index < function.parameters.size(); ++index) {
        const auto local = function.parameters[index];
        out << "    " << cType(function.locals[local].type) << " fdn_arg_" << index << ";\n";
    }
    if (function.returnType != voidType) {
        out << "    " << cType(function.returnType) << " fdn_result;\n";
        out << "    bool fdn_result_active;\n";
    }
    out << "    bool fdn_arguments_active;\n";
    if (suspensions != 0) {
        out << "    uint32_t fdn_state;\n";
        for (std::size_t local = 0; local < function.locals.size(); ++local) {
            out << "    " << cType(function.locals[local].type) << " fdn_local_" << local
                << ";\n";
            if (typeRequiresDrop(program, function.locals[local].type)) {
                out << "    bool fdn_local_" << local << "_active;\n";
            }
        }
        for (std::size_t expression = 0; expression < function.expressions.size();
             ++expression) {
            if (std::holds_alternative<FirBlockingCallExpression>(
                    function.expressions[expression].value)) {
                out << "    fdn_blocking_job *" << blockingJobName(expression) << ";\n";
            }
            if (std::holds_alternative<FirCallbackCallExpression>(
                    function.expressions[expression].value)) {
                out << "    fdn_reactor_operation *" << callbackOperationName(expression)
                    << ";\n";
            }
        }
    }
    out << "};\n\n";
}

void emitBlockingWorkDefinitions(std::ostringstream &out, const FirProgram &program,
                                 FirFunctionId id, std::string_view sourcePath) {
    const auto &function = program.functions[id];
    if (!function.task) {
        return;
    }
    for (std::size_t expressionId = 0; expressionId < function.expressions.size();
         ++expressionId) {
        const auto *blocking = std::get_if<FirBlockingCallExpression>(
            &function.expressions[expressionId].value);
        if (blocking == nullptr) {
            continue;
        }
        if (blocking->function >= program.functions.size() ||
            !program.functions[blocking->function].blocking) {
            internalError("blocking call has an invalid target");
        }
        const auto &target = program.functions[blocking->function];
        if (blocking->arguments.size() != blocking->argumentStorages.size() ||
            blocking->argumentStorages.size() != target.parameters.size()) {
            internalError("blocking call has invalid argument storage");
        }
        out << "static void " << blockingWorkName(program, id, expressionId)
            << "(void *fdn_raw) {\n";
        out << "    struct " << taskFrameName(program, id) << " *fdn_frame = (struct "
            << taskFrameName(program, id) << " *)fdn_raw;\n";
        out << "    struct fdn_frame fdn_frame_current;\n";
        const auto traceSource = function.sourcePath.empty()
                                     ? sourcePath
                                     : std::string_view(function.sourcePath);
        const auto framePackage = function.packageName.empty()
                                      ? std::string_view("main")
                                      : std::string_view(function.packageName);
        const auto &expression = function.expressions[expressionId];
        out << "    fdn_frame_push(&fdn_frame_current, " << cString(framePackage) << ", "
            << cString(traceFunctionName(function)) << ", " << cString(traceSource) << ", "
            << expression.span.line << ", " << expression.span.column << ");\n";
        out << "    ";
        if (blocking->resultStorage.has_value()) {
            out << "fdn_frame->fdn_local_" << *blocking->resultStorage << " = ";
        }
        out << functionName(program, blocking->function) << '(';
        for (std::size_t index = 0; index < blocking->argumentStorages.size(); ++index) {
            if (index != 0) {
                out << ", ";
            }
            out << "fdn_frame->fdn_local_" << blocking->argumentStorages[index];
        }
        out << ");\n";
        if (blocking->resultStorage.has_value() &&
            typeRequiresDrop(program, function.locals[*blocking->resultStorage].type)) {
            out << "    fdn_frame->fdn_local_" << *blocking->resultStorage
                << "_active = true;\n";
        }
        out << "    fdn_frame_pop(&fdn_frame_current);\n";
        out << "}\n\n";
    }
}

void emitCallbackStartParameters(std::ostringstream &out, const FirFunction &function,
                                 bool includeNames) {
    for (std::size_t index = 0; index < function.parameters.size(); ++index) {
        if (index != 0) {
            out << ", ";
        }
        const auto local = function.parameters[index];
        out << cType(function.locals[local].type);
        if (includeNames) {
            out << " fdn_arg_" << index;
        }
    }
    if (!function.parameters.empty()) {
        out << ", ";
    }
    out << "fdn_reactor_operation *";
    if (includeNames) {
        out << "fdn_operation";
    }
}

void emitCallbackStartSignature(std::ostringstream &out, const FirFunction &function,
                                bool includeNames) {
    out << "void " << *function.cSymbol << '(';
    emitCallbackStartParameters(out, function, includeNames);
    out << ')';
}

void emitCallbackCancelSignature(std::ostringstream &out, std::string_view symbol,
                                 bool includeNames) {
    out << "void " << symbol << "(fdn_reactor_operation *";
    if (includeNames) {
        out << "fdn_operation";
    }
    out << ')';
}

void emitCallbackWorkDefinitions(std::ostringstream &out, const FirProgram &program,
                                 FirFunctionId id, std::string_view sourcePath) {
    const auto &function = program.functions[id];
    if (!function.task) {
        return;
    }
    for (std::size_t expressionId = 0; expressionId < function.expressions.size();
         ++expressionId) {
        const auto *callback = std::get_if<FirCallbackCallExpression>(
            &function.expressions[expressionId].value);
        if (callback == nullptr) {
            continue;
        }
        if (callback->function >= program.functions.size() ||
            !program.functions[callback->function].callback) {
            internalError("callback call has an invalid target");
        }
        const auto &target = program.functions[callback->function];
        if (!target.cSymbol.has_value() ||
            callback->arguments.size() != callback->argumentStorages.size() ||
            callback->argumentStorages.size() != target.parameters.size()) {
            internalError("callback call has invalid argument storage");
        }
        const auto frame = taskFrameName(program, id);
        const auto &expression = function.expressions[expressionId];
        const auto traceSource = function.sourcePath.empty()
                                     ? sourcePath
                                     : std::string_view(function.sourcePath);

        out << "static void " << callbackStartName(program, id, expressionId)
            << "(void *fdn_raw, fdn_reactor_operation *fdn_operation) {\n";
        out << "    struct " << frame << " *fdn_frame = (struct " << frame
            << " *)fdn_raw;\n";
        out << "    struct fdn_frame fdn_frame_current;\n";
        out << "    fdn_frame_push_native(&fdn_frame_current, "
            << cString(*target.cSymbol) << ", " << cString(traceSource) << ", "
            << expression.span.line << ", " << expression.span.column << ");\n";
        out << "    " << *target.cSymbol << '(';
        for (std::size_t index = 0; index < callback->argumentStorages.size(); ++index) {
            if (index != 0) {
                out << ", ";
            }
            out << "fdn_frame->fdn_local_" << callback->argumentStorages[index];
        }
        if (!callback->argumentStorages.empty()) {
            out << ", ";
        }
        out << "fdn_operation);\n";
        out << "    fdn_frame_pop(&fdn_frame_current);\n";
        out << "}\n\n";

        if (!target.callbackCancelSymbol.has_value()) {
            continue;
        }
        out << "static void " << callbackCancelName(program, id, expressionId)
            << "(void *fdn_raw) {\n";
        out << "    struct " << frame << " *fdn_frame = (struct " << frame
            << " *)fdn_raw;\n";
        out << "    if (fdn_frame->" << callbackOperationName(expressionId)
            << " == NULL) {\n";
        out << "        fdn_panic_cstr(\"callback cancellation has no operation\");\n";
        out << "    }\n";
        out << "    struct fdn_frame fdn_frame_current;\n";
        out << "    fdn_frame_push_native(&fdn_frame_current, "
            << cString(*target.callbackCancelSymbol) << ", " << cString(traceSource) << ", "
            << expression.span.line << ", " << expression.span.column << ");\n";
        out << "    " << *target.callbackCancelSymbol << "(fdn_frame->"
            << callbackOperationName(expressionId) << ");\n";
        out << "    fdn_frame_pop(&fdn_frame_current);\n";
        out << "}\n\n";
    }
}

void emitTaskSupportPrototypes(std::ostringstream &out, const FirProgram &program,
                               FirFunctionId id) {
    if (!program.functions[id].task) {
        return;
    }
    out << "static fdn_task_poll " << taskPollName(program, id)
        << "(void *, bool);\n";
    out << "static void " << taskMoveResultName(program, id) << "(void *, void *);\n";
    out << "static void " << taskDropFrameName(program, id) << "(void *);\n";
}

void emitTaskSupport(std::ostringstream &out, const FirProgram &program, FirFunctionId id,
                     std::string_view sourcePath) {
    const auto &function = program.functions[id];
    if (!function.task) {
        return;
    }
    const auto frame = taskFrameName(program, id);
    const auto suspensions = taskSuspensionCount(function);
    if (function.diverges || suspensions != 0) {
        out << "#if defined(_MSC_VER)\n"
               "#pragma warning(push)\n"
               "#pragma warning(disable : 4702)\n"
               "#endif\n";
    }
    out << "static fdn_task_poll " << taskPollName(program, id)
        << "(void *fdn_raw, bool fdn_cancellation_requested) {\n";
    out << "    struct " << frame << " *fdn_frame = (struct " << frame
        << " *)fdn_raw;\n";
    if (function.diverges && suspensions == 0) {
        out << "    (void)fdn_task_cancellation_enter(fdn_cancellation_requested);\n";
    } else {
        out << "    bool fdn_previous_cancellation = "
               "fdn_task_cancellation_enter(fdn_cancellation_requested);\n";
    }
    if (suspensions == 0) {
        out << "    fdn_frame->fdn_arguments_active = false;\n";
        out << "    ";
        if (!function.diverges && function.returnType != voidType) {
            out << "fdn_frame->fdn_result = ";
        }
        out << functionName(program, id) << '(';
        for (std::size_t index = 0; index < function.parameters.size(); ++index) {
            if (index != 0) {
                out << ", ";
            }
            out << "fdn_frame->fdn_arg_" << index;
        }
        out << ");\n";
        if (function.diverges) {
            out << "    fdn_panic_cstr(\"unreachable task poll\");\n";
        } else {
            out << "    fdn_task_cancellation_leave(fdn_previous_cancellation);\n";
            if (function.returnType != voidType) {
                out << "    fdn_frame->fdn_result_active = true;\n";
            }
            out << "    return FDN_TASK_READY;\n";
        }
    } else {
        out << "    struct fdn_frame fdn_frame_current;\n";
        const auto traceSource = function.sourcePath.empty() ? sourcePath
                                                             : std::string_view(function.sourcePath);
        const auto framePackage = function.packageName.empty()
                                      ? std::string_view("main")
                                      : std::string_view(function.packageName);
        out << "    fdn_frame_push(&fdn_frame_current, " << cString(framePackage) << ", "
            << cString(traceFunctionName(function)) << ", " << cString(traceSource) << ", "
            << function.sourceSpan.line << ", " << function.sourceSpan.column << ");\n";
        out << "    switch (fdn_frame->fdn_state) {\n";
        out << "    case 0:\n";
        for (std::size_t index = 0; index < function.parameters.size(); ++index) {
            const auto local = function.parameters[index];
            emitMoveAssignment(out, program, function.locals[local].type,
                               "fdn_frame->fdn_local_" + std::to_string(local),
                               "fdn_frame->fdn_arg_" + std::to_string(index), 2);
            if (typeRequiresDrop(program, function.locals[local].type)) {
                out << "        fdn_frame->fdn_local_" << local << "_active = true;\n";
            }
        }
        out << "        fdn_frame->fdn_arguments_active = false;\n";
        out << "        break;\n";
        for (std::size_t state = 1; state <= suspensions; ++state) {
            out << "    case " << state << ":\n";
            out << "        goto fdn_task_state_" << state << ";\n";
        }
        out << "    default:\n";
        out << "        fdn_panic_cstr(\"invalid task state\");\n";
        out << "    }\n";
        FunctionEmitter emitter(out, program, id, true);
        const auto exits = emitter.emitBlock(function.body, 1);
        if (!exits) {
            if (function.returnType == voidType) {
                out << "    fdn_task_cancellation_leave(fdn_previous_cancellation);\n";
                out << "    fdn_frame_pop(&fdn_frame_current);\n";
                out << "    return FDN_TASK_READY;\n";
            } else {
                out << "    fdn_panic_cstr(\"task completed without a result\");\n";
            }
        }
    }
    out << "}\n";
    if (function.diverges || suspensions != 0) {
        out << "#if defined(_MSC_VER)\n"
               "#pragma warning(pop)\n"
               "#endif\n";
    }
    out << '\n';

    out << "static void " << taskMoveResultName(program, id)
        << "(void *fdn_raw, void *fdn_raw_result) {\n";
    out << "    struct " << frame << " *fdn_frame = (struct " << frame
        << " *)fdn_raw;\n";
    if (function.returnType == voidType) {
        out << "    (void)fdn_frame;\n";
        out << "    (void)fdn_raw_result;\n";
    } else {
        out << "    if (!fdn_frame->fdn_result_active || fdn_raw_result == NULL) {\n";
        out << "        fdn_panic_cstr(\"task result is unavailable\");\n";
        out << "    }\n";
        const auto target = "*(" + cType(function.returnType) + " *)fdn_raw_result";
        emitMoveAssignment(out, program, function.returnType, target,
                           "fdn_frame->fdn_result", 1);
        out << "    fdn_frame->fdn_result_active = false;\n";
    }
    out << "}\n\n";

    out << "static void " << taskDropFrameName(program, id) << "(void *fdn_raw) {\n";
    out << "    struct " << frame << " *fdn_frame = (struct " << frame
        << " *)fdn_raw;\n";
    out << "    if (fdn_frame->fdn_arguments_active) {\n";
    for (std::size_t index = function.parameters.size(); index-- > 0;) {
        const auto local = function.parameters[index];
        emitDropValue(out, program, function.locals[local].type,
                      "fdn_frame->fdn_arg_" + std::to_string(index), 2);
    }
    out << "    }\n";
    if (suspensions != 0) {
        for (std::size_t expression = 0; expression < function.expressions.size();
             ++expression) {
            if (!std::holds_alternative<FirBlockingCallExpression>(
                    function.expressions[expression].value)) {
                continue;
            }
            out << "    if (fdn_frame->" << blockingJobName(expression)
                << " != NULL) {\n";
            out << "        fdn_panic_cstr(\"task frame still has blocking work\");\n";
            out << "    }\n";
        }
        for (std::size_t expression = 0; expression < function.expressions.size();
             ++expression) {
            if (!std::holds_alternative<FirCallbackCallExpression>(
                    function.expressions[expression].value)) {
                continue;
            }
            out << "    if (fdn_frame->" << callbackOperationName(expression)
                << " != NULL) {\n";
            out << "        fdn_panic_cstr(\"task frame still has callback work\");\n";
            out << "    }\n";
        }
        for (std::size_t local = function.locals.size(); local-- > 0;) {
            if (!typeRequiresDrop(program, function.locals[local].type)) {
                continue;
            }
            out << "    if (fdn_frame->fdn_local_" << local << "_active) {\n";
            emitDropValue(out, program, function.locals[local].type,
                          "fdn_frame->fdn_local_" + std::to_string(local), 2);
            out << "        fdn_frame->fdn_local_" << local << "_active = false;\n";
            out << "    }\n";
        }
    }
    if (function.returnType != voidType) {
        out << "    if (fdn_frame->fdn_result_active) {\n";
        emitDropValue(out, program, function.returnType, "fdn_frame->fdn_result", 2);
        out << "    }\n";
    }
    out << "    fdn_dealloc(fdn_frame);\n";
    out << "}\n\n";
}

void emitMainWrapper(std::ostringstream &out, const FirProgram &program) {
    const auto &function = program.functions[program.main];
    const auto acceptsArguments = function.parameters.size() == 1;
    out << "\nint main(";
    if (acceptsArguments) {
        out << "int fdn_argc, char **fdn_argv";
    } else {
        out << "void";
    }
    out << ") {\n";

    if (acceptsArguments) {
        const auto parameter = function.parameters.front();
        out << "    const size_t fdn_argument_count = "
               "fdn_argc > 1 ? (size_t)(fdn_argc - 1) : 0;\n";
        out << "    fdn_string *fdn_argument_values = NULL;\n";
        out << "    if (fdn_argument_count != 0) {\n";
        out << "        if (fdn_argument_count > SIZE_MAX / sizeof(*fdn_argument_values)) {\n";
        out << "            fdn_panic_cstr(\"command-line argument count overflow\");\n";
        out << "        }\n";
        out << "        fdn_argument_values = fdn_alloc(fdn_argument_count * "
               "sizeof(*fdn_argument_values));\n";
        out << "        for (size_t fdn_index = 0; fdn_index < fdn_argument_count; "
               "++fdn_index) {\n";
        out << "            const char *fdn_argument = fdn_argv[fdn_index + 1];\n";
        out << "            fdn_argument_values[fdn_index] = "
               "fdn_string_static(fdn_argument, strlen(fdn_argument));\n";
        out << "        }\n";
        out << "    }\n";
        out << "    const " << cType(function.locals[parameter].type)
            << " fdn_arguments = {fdn_argument_values, fdn_argument_count};\n";
        out << "    const int32_t fdn_result = " << functionName(program, program.main)
            << "(fdn_arguments);\n";
        out << "    fdn_dealloc(fdn_argument_values);\n";
        out << "#if defined(FOUNDATION_VERIFY_ALLOCATIONS)\n";
        out << "    if (fdn_live_allocations() != 0) {\n";
        out << "        fdn_panic_cstr(\"live allocations after main\");\n";
        out << "    }\n";
        out << "#endif\n";
        out << "    return (int)fdn_result;\n";
    } else {
        out << "#if defined(FOUNDATION_VERIFY_ALLOCATIONS)\n";
        out << "    const int32_t fdn_result = " << functionName(program, program.main)
            << "();\n";
        out << "    if (fdn_live_allocations() != 0) {\n";
        out << "        fdn_panic_cstr(\"live allocations after main\");\n";
        out << "    }\n";
        out << "    return (int)fdn_result;\n";
        out << "#else\n";
        out << "    return (int)" << functionName(program, program.main) << "();\n";
        out << "#endif\n";
    }
    out << "}\n";
}

void emitTestMainWrapper(std::ostringstream &out, const FirProgram &program,
                         FirFunctionId test) {
    out << "\nint main(void) {\n";
    out << "    " << functionName(program, test) << "();\n";
    out << "#if defined(FOUNDATION_VERIFY_ALLOCATIONS)\n";
    out << "    if (fdn_live_allocations() != 0) {\n";
    out << "        fdn_panic_cstr(\"live allocations after test\");\n";
    out << "    }\n";
    out << "#endif\n";
    out << "    return 0;\n";
    out << "}\n";
}

std::vector<FirFunctionId> collectFunctionValueUses(const FirProgram &program) {
    std::vector<FirFunctionId> result;
    for (const auto &function : program.functions) {
        for (const auto &expression : function.expressions) {
            const auto *value = std::get_if<FirFunctionValueExpression>(&expression.value);
            if (value != nullptr && !isCFunction(expression.type)) {
                result.push_back(value->function);
            }
        }
    }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

void emitFunctionValueAdapter(std::ostringstream &out, const FirProgram &program,
                              FirFunctionId id) {
    const auto &function = program.functions[id];
    if (function.diverges) {
        out << "#if defined(_MSC_VER)\n"
               "#pragma warning(push)\n"
               "#pragma warning(disable : 4702)\n"
               "#endif\n";
    }
    out << "static " << cType(function.returnType) << ' '
        << functionAdapterName(program, id) << "(void *fdn_env";
    for (std::size_t index = 0; index < function.parameters.size(); ++index) {
        const auto local = function.parameters[index];
        out << ", " << cType(function.locals[local].type) << " fdn_arg_" << index;
    }
    out << ") {\n";
    out << "    (void)fdn_env;\n";
    out << "    ";
    if (function.returnType != voidType && !function.diverges) {
        out << "return ";
    }
    out << functionName(program, id) << '(';
    for (std::size_t index = 0; index < function.parameters.size(); ++index) {
        if (index != 0) {
            out << ", ";
        }
        out << "fdn_arg_" << index;
    }
    out << ");\n";
    if (function.diverges) {
        out << "    fdn_panic_cstr(\"unreachable function value adapter\");\n";
    }
    out << "}\n";
    if (function.diverges) {
        out << "#if defined(_MSC_VER)\n"
               "#pragma warning(pop)\n"
               "#endif\n";
    }
    out << '\n';
}

void emitFunctionValueAdapterPrototype(std::ostringstream &out, const FirProgram &program,
                                       FirFunctionId id) {
    const auto &function = program.functions[id];
    out << "static " << cType(function.returnType) << ' '
        << functionAdapterName(program, id) << "(void *fdn_env";
    for (std::size_t index = 0; index < function.parameters.size(); ++index) {
        const auto local = function.parameters[index];
        out << ", " << cType(function.locals[local].type) << " fdn_arg_" << index;
    }
    out << ");\n";
}

void emitCAbiParameters(std::ostringstream &out, const FirFunction &function,
                        bool includeNames) {
    if (function.parameters.empty()) {
        out << (function.variadic ? "..." : "void");
        return;
    }
    for (std::size_t index = 0; index < function.parameters.size(); ++index) {
        if (index != 0) {
            out << ", ";
        }
        const auto local = function.parameters[index];
        out << cType(function.locals[local].type);
        if (includeNames) {
            out << " fdn_arg_" << index;
        }
    }
    if (function.variadic) {
        out << ", ...";
    }
}

void emitCAbiSignature(std::ostringstream &out, const FirFunction &function,
                       bool includeNames) {
    out << cType(function.returnType) << ' ';
    if (includeNames) {
        out << *function.cSymbol << '(';
    } else {
        // Keep function-like header macros out of the declaration.
        out << '(' << *function.cSymbol << ")(";
    }
    emitCAbiParameters(out, function, includeNames);
    out << ')';
}

std::string sourceFramePath(const FirFunction &function, std::string_view fallback) {
    return function.sourcePath.empty() ? std::string(fallback) : function.sourcePath;
}

void emitCArguments(std::ostringstream &out, const FirFunction &function, bool abiNames) {
    for (std::size_t index = 0; index < function.parameters.size(); ++index) {
        if (index != 0) {
            out << ", ";
        }
        out << (abiNames ? "fdn_arg_" + std::to_string(index)
                         : localName(function, function.parameters[index]));
    }
}

std::vector<std::pair<FirFunctionId, std::vector<Type>>>
collectVariadicCalls(const FirProgram &program) {
    std::map<std::string, std::pair<FirFunctionId, std::vector<Type>>> found;
    for (const auto &function : program.functions) {
        for (const auto &expression : function.expressions) {
            const auto *call = std::get_if<FirCallExpression>(&expression.value);
            if (call == nullptr || !isVariadicCall(program, *call)) {
                continue;
            }
            auto extras = variadicExtras(program, function, *call);
            auto name = variadicWrapperName(program, call->function, extras);
            found.emplace(std::move(name), std::pair{call->function, std::move(extras)});
        }
    }
    std::vector<std::pair<FirFunctionId, std::vector<Type>>> result;
    result.reserve(found.size());
    for (auto &entry : found) {
        result.push_back(std::move(entry.second));
    }
    return result;
}

void emitVariadicWrapperSignature(std::ostringstream &out, const FirProgram &program,
                                  FirFunctionId id, const std::vector<Type> &extras) {
    const auto &function = program.functions[id];
    out << "static " << (function.diverges ? "_Noreturn void" : cType(function.returnType))
        << ' ' << variadicWrapperName(program, id, extras) << '(';
    for (std::size_t index = 0; index < function.parameters.size(); ++index) {
        const auto local = function.parameters[index];
        out << cType(function.locals[local].type) << ' ' << localName(function, local) << ", ";
    }
    for (std::size_t index = 0; index < extras.size(); ++index) {
        if (index != 0) {
            out << ", ";
        }
        out << cType(extras[index]) << " fdn_extra_" << index;
    }
    out << ')';
}

void emitVariadicWrapper(std::ostringstream &out, const FirProgram &program, FirFunctionId id,
                         const std::vector<Type> &extras, std::string_view sourcePath) {
    const auto &function = program.functions[id];
    emitVariadicWrapperSignature(out, program, id, extras);
    out << " {\n";
    out << "    fdn_frame fdn_frame_current;\n";
    out << "    fdn_frame_push_native(&fdn_frame_current, " << cString(*function.cSymbol)
        << ", " << cString(sourceFramePath(function, sourcePath)) << ", "
        << function.sourceSpan.line << ", " << function.sourceSpan.column << ");\n";
    std::ostringstream invocation;
    invocation << *function.cSymbol << '(';
    emitCArguments(invocation, function, false);
    for (std::size_t index = 0; index < extras.size(); ++index) {
        if (index != 0 || !function.parameters.empty()) {
            invocation << ", ";
        }
        invocation << "fdn_extra_" << index;
    }
    invocation << ')';
    if (function.diverges) {
        out << "    " << invocation.str() << ";\n";
        out << "    fdn_panic_cstr(\"C function returned\");\n";
    } else if (function.returnType == voidType) {
        out << "    " << invocation.str() << ";\n";
        out << "    fdn_frame_pop(&fdn_frame_current);\n";
    } else {
        out << "    " << cType(function.returnType) << " fdn_result = " << invocation.str()
            << ";\n";
        out << "    fdn_frame_pop(&fdn_frame_current);\n";
        out << "    return fdn_result;\n";
    }
    out << "}\n\n";
}

void emitImportedFunction(std::ostringstream &out, const FirProgram &program,
                          FirFunctionId id, std::string_view sourcePath) {
    const auto &function = program.functions[id];
    emitSignature(out, program, id);
    out << " {\n";
    out << "    fdn_frame fdn_frame_current;\n";
    out << "    fdn_frame_push_native(&fdn_frame_current, " << cString(*function.cSymbol)
        << ", " << cString(sourceFramePath(function, sourcePath)) << ", "
        << function.sourceSpan.line << ", " << function.sourceSpan.column << ");\n";
    if (function.returnType == voidType) {
        out << "    " << *function.cSymbol << '(';
        emitCArguments(out, function, false);
        out << ");\n";
        out << "    fdn_frame_pop(&fdn_frame_current);\n";
        out << "    return;\n";
    } else {
        out << "    " << cType(function.returnType) << " fdn_result = " << *function.cSymbol
            << '(';
        emitCArguments(out, function, false);
        out << ");\n";
        out << "    fdn_frame_pop(&fdn_frame_current);\n";
        out << "    return fdn_result;\n";
    }
    out << "}\n";
}

void emitExportedWrapper(std::ostringstream &out, const FirProgram &program,
                         FirFunctionId id, std::string_view sourcePath) {
    const auto &function = program.functions[id];
    emitCAbiSignature(out, function, true);
    out << " {\n";
    out << "    fdn_frame fdn_frame_current;\n";
    out << "    fdn_frame_push_native(&fdn_frame_current, " << cString(*function.cSymbol)
        << ", " << cString(sourceFramePath(function, sourcePath)) << ", "
        << function.sourceSpan.line << ", " << function.sourceSpan.column << ");\n";
    if (function.diverges) {
        out << "    " << functionName(program, id) << '(';
        emitCArguments(out, function, true);
        out << ");\n";
    } else if (function.returnType == voidType) {
        out << "    " << functionName(program, id) << '(';
        emitCArguments(out, function, true);
        out << ");\n";
        out << "    fdn_frame_pop(&fdn_frame_current);\n";
        out << "    return;\n";
    } else {
        out << "    " << cType(function.returnType) << " fdn_result = "
            << functionName(program, id) << '(';
        emitCArguments(out, function, true);
        out << ");\n";
        out << "    fdn_frame_pop(&fdn_frame_current);\n";
        out << "    return fdn_result;\n";
    }
    out << "}\n";
}

} // namespace

void emitStateTransitionBody(std::ostringstream &out, const FirProgram &program,
                             const FirFunction &function) {
    if (!function.stateTransition.has_value() || function.parameters.empty() ||
        function.returnType.kind != TypeKind::Enum ||
        function.returnType.declaration >= program.enums.size() ||
        program.enums[function.returnType.declaration].variants.size() < 2 ||
        !program.enums[function.returnType.declaration].variants[1].payload.has_value()) {
        internalError("invalid state transition function");
    }
    const auto &transition = *function.stateTransition;
    const auto receiverLocal = function.parameters.front();
    const auto &receiverType = function.locals[receiverLocal].type;
    if (receiverType.kind != TypeKind::Edit || receiverType.arguments.size() != 1 ||
        receiverType.arguments.front().kind != TypeKind::Enum) {
        internalError("invalid state transition receiver");
    }
    const auto machineType = receiverType.arguments.front();
    const auto receiver = localName(function, receiverLocal);
    const auto result = "fdn_transition_result";
    out << "    " << cType(function.returnType) << ' ' << result << " = {0};\n";
    out << "    if (";
    for (std::size_t index = 0; index < transition.sourceVariants.size(); ++index) {
        if (index != 0) {
            out << " || ";
        }
        out << receiver << "->fdn_tag == "
            << enumTag(machineType.declaration, transition.sourceVariants[index]);
    }
    if (transition.sourceVariants.empty()) {
        out << "false";
    }
    out << ") {\n";
    emitDropValue(out, program, machineType, "*" + receiver, 2);
    out << "        " << receiver << "->fdn_tag = "
        << enumTag(machineType.declaration, transition.destinationVariant) << ";\n";
    if (transition.destinationParameter.has_value()) {
        const auto parameter = *transition.destinationParameter;
        const auto &payload = program.enums[machineType.declaration]
                                  .variants[transition.destinationVariant]
                                  .payload;
        if (!payload.has_value()) {
            internalError("state transition payload is missing");
        }
        emitMoveAssignment(out, program, *payload,
                           receiver + "->fdn_data." +
                               payloadName(transition.destinationVariant),
                           localName(function, parameter), 2);
    }
    for (std::size_t index = 1; index < function.parameters.size(); ++index) {
        const auto parameter = function.parameters[index];
        if (transition.destinationParameter == parameter ||
            (index < function.readParameters.size() && function.readParameters[index])) {
            continue;
        }
        const auto &type = function.locals[parameter].type;
        if (type.kind != TypeKind::View && type.kind != TypeKind::Edit) {
            emitDropValue(out, program, type, localName(function, parameter), 2);
        }
    }
    out << "        " << result << ".fdn_tag = "
        << enumTag(function.returnType.declaration, 0) << ";\n";
    out << "    } else {\n";
    for (std::size_t index = 1; index < function.parameters.size(); ++index) {
        const auto parameter = function.parameters[index];
        if (index < function.readParameters.size() && function.readParameters[index]) {
            continue;
        }
        const auto &type = function.locals[parameter].type;
        if (type.kind != TypeKind::View && type.kind != TypeKind::Edit) {
            emitDropValue(out, program, type, localName(function, parameter), 2);
        }
    }
    const auto &errorType =
        *program.enums[function.returnType.declaration].variants[1].payload;
    out << "        " << cType(errorType) << " fdn_transition_error = {0};\n";
    out << "        fdn_transition_error.fdn_tag = "
        << enumTag(errorType.declaration, 0) << ";\n";
    out << "        " << result << ".fdn_data." << payloadName(1)
        << " = fdn_transition_error;\n";
    out << "        " << result << ".fdn_tag = "
        << enumTag(function.returnType.declaration, 1) << ";\n";
    out << "    }\n";
    out << "    fdn_frame_pop(&fdn_frame_current);\n";
    out << "    return " << result << ";\n";
}

void emitStateTimeoutBody(std::ostringstream &out, const FirProgram &program,
                          const FirFunction &function) {
    if (!function.stateTimeout.has_value() || function.parameters.size() != 1 ||
        function.returnType.kind != TypeKind::Enum ||
        function.returnType.declaration >= program.enums.size() ||
        program.enums[function.returnType.declaration].variants.size() < 2 ||
        !program.enums[function.returnType.declaration].variants[1].payload.has_value()) {
        internalError("invalid state timeout function");
    }
    const auto &timeout = *function.stateTimeout;
    const auto stateLocal = function.parameters.front();
    const auto &stateType = function.locals[stateLocal].type;
    const auto borrowed = stateType.kind == TypeKind::View &&
                          stateType.arguments.size() == 1 &&
                          stateType.arguments.front().kind == TypeKind::Enum;
    if (stateType.kind != TypeKind::Enum && !borrowed) {
        internalError("invalid state timeout parameter");
    }
    const auto machineType = borrowed ? stateType.arguments.front() : stateType;
    const auto state = localName(function, stateLocal);
    const auto result = "fdn_timeout_result";
    out << "    " << cType(function.returnType) << ' ' << result << " = {0};\n";
    out << "    if (";
    for (std::size_t index = 0; index < timeout.sourceVariants.size(); ++index) {
        if (index != 0) {
            out << " || ";
        }
        out << state << (borrowed ? "->fdn_tag == " : ".fdn_tag == ")
            << enumTag(machineType.declaration, timeout.sourceVariants[index]);
    }
    if (timeout.sourceVariants.empty()) {
        out << "false";
    }
    out << ") {\n";
    out << "        " << result << ".fdn_tag = "
        << enumTag(function.returnType.declaration, 1) << ";\n";
    out << "        " << result << ".fdn_data." << payloadName(1)
        << " = UINT64_C(" << timeout.nanoseconds << ");\n";
    out << "    } else {\n";
    out << "        " << result << ".fdn_tag = "
        << enumTag(function.returnType.declaration, 0) << ";\n";
    out << "    }\n";
    out << "    fdn_frame_pop(&fdn_frame_current);\n";
    out << "    return " << result << ";\n";
}

std::string workflowArgument(const FirProgram &program, FirFunctionId target,
                             const std::string &value, bool borrowed) {
    const auto &function = program.functions[target];
    if (function.parameters.size() != 1) {
        internalError("workflow target has an invalid parameter count");
    }
    const auto parameter = function.parameters.front();
    if (parameter >= function.locals.size()) {
        internalError("workflow target parameter is invalid");
    }
    const auto &type = function.locals[parameter].type;
    if (type.kind == TypeKind::View) {
        return borrowed ? value : "&" + value;
    }
    return value;
}

void emitWorkflowCall(std::ostringstream &out, const FirProgram &program,
                      const FirWorkflowStep &step, const std::string &argument,
                      bool borrowed, const std::string &result, unsigned int depth,
                      bool compensation = false) {
    const auto target = compensation ? *step.compensation : step.function;
    const auto &function = program.functions[target];
    const auto attempts = compensation ? 1 : step.attempts;
    out << indentation(depth) << cType(function.returnType) << ' ' << result << " = {0};\n";
    out << indentation(depth) << "for (uint32_t fdn_attempt = 0;; ++fdn_attempt) {\n";
    out << indentation(depth + 1) << result << " = " << functionName(program, target) << '('
        << workflowArgument(program, target, argument, borrowed) << ");\n";
    out << indentation(depth + 1) << "if (" << result << ".fdn_tag == "
        << enumTag(function.returnType.declaration, 0) << " || fdn_attempt + 1 >= UINT32_C("
        << attempts << ")) {\n";
    out << indentation(depth + 2) << "break;\n";
    out << indentation(depth + 1) << "}\n";
    emitDropValue(out, program, function.returnType, result, depth + 1);
    out << indentation(depth + 1) << "fdn_retry_wait(fdn_attempt);\n";
    out << indentation(depth) << "}\n";
}

void emitWorkflowReturnError(std::ostringstream &out, const FirProgram &program,
                             const FirFunction &function, const std::string &stepValue,
                             unsigned int depth) {
    const auto &targetError =
        *program.enums[function.returnType.declaration].variants[1].payload;
    const std::string result = "fdn_workflow_return";
    out << indentation(depth) << cType(function.returnType) << ' ' << result << " = {0};\n";
    emitMoveAssignment(out, program, targetError,
                       result + ".fdn_data." + payloadName(1),
                       stepValue + ".fdn_data." + payloadName(1), depth);
    out << indentation(depth) << result << ".fdn_tag = "
        << enumTag(function.returnType.declaration, 1) << ";\n";
    out << indentation(depth) << "fdn_frame_pop(&fdn_frame_current);\n";
    out << indentation(depth) << "return " << result << ";\n";
}

void emitPipelineBody(std::ostringstream &out, const FirProgram &program,
                      const FirFunction &function) {
    const auto &workflow = *function.workflow;
    if (function.parameters.size() != 1 || workflow.steps.empty()) {
        internalError("invalid pipeline function");
    }
    const auto input = function.parameters.front();
    auto current = localName(function, input);
    auto borrowed = function.locals[input].type.kind == TypeKind::View;
    std::optional<Type> currentOwnedType;

    for (std::size_t index = 0; index < workflow.steps.size(); ++index) {
        const auto &step = workflow.steps[index];
        const auto &target = program.functions[step.function];
        const auto result = "fdn_pipeline_result_" + std::to_string(index);
        emitWorkflowCall(out, program, step, current, borrowed, result, 1);
        if (currentOwnedType.has_value()) {
            emitDropValue(out, program, *currentOwnedType, current, 1);
        }
        out << "    if (" << result << ".fdn_tag == "
            << enumTag(target.returnType.declaration, 1) << ") {\n";
        emitWorkflowReturnError(out, program, function, result, 2);
        out << "    }\n";

        const auto &success = program.enums[target.returnType.declaration].variants[0].payload;
        const auto last = index + 1 == workflow.steps.size();
        if (last) {
            const std::string output = "fdn_pipeline_return";
            out << "    " << cType(function.returnType) << ' ' << output << " = {0};\n";
            if (success.has_value()) {
                const auto &targetOutput =
                    *program.enums[function.returnType.declaration].variants[0].payload;
                emitMoveAssignment(out, program, targetOutput,
                                   output + ".fdn_data." + payloadName(0),
                                   result + ".fdn_data." + payloadName(0), 1);
            }
            out << "    " << output << ".fdn_tag = "
                << enumTag(function.returnType.declaration, 0) << ";\n";
            out << "    fdn_frame_pop(&fdn_frame_current);\n";
            out << "    return " << output << ";\n";
            return;
        }
        if (!success.has_value()) {
            internalError("non-final pipeline step has no output");
        }
        current = "fdn_pipeline_value_" + std::to_string(index);
        out << "    " << cType(*success) << ' ' << current << " = {0};\n";
        emitMoveAssignment(out, program, *success, current,
                           result + ".fdn_data." + payloadName(0), 1);
        borrowed = false;
        currentOwnedType = *success;
    }
}

void emitSagaFailure(std::ostringstream &out, const FirProgram &program,
                     const FirFunction &function, std::size_t failed,
                     const std::string &failedResult) {
    const auto &workflow = *function.workflow;
    const auto &failedFunction = program.functions[workflow.steps[failed].function];
    const auto &originalType =
        *program.enums[failedFunction.returnType.declaration].variants[1].payload;
    const std::string original = "fdn_saga_original_error";
    out << "        " << cType(originalType) << ' ' << original << " = {0};\n";
    emitMoveAssignment(out, program, originalType, original,
                       failedResult + ".fdn_data." + payloadName(1), 2);
    const std::string details = "fdn_saga_compensation_failure";
    out << "        " << cType(workflow.failureDetailsType) << ' ' << details << " = {0};\n";
    out << "        size_t fdn_saga_compensation_count = 0;\n";
    const auto input = function.parameters.front();
    const auto argument = localName(function, input);
    const auto borrowed = function.locals[input].type.kind == TypeKind::View;
    for (std::size_t current = failed; current > 0; --current) {
        const auto &completed = workflow.steps[current - 1];
        if (!completed.compensation.has_value()) {
            continue;
        }
        const auto result = "fdn_saga_compensation_" + std::to_string(current - 1);
        emitWorkflowCall(out, program, completed, argument, borrowed, result, 2, true);
        const auto &compensation = program.functions[*completed.compensation];
        out << "        if (" << result << ".fdn_tag == "
            << enumTag(compensation.returnType.declaration, 1) << ") {\n";
        const auto destination = details + "." + fieldName(2) +
                                 ".fdn_data[fdn_saga_compensation_count]";
        const auto source = result + ".fdn_data." + payloadName(1);
        emitMoveAssignment(out, program, originalType, destination, source, 3);
        out << "            ++fdn_saga_compensation_count;\n";
        out << "        }\n";
    }

    const std::string failure = "fdn_saga_failure";
    out << "        " << cType(workflow.failureType) << ' ' << failure << " = {0};\n";
    out << "        if (fdn_saga_compensation_count == 0) {\n";
    emitMoveAssignment(out, program, originalType,
                       failure + ".fdn_data." + payloadName(0), original, 3);
    out << "            " << failure << ".fdn_tag = "
        << enumTag(workflow.failureType.declaration, 0) << ";\n";
    out << "        } else {\n";
    emitMoveAssignment(out, program, originalType, details + "." + fieldName(0), original, 3);
    out << "            " << details << "." << fieldName(1)
        << " = fdn_saga_compensation_count;\n";
    emitMoveAssignment(out, program, workflow.failureDetailsType,
                       failure + ".fdn_data." + payloadName(1), details, 3);
    out << "            " << failure << ".fdn_tag = "
        << enumTag(workflow.failureType.declaration, 1) << ";\n";
    out << "        }\n";

    const std::string result = "fdn_saga_return";
    out << "        " << cType(function.returnType) << ' ' << result << " = {0};\n";
    emitMoveAssignment(out, program, workflow.failureType,
                       result + ".fdn_data." + payloadName(1), failure, 2);
    out << "        " << result << ".fdn_tag = "
        << enumTag(function.returnType.declaration, 1) << ";\n";
    out << "        fdn_frame_pop(&fdn_frame_current);\n";
    out << "        return " << result << ";\n";
}

void emitSagaBody(std::ostringstream &out, const FirProgram &program,
                  const FirFunction &function) {
    const auto &workflow = *function.workflow;
    if (function.parameters.size() != 1 || workflow.steps.empty()) {
        internalError("invalid saga function");
    }
    const auto input = function.parameters.front();
    const auto argument = localName(function, input);
    const auto borrowed = function.locals[input].type.kind == TypeKind::View;
    for (std::size_t index = 0; index < workflow.steps.size(); ++index) {
        const auto &step = workflow.steps[index];
        const auto &target = program.functions[step.function];
        const auto result = "fdn_saga_step_" + std::to_string(index);
        emitWorkflowCall(out, program, step, argument, borrowed, result, 1);
        out << "    if (" << result << ".fdn_tag == "
            << enumTag(target.returnType.declaration, 1) << ") {\n";
        emitSagaFailure(out, program, function, index, result);
        out << "    }\n";
        if (index + 1 != workflow.steps.size()) {
            continue;
        }
        const std::string output = "fdn_saga_success";
        out << "    " << cType(function.returnType) << ' ' << output << " = {0};\n";
        const auto &success = program.enums[target.returnType.declaration].variants[0].payload;
        if (success.has_value()) {
            const auto &targetOutput =
                *program.enums[function.returnType.declaration].variants[0].payload;
            emitMoveAssignment(out, program, targetOutput,
                               output + ".fdn_data." + payloadName(0),
                               result + ".fdn_data." + payloadName(0), 1);
        }
        out << "    " << output << ".fdn_tag = "
            << enumTag(function.returnType.declaration, 0) << ";\n";
        out << "    fdn_frame_pop(&fdn_frame_current);\n";
        out << "    return " << output << ";\n";
    }
}

void emitWorkflowBody(std::ostringstream &out, const FirProgram &program,
                      const FirFunction &function) {
    if (!function.workflow.has_value()) {
        internalError("missing workflow metadata");
    }
    if (function.workflow->kind == FirWorkflowKind::Pipeline) {
        emitPipelineBody(out, program, function);
    } else {
        emitSagaBody(out, program, function);
    }
}

std::string emitCImpl(const FirProgram &source, std::string_view sourcePath,
                      std::optional<FirFunctionId> testEntry,
                      std::optional<std::string_view> libraryPackage = std::nullopt,
                      bool freestanding = false) {
    auto program = libraryPackage.has_value()
                       ? specializePackageInterface(source, *libraryPackage)
                       : prepareFirForBackend(source, testEntry);
    if (libraryPackage.has_value()) {
        program.main = program.functions.size();
    }
    const auto contractUses = collectContractUses(program);
    std::vector<Type> arrays;
    std::vector<Type> slices;
    collectSequenceTypes(program, arrays, slices);
    const auto functionTypes = collectFunctionTypes(program);
    const auto functionValueUses = collectFunctionValueUses(program);
    const auto variadicCalls = collectVariadicCalls(program);
    const auto channelPayloads = collectChannelPayloadTypes(program);
    auto usesFunctionPointerCast = false;
    for (const auto &function : program.functions) {
        for (const auto &expression : function.expressions) {
            const auto *call = std::get_if<FirCallExpression>(&expression.value);
            if (call != nullptr && call->kind == FirCallKind::PointerCast &&
                isCFunction(expression.type)) {
                usesFunctionPointerCast = true;
                break;
            }
        }
        if (usesFunctionPointerCast) {
            break;
        }
    }
    std::ostringstream out;
    // Set GCC 15 CRC options before headers so fortified declarations share them.
    out << "#if defined(__GNUC__) && __GNUC__ == 15 && !defined(__clang__)\n"
           "#pragma GCC optimize (\"no-optimize-crc\")\n"
           "#endif\n\n";
    if (freestanding) {
        out << "#include <stdbool.h>\n";
        out << "#include <stddef.h>\n";
        out << "#include <stdint.h>\n";
        out << "#include \"foundation/runtime_core.h\"\n\n";
    } else {
        out << "#include <stdbool.h>\n";
        out << "#include <stdint.h>\n";
        out << "#include <math.h>\n";
        if (usesFunctionPointerCast ||
            (!libraryPackage.has_value() && !testEntry.has_value() &&
             !program.functions[program.main].parameters.empty())) {
            out << "#include <string.h>\n";
        }
        out << "#include \"foundation/runtime.h\"\n\n";
    }
    out << "#if defined(__GNUC__) || defined(__clang__)\n";
    out << "#define FDN_MAYBE_UNUSED __attribute__((unused))\n";
    out << "#else\n";
    out << "#define FDN_MAYBE_UNUSED\n";
    out << "#endif\n\n";
    if (!freestanding) {
        out << "typedef struct fdn_channel_pair {\n";
        out << "    fdn_channel *fdn_field_0;\n";
        out << "    fdn_channel *fdn_field_1;\n";
        out << "} fdn_channel_pair;\n\n";
    }
    for (std::size_t index = 0; index < program.structs.size(); ++index) {
        out << "typedef " << (program.structs[index].cUnion ? "union" : "struct")
            << " fdn_struct_" << index << " fdn_struct_" << index << ";\n";
    }
    for (std::size_t index = 0; index < program.enums.size(); ++index) {
        out << "typedef struct fdn_enum_" << index << " fdn_enum_" << index << ";\n";
    }
    for (std::size_t index = 0; index < program.contracts.size(); ++index) {
        out << "typedef struct fdn_contract_" << index << " fdn_contract_" << index << ";\n";
    }
    for (const auto &type : arrays) {
        out << "typedef struct " << arrayName(type) << ' ' << arrayName(type) << ";\n";
    }
    for (const auto &type : functionTypes) {
        if (!isCFunction(type)) {
            out << "typedef struct " << cType(type) << ' ' << cType(type) << ";\n";
        }
    }
    if (!program.structs.empty() || !program.enums.empty() || !program.contracts.empty() ||
        !arrays.empty() || !functionTypes.empty()) {
        out << '\n';
    }
    for (const auto &type : functionTypes) {
        emitFunctionTypeDefinition(out, type);
    }
    for (const auto &type : slices) {
        emitSliceDefinition(out, type);
    }

    const auto typeCount = program.structs.size() + program.enums.size() + arrays.size();
    std::unordered_map<std::string, std::size_t> arrayNodes;
    for (std::size_t index = 0; index < arrays.size(); ++index) {
        arrayNodes.emplace(typeKey(arrays[index]), program.structs.size() + program.enums.size() +
                                                       index);
    }
    std::vector<std::size_t> dependencies(typeCount);
    std::vector<std::vector<std::size_t>> dependents(typeCount);
    for (std::size_t type = 0; type < program.structs.size(); ++type) {
        for (const auto &member : layoutMemberTypes(program.structs[type])) {
            const auto target = typeNode(program, member, arrayNodes);
            if (target.has_value()) {
                ++dependencies[type];
                dependents[*target].push_back(type);
            }
        }
    }
    for (std::size_t type = 0; type < program.enums.size(); ++type) {
        for (const auto &variant : program.enums[type].variants) {
            if (!variant.payload.has_value()) {
                continue;
            }
            const auto target = typeNode(program, *variant.payload, arrayNodes);
            if (target.has_value()) {
                ++dependencies[program.structs.size() + type];
                dependents[*target].push_back(program.structs.size() + type);
            }
        }
    }
    for (std::size_t index = 0; index < arrays.size(); ++index) {
        const auto node = program.structs.size() + program.enums.size() + index;
        const auto target = typeNode(program, arrays[index].arguments.front(), arrayNodes);
        if (target.has_value()) {
            ++dependencies[node];
            dependents[*target].push_back(node);
        }
    }
    std::vector<std::size_t> ready;
    for (std::size_t type = 0; type < dependencies.size(); ++type) {
        if (dependencies[type] == 0) {
            ready.push_back(type);
        }
    }
    for (std::size_t current = 0; current < ready.size(); ++current) {
        if (ready[current] < program.structs.size()) {
            emitStructDefinition(out, program, ready[current]);
        } else if (ready[current] < program.structs.size() + program.enums.size()) {
            emitEnumDefinition(out, program, ready[current] - program.structs.size());
        } else {
            emitArrayDefinition(
                out, arrays[ready[current] - program.structs.size() - program.enums.size()]);
        }
        for (const auto dependent : dependents[ready[current]]) {
            if (--dependencies[dependent] == 0) {
                ready.push_back(dependent);
            }
        }
    }
    if (ready.size() != typeCount) {
        internalError("recursive inline type reached C emission");
    }

    for (std::size_t index = 0; index < program.contracts.size(); ++index) {
        emitContractDefinition(out, program, index);
    }

    if (!contractUses.empty()) {
        out << "#if defined(_MSC_VER)\n"
               "#pragma warning(push)\n"
               "#pragma warning(disable : 4132)\n"
               "#endif\n";
        for (const auto &use : contractUses) {
            out << "static const struct fdn_contract_" << use.contract.declaration
                << "_vtable " << vtableName(use.contract, use.concrete) << ";\n";
        }
        out << "#if defined(_MSC_VER)\n"
               "#pragma warning(pop)\n"
               "#endif\n";
        out << '\n';
    }

    for (std::size_t index = 0; index < program.functions.size(); ++index) {
        emitClosureEnvironmentDefinition(out, program, index);
    }

    for (const auto &type : program.structs) {
        if (type.dropFunction.has_value()) {
            emitSignature(out, program, *type.dropFunction);
            out << ";\n";
        }
    }
    if (std::any_of(program.structs.begin(), program.structs.end(),
                    [](const FirStruct &type) { return type.dropFunction.has_value(); })) {
        out << '\n';
    }

    emitCCallbackThunks(out, program);
    emitOwnershipPrototypes(out, program, arrays);
    emitOwnershipDefinitions(out, program, arrays);
    emitChannelPayloadDrops(out, program, channelPayloads);
    for (std::size_t index = 0; index < program.functions.size(); ++index) {
        emitClosureDrop(out, program, index);
    }

    std::unordered_set<std::string> callbackCancelPrototypes;
    std::unordered_set<std::string> cAbiPrototypes;
    for (const auto &function : program.functions) {
        if (function.cSymbol.has_value() && cAbiPrototypes.emplace(*function.cSymbol).second) {
            if (function.callback) {
                emitCallbackStartSignature(out, function, false);
            } else {
                emitCAbiSignature(out, function, false);
            }
            out << ";\n";
            if (function.callbackCancelSymbol.has_value() &&
                callbackCancelPrototypes.emplace(*function.callbackCancelSymbol).second) {
                emitCallbackCancelSignature(out, *function.callbackCancelSymbol, false);
                out << ";\n";
            }
        }
    }
    if (std::any_of(program.functions.begin(), program.functions.end(),
                    [](const FirFunction &function) { return function.cSymbol.has_value(); })) {
        out << '\n';
    }

    for (std::size_t index = 0; index < program.functions.size(); ++index) {
        if (program.functions[index].callback) {
            continue;
        }
        if (program.functions[index].task &&
            taskSuspensionCount(program.functions[index]) != 0) {
            continue;
        }
        emitSignature(out, program, index);
        out << ";\n";
    }
    for (const auto function : functionValueUses) {
        emitFunctionValueAdapterPrototype(out, program, function);
    }
    for (const auto &[function, extras] : variadicCalls) {
        emitVariadicWrapperSignature(out, program, function, extras);
        out << ";\n";
    }
    out << '\n';
    emitDataSymbolMacros(out, program);
    emitDataSymbols(out, program);

    for (std::size_t index = 0; index < program.functions.size(); ++index) {
        emitTaskFrameDefinition(out, program, index);
    }
    for (std::size_t index = 0; index < program.functions.size(); ++index) {
        emitTaskSupportPrototypes(out, program, index);
    }
    if (std::any_of(program.functions.begin(), program.functions.end(),
                    [](const FirFunction &function) { return function.task; })) {
        out << '\n';
    }
    for (std::size_t index = 0; index < program.functions.size(); ++index) {
        emitBlockingWorkDefinitions(out, program, index, sourcePath);
    }
    for (std::size_t index = 0; index < program.functions.size(); ++index) {
        emitCallbackWorkDefinitions(out, program, index, sourcePath);
    }
    for (std::size_t index = 0; index < program.functions.size(); ++index) {
        emitTaskSupport(out, program, index, sourcePath);
    }

    for (const auto &use : contractUses) {
        emitContractAdapters(out, program, use);
    }
    for (const auto function : functionValueUses) {
        emitFunctionValueAdapter(out, program, function);
    }
    for (const auto &[function, extras] : variadicCalls) {
        emitVariadicWrapper(out, program, function, extras, sourcePath);
    }

    for (std::size_t index = 0; index < program.functions.size(); ++index) {
        const auto &function = program.functions[index];
        if (function.task && taskSuspensionCount(function) != 0) {
            continue;
        }
        if (function.callback) {
            continue;
        }
        if (!function.hasBody) {
            emitImportedFunction(out, program, index, sourcePath);
            if (index + 1 != program.functions.size()) {
                out << '\n';
            }
            continue;
        }
        emitSignature(out, program, index);
        out << " {\n";
        const auto frameless = firFunctionOmitsFrame(program, index);
        if (!frameless) {
            out << "    fdn_frame fdn_frame_current;\n";
            const auto traceSource =
                function.sourcePath.empty() ? sourcePath : function.sourcePath;
            const auto framePackage = function.packageName.empty()
                                          ? std::string_view("main")
                                          : std::string_view(function.packageName);
            out << "    fdn_frame_push(&fdn_frame_current, " << cString(framePackage) << ", "
                << cString(traceFunctionName(function)) << ", " << cString(traceSource) << ", "
                << function.sourceSpan.line << ", " << function.sourceSpan.column << ");\n";
        }
        if (function.closure) {
            const auto hasCaptures = std::any_of(
                function.locals.begin(), function.locals.end(),
                [](const FirLocal &local) { return local.capture; });
            if (hasCaptures) {
                out << "    struct " << closureEnvironmentName(program, index)
                    << " *fdn_env_data = (struct "
                    << closureEnvironmentName(program, index) << " *)fdn_env;\n";
                if (changesCaptures(function)) {
                    out << "    if (fdn_env_data->fdn_capture_guard != 0) {\n";
                    out << "        fdn_panic_cstr(\"closure called again while it changes its "
                           "captures\");\n";
                    out << "    }\n";
                    out << "    fdn_env_data->fdn_capture_guard = 1;\n";
                }
            } else {
                out << "    (void)fdn_env;\n";
            }
        }
        FunctionEmitter emitter(out, program, index);
        if (frameless) {
            emitter.omitFrame();
        }
        for (const auto parameter : function.parameters) {
            out << "    (void)" << localName(function, parameter) << ";\n";
        }
        if (function.stateTransition.has_value()) {
            emitStateTransitionBody(out, program, function);
            out << "}\n";
            if (index + 1 != program.functions.size()) {
                out << '\n';
            }
            continue;
        }
        if (function.stateTimeout.has_value()) {
            emitStateTimeoutBody(out, program, function);
            out << "}\n";
            if (index + 1 != program.functions.size()) {
                out << '\n';
            }
            continue;
        }
        if (function.workflow.has_value()) {
            emitWorkflowBody(out, program, function);
            out << "}\n";
            if (index + 1 != program.functions.size()) {
                out << '\n';
            }
            continue;
        }
        bool exits;
        if (!testEntry.has_value() && index == program.main && function.diverges) {
            out << "    for (;;) {\n";
            exits = emitter.emitBlock(function.body, 2);
            out << "    }\n";
        } else {
            exits = emitter.emitBlock(function.body, 1);
        }
        if (function.returnType == voidType && !exits && changesCaptures(function)) {
            out << "    fdn_env_data->fdn_capture_guard = 0;\n";
        }
        if (function.returnType == voidType && !exits && !frameless) {
            out << "    fdn_frame_pop(&fdn_frame_current);\n";
        }
        out << "}\n";
        if (index + 1 != program.functions.size()) {
            out << '\n';
        }
    }

    for (std::size_t index = 0; index < program.functions.size(); ++index) {
        const auto &function = program.functions[index];
        if (!function.cSymbol.has_value() || !function.hasBody) {
            continue;
        }
        out << '\n';
        emitExportedWrapper(out, program, index, sourcePath);
    }
    if (libraryPackage.has_value()) {
        return out.str();
    }
    if (testEntry.has_value()) {
        emitTestMainWrapper(out, program, program.main);
    } else {
        emitMainWrapper(out, program);
    }
    return out.str();
}

FirProgram prepareFirForBackend(const FirProgram &source,
                                std::optional<FirFunctionId> entry) {
    auto input = source;
    if (entry.has_value()) {
        input.main = *entry;
    }
    Monomorphizer monomorphizer(input);
    auto program = monomorphizer.run();
    markDivergingFunctions(program);
    return program;
}

std::string emitC(const FirProgram &source, std::string_view sourcePath) {
    return emitCImpl(source, sourcePath, std::nullopt);
}

std::string emitPackageC(const FirProgram &source, std::string_view packageName,
                         std::string_view sourcePath, bool freestanding) {
    return emitCImpl(source, sourcePath, std::nullopt, packageName, freestanding);
}

std::string emitTestC(const FirProgram &source, FirFunctionId test,
                      std::string_view sourcePath) {
    if (test >= source.functions.size() || !source.functions[test].testName.has_value()) {
        internalError("test entry is not a test declaration");
    }
    return emitCImpl(source, sourcePath, test);
}

void emitCLayoutDefinitions(std::ostringstream &out, const FirProgram &program,
                            const std::vector<const FirFunction *> &exports,
                            const std::vector<const FirDataSymbol *> &data,
                            std::string_view libraryName) {
    std::unordered_set<FirStructId> layouts;
    const auto collectLayout = [&](const auto &self, const Type &type) -> void {
        if (type.kind == TypeKind::Struct && type.declaration < program.structs.size()) {
            if (!layouts.insert(type.declaration).second) {
                return;
            }
            for (const auto &member : layoutMemberTypes(program.structs[type.declaration])) {
                self(self, member);
            }
            return;
        }
        for (const auto &argument : type.arguments) {
            self(self, argument);
        }
    };
    for (const auto *function : exports) {
        collectLayout(collectLayout, function->returnType);
        for (const auto parameter : function->parameters) {
            collectLayout(collectLayout, function->locals[parameter].type);
        }
    }
    for (const auto *symbol : data) {
        collectLayout(collectLayout, symbol->type);
    }
    std::vector<FirStructId> orderedLayouts(layouts.begin(), layouts.end());
    std::sort(orderedLayouts.begin(), orderedLayouts.end());
    for (const auto id : orderedLayouts) {
        out << "typedef " << (program.structs[id].cUnion ? "union" : "struct")
            << " fdn_struct_" << id << " fdn_struct_" << id << ";\n";
        if (!libraryName.empty()) {
            out << "typedef fdn_struct_" << id << ' '
                << packageCTypeName(libraryName, program.structs[id].name) << ";\n";
        }
    }
    if (!orderedLayouts.empty()) {
        out << '\n';
    }

    std::unordered_map<std::string, Type> foundFunctionTypes;
    for (const auto *function : exports) {
        collectFunctionType(function->returnType, foundFunctionTypes);
        for (const auto parameter : function->parameters) {
            collectFunctionType(function->locals[parameter].type, foundFunctionTypes);
        }
    }
    for (const auto *symbol : data) {
        collectFunctionType(symbol->type, foundFunctionTypes);
    }
    for (const auto id : orderedLayouts) {
        for (const auto &member : layoutMemberTypes(program.structs[id])) {
            collectFunctionType(member, foundFunctionTypes);
        }
    }
    const auto functionTypes = orderFunctionTypes(std::move(foundFunctionTypes));
    for (const auto &type : functionTypes) {
        if (isCFunction(type)) {
            emitFunctionTypeDefinition(out, type);
        }
    }

    std::vector<std::size_t> dependencies(program.structs.size());
    std::vector<std::vector<FirStructId>> dependents(program.structs.size());
    for (const auto id : orderedLayouts) {
        for (const auto &member : layoutMemberTypes(program.structs[id])) {
            auto stored = member;
            while (stored.kind == TypeKind::Array && stored.arguments.size() == 1) {
                stored = stored.arguments.front();
            }
            if (stored.kind == TypeKind::Struct && layouts.contains(stored.declaration)) {
                ++dependencies[id];
                dependents[stored.declaration].push_back(id);
            }
        }
    }
    std::vector<FirStructId> ready;
    for (const auto id : orderedLayouts) {
        if (dependencies[id] == 0) {
            ready.push_back(id);
        }
    }
    for (std::size_t index{}; index < ready.size(); ++index) {
        const auto id = ready[index];
        emitStructDefinition(out, program, id, true);
        for (const auto dependent : dependents[id]) {
            if (--dependencies[dependent] == 0) {
                ready.push_back(dependent);
            }
        }
    }
    if (ready.size() != orderedLayouts.size()) {
        internalError("recursive inline type reached C header emission");
    }
}

std::vector<const FirDataSymbol *> exportedDataSymbols(const FirProgram &program,
                                                       std::optional<std::string_view> package) {
    std::vector<const FirDataSymbol *> result;
    for (const auto &symbol : program.dataSymbols) {
        if (symbol.kind != FirDataSymbolKind::Import &&
            (!package.has_value() || symbol.packageName == *package)) {
            result.push_back(&symbol);
        }
    }
    std::sort(result.begin(), result.end(), [](const auto *left, const auto *right) {
        return left->cSymbol < right->cSymbol;
    });
    return result;
}

void emitHeaderThreadLocal(std::ostringstream &out,
                           const std::vector<const FirDataSymbol *> &data) {
    if (std::none_of(data.begin(), data.end(),
                     [](const auto *symbol) { return symbol->threadLocal; })) {
        return;
    }
    out << "#if !defined(FOUNDATION_HEADER_THREAD_LOCAL)\n"
           "#if defined(__cplusplus)\n"
           "#define FOUNDATION_HEADER_THREAD_LOCAL thread_local\n"
           "#elif defined(_MSC_VER)\n"
           "#define FOUNDATION_HEADER_THREAD_LOCAL __declspec(thread)\n"
           "#else\n"
           "#define FOUNDATION_HEADER_THREAD_LOCAL _Thread_local\n"
           "#endif\n"
           "#endif\n\n";
}

std::string cHeaderDataType(const Type &type, const std::string &name,
                            const std::function<std::string(const Type &)> &named) {
    std::string dimensions;
    auto element = type;
    while (element.kind == TypeKind::Array && element.arguments.size() == 1) {
        dimensions += '[' + std::to_string(element.declaration) + ']';
        element = element.arguments.front();
    }
    return named(element) + ' ' + name + dimensions;
}

std::string emitCHeader(const FirProgram &source, bool freestanding) {
    const auto program = prepareFirForBackend(source);
    std::vector<const FirFunction *> exports;
    for (const auto &function : program.functions) {
        if (function.cSymbol.has_value() && function.hasBody && function.exported) {
            exports.push_back(&function);
        }
    }
    const auto data = exportedDataSymbols(program, std::nullopt);
    std::sort(exports.begin(), exports.end(), [](const auto *left, const auto *right) {
        return *left->cSymbol < *right->cSymbol;
    });

    std::ostringstream out;
    out << "#ifndef FOUNDATION_GENERATED_C_ABI_H\n";
    out << "#define FOUNDATION_GENERATED_C_ABI_H\n\n";
    out << "#include <stdbool.h>\n";
    out << "#include <stdint.h>\n";
    out << (freestanding ? "#include \"foundation/runtime_core.h\"\n\n"
                         : "#include \"foundation/runtime.h\"\n\n");
    emitCLayoutDefinitions(out, program, exports, data, {});
    emitHeaderThreadLocal(out, data);
    out << "#ifdef __cplusplus\n";
    out << "extern \"C\" {\n";
    out << "#endif\n\n";
    for (const auto *function : exports) {
        emitCAbiSignature(out, *function, true);
        out << ";\n";
    }
    if (!exports.empty()) {
        out << '\n';
    }
    for (const auto *symbol : data) {
        out << "extern " << (symbol->threadLocal ? "FOUNDATION_HEADER_THREAD_LOCAL " : "")
            << (symbol->kind == FirDataSymbolKind::Constant ? "const " : "")
            << cHeaderDataType(symbol->type, symbol->cSymbol,
                               [](const Type &type) { return cType(type); })
            << ";\n";
    }
    if (!data.empty()) {
        out << '\n';
    }
    out << "#ifdef __cplusplus\n";
    out << "}\n";
    out << "#endif\n\n";
    out << "#endif\n";
    return out.str();
}

std::string emitPackageCHeader(const FirProgram &source, std::string_view packageName,
                               std::string_view libraryName) {
    const auto program = specializePackageInterface(source, packageName);
    std::vector<const FirFunction *> exports;
    for (const auto &function : program.functions) {
        if (function.cSymbol.has_value() && function.hasBody && function.exported) {
            exports.push_back(&function);
        }
    }
    std::sort(exports.begin(), exports.end(), [](const auto *left, const auto *right) {
        return *left->cSymbol < *right->cSymbol;
    });

    const auto data = exportedDataSymbols(program, packageName);
    const auto guard = cHeaderGuard(libraryName);
    std::ostringstream out;
    out << "#ifndef " << guard << "\n";
    out << "#define " << guard << "\n\n";
    out << "#include <stdbool.h>\n";
    out << "#include <stddef.h>\n";
    out << "#include <stdint.h>\n";
    out << "#include \"foundation/library.h\"\n\n";
    out << "#if defined(FOUNDATION_LIBRARY_STATIC)\n";
    out << "#define FOUNDATION_LIBRARY_API\n";
    out << "#elif defined(_WIN32)\n";
    out << "#define FOUNDATION_LIBRARY_API __declspec(dllimport)\n";
    out << "#elif defined(__GNUC__) || defined(__clang__)\n";
    out << "#define FOUNDATION_LIBRARY_API __attribute__((visibility(\"default\")))\n";
    out << "#else\n";
    out << "#define FOUNDATION_LIBRARY_API\n";
    out << "#endif\n\n";

    emitCLayoutDefinitions(out, program, exports, data, libraryName);
    emitHeaderThreadLocal(out, data);

    out << "#ifdef __cplusplus\n";
    out << "extern \"C\" {\n";
    out << "#endif\n\n";
    for (const auto *function : exports) {
        out << "FOUNDATION_LIBRARY_API ";
        const auto publicType = [&](const auto &self, const Type &type) -> std::string {
            if (type.kind == TypeKind::Struct && type.declaration < program.structs.size()) {
                return packageCTypeName(libraryName, program.structs[type.declaration].name);
            }
            if ((type.kind == TypeKind::Raw || type.kind == TypeKind::RawConst ||
                 type.kind == TypeKind::View || type.kind == TypeKind::Edit) &&
                type.arguments.size() == 1) {
                const auto target = self(self, type.arguments.front());
                if (type.kind == TypeKind::RawConst || type.kind == TypeKind::View) {
                    return "const " + target + " *";
                }
                return target + " *";
            }
            return cType(type);
        };
        out << publicType(publicType, function->returnType) << ' ' << *function->cSymbol << '(';
        if (function->parameters.empty()) {
            out << "void";
        } else {
            for (std::size_t index{}; index < function->parameters.size(); ++index) {
                if (index)
                    out << ", ";
                const auto local = function->parameters[index];
                out << publicType(publicType, function->locals[local].type) << " fdn_arg_" << index;
            }
        }
        out << ')';
        out << ";\n";
    }
    if (!exports.empty()) {
        out << '\n';
    }
    for (const auto *symbol : data) {
        const auto named = [&](const Type &type) -> std::string {
            if (type.kind == TypeKind::Struct && type.declaration < program.structs.size()) {
                return packageCTypeName(libraryName, program.structs[type.declaration].name);
            }
            return cType(type);
        };
        out << "extern FOUNDATION_LIBRARY_API "
            << (symbol->threadLocal ? "FOUNDATION_HEADER_THREAD_LOCAL " : "")
            << (symbol->kind == FirDataSymbolKind::Constant ? "const " : "")
            << cHeaderDataType(symbol->type, symbol->cSymbol, named) << ";\n";
    }
    if (!data.empty()) {
        out << '\n';
    }
    out << "#ifdef __cplusplus\n";
    out << "}\n";
    out << "#endif\n\n";
    out << "#undef FOUNDATION_LIBRARY_API\n\n";
    out << "#endif\n";
    return out.str();
}

std::string packageCTypeName(std::string_view libraryName, std::string_view typeName) {
    std::string result;
    result.reserve(libraryName.size() + typeName.size() + 1);
    const auto append = [&](std::string_view value) {
        for (const auto raw : value) {
            const auto byte = static_cast<unsigned char>(raw);
            result.push_back(std::isalnum(byte) != 0 || raw == '_' ? raw : '_');
        }
    };
    append(libraryName);
    result.push_back('_');
    const auto separator = typeName.rfind('.');
    append(separator == std::string_view::npos ? typeName : typeName.substr(separator + 1));
    return result;
}

FirProgram specializePackageInterface(const FirProgram &source,
                                      std::string_view packageName) {
    Monomorphizer monomorphizer(source);
    return monomorphizer.runPackageInterface(packageName);
}

FirProgram specializeSourcePackage(const FirProgram &source, std::string_view packageName) {
    Monomorphizer monomorphizer(source);
    return monomorphizer.runSourcePackage(packageName);
}

} // namespace foundation
