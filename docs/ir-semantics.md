# Foundation IR semantics

Foundation IR (FIR) is the typed, monomorphized program exchanged between front-end
semantic analysis and the LLVM, C11, and JavaScript backends. This page describes the
executable model used by the backends and the differential conformance suite. It is a
working specification of the current repository implementation.

## Program structure

A `firProgram` contains:

- `structs`, `enums`, `contracts`, and `attributeDeclarations`;
- `functions`, each with its own expression, statement, and block arenas;
- `dataSymbols` for package-level data, and `main`, the entry function index;
- target properties: architecture name, Windows flag, and pointer width.

Names are already resolved. Types are `semanticType` values with a kind, an optional
declaration index for nominal types, and generic arguments. A function owns its locals,
expressions, statements, and blocks by index.

## Values and expressions

Each `firExpression` carries a value, a type, and a source span. Expression forms include:

- literals: integer, floating point, boolean, string, and fixed arrays;
- storage access: local read, address/read, move, owner pointer, field, index, raw pointer;
- calls: free function, function value, contract/constrained dispatch, builtins (`len`,
  `panic`, `print`, conversions, memory and pointer builtins), and C callbacks;
- aggregates: struct literal, enum value, match expression, conditional expression;
- concurrency: spawn, task wait, blocking and callback calls, channels, select;
- operators: unary, ownership (view/edit/own), and binary arithmetic, comparison,
  bitwise, and logical operations.

Evaluation order follows source order. `&&` and `||` short-circuit. Ownership operations
lend or move values under the rules checked by the front end; a move clears the source
storage so later lexical cleanup is inert. Struct literals initialize fields in source
order. A field read from a value with a destructor may move the field and clean up the
container as described by the ownership pass.

## Statements and control flow

Statements are blocks of:

- `Variable` (bind a local from an expression), `LetElse` (bind or run an else block),
  `ResultElse` (unwrap a Result or run an else block);
- `Assignment` (plain or compound assignment to a place);
- `Expression` and `Discard` (evaluate and optionally drop the result);
- `Return` (return a value and run drops), `If`, `While`, `For`, `Break`, `Continue`,
  `Select`, and `Unsafe`;
- structured destructuring of value structs.

Blocks own a list of statement indices and a drop list for values declared in the block.
Statements are executed in list order. A branch selects one continuation. A loop repeats
its condition before each iteration. A `Return` exits the function after running the
current scopes' drops. `break` and `continue` end the current iteration path and run the
appropriate drops.

## Checked operations

Integer arithmetic (`+`, `-`, `*`, unary `-`), division, remainder, shifts, and indexed
access are checked. Overflow, underflow, division or remainder by zero, invalid shift
counts, and out-of-bounds indices terminate through the runtime panic path with the active
source location. Generated LLVM uses `llvm.*.with.overflow` intrinsics and explicit
comparisons; generated C calls the `fdn_<type>_*_at` helpers; JavaScript emits explicit
range and bounds checks.

Language 2 proof elision marks an FIR expression as proved after the kernel discharges its
obligation. The LLVM emitter uses the corresponding unchecked instruction and the C
emitter uses the corresponding casted C operator; all other expressions keep their
checks.

## Calls and effects

A call evaluates its arguments, applies the ownership conversions, invokes the target,
and produces its result value. Calls to tasks suspend according to the task runtime.
Foreign C functions have no FIR body; their ABI declarations and callbacks follow the C
ABI contract. Builtins lower directly: `len` reads the length component of a sequence or
string, `panic` terminates, `sizeOf`/`alignOf`/`needsDrop` are compile-time constants for the target.

## Backend contract

All three backends must produce the same observable behavior for a program without
undefined behavior and without backend-specific host APIs:

- the same return status from `main` and the same standard output;
- the same panic behavior for checked operations (non-zero failure exit on the host);
- the same drop order for owned values;
- the same task and cancellation results for host-supported targets.

The differential suite in `tests/differential/` exercises a set of accepted fixtures on
LLVM, C11, and JavaScript and compares their output and failure behavior.
