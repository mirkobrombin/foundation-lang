# `foundation.binding`

`foundation.binding` is the shared part of a binding generator. It reads the generator request,
parses the `foundation.pii/v1` document into a typed model, and writes generated files. The
protocol it implements is specified in [package-interface.md](../package-interface.md).

```foundation
package example.generator.lines

import foundation.binding

fn main(args [String]) i32 {
    var request = match binding.ReadRequest(args) {
        Err(failure): {
            return binding.Report(failure)
        }
        Ok(value): value
    }
    var output = ""
    var index u64 = 0
    while index < request.Interface.Exports.Len() {
        const function = match request.Interface.Exports.Take(index) {
            None: panic("export slot is empty")
            Some(found): found
        }
        output = output + function.CSymbol + "\n"
        request.Interface.Exports.Restore(index, $function)
        index += 1
    }
    match binding.Write(request.Output, "symbols.txt", output) {
        Err(failure): {
            return binding.Report(failure)
        }
        Ok: {}
    }
    0
}
```

`ReadRequest` takes the program arguments, reads standard input, and returns the output directory
with the parsed `Interface`. A document whose schema major is not supported yields a `Failure` with
status 3; any other problem yields status 1. `Report` writes the failure message to standard error
and returns its status for `main`.

`Interface` holds the package identity, `Library`, `Target`, `Links`, `Layouts`, `Imports`, and
`Exports`. Exports and layouts are in declaration order, and every layout follows the layouts its
fields contain. `Items<T>` is the ordered sequence the model uses: `Take` moves a value out of its
slot and `Restore` puts it back. `TypeArgument`, `ParameterAt`, `FieldAt`, and `LayoutAt` return
copies.

`Unmapped` applies a type mapping to every layout field, export result, and export parameter and
returns the first subject the mapping rejects. `FunctionTypes` collects the distinct function
types of the boundary in key order, and `FunctionTypeNumber` names one of them.

`Write` creates parent directories and writes one file whose location is relative to the output
directory and cannot leave it. `StaticLibraryPath` returns the path of the static library the
compiler publishes beside the generated files. `ShortName`, `SnakeName`, `CamelName`,
`TypeName`, and `Keyword` derive identifiers for the target language. `Crc32`, `Sha256Hex`, and
`Hex32` compute the stable identifiers some package formats require.
