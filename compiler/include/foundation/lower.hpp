#ifndef FOUNDATION_LOWER_HPP
#define FOUNDATION_LOWER_HPP

#include "foundation/ast.hpp"
#include "foundation/fir.hpp"
#include "foundation/sema.hpp"

namespace foundation {

[[nodiscard]] FirProgram lower(const Program &program, const SemanticModel &model);

// Reports whether a function can never appear in a trace: its body performs no call, no checked
// operation, no panic, and no operation that can fail, so generated code may omit its frame.
[[nodiscard]] bool firFunctionOmitsFrame(const FirProgram &program, FirFunctionId function);

} // namespace foundation

#endif
