# 0054: Text of every script

Status: accepted

## User problem

`std.unicode` reads single code points. A program that shows or edits text also needs to know where a
character that a reader sees ends, where a line can end, and which letters go to the left. Foundation
UI drew only the letters of its own fonts, and a field could only be written at its end.

## Design

`std.unicode` gets `CharacterEnds`, `WordEnds`, `LineEnds`, `GoesLeft` and `ReadDirections`, by the
Unicode Standard Annexes 29, 14 and 9. The tables are one Foundation source of 71 KB that
`tools/unicode/generate.py` makes from the Unicode Character Database. The package stays free of C and
works on every target, WebAssembly included.

`foundation.ui` puts lines, selection, caret, undo and input methods on top of it, in one place for
windows, canvases and tests. `Session.KeyDown` gets keys with the names of the held ones.

A window shapes and draws the letters that its own fonts do not have with HarfBuzz. The SDK ships it as
`runtime/native/<processor>-<system>/libfoundation_letters.a`, which needs only the C library. The
compiler looks there for every library of a `native_link`, and gives the linker `-lNAME` when the SDK
has none. HarfBuzz is not in the repository. The build takes its release and checks the hash.

On a canvas the browser measures and draws the same letters, so the program does not grow.

## Compatibility

`Session.PressKey` and `KeyPressed` keep their meaning for keys without a held one. The program of a
page now imports two functions from `window.mjs`, so the two files must be of the same version.

## Diagnostics

A window that cannot find a font shows the empty box of its own font. A build without the network says
which variable names a local copy of HarfBuzz.

## Implementation

The new files of `std.unicode` are `letters.fn`, `clusters.fn`, `lines.fn`, `directions.fn` and
`properties.fn`. `foundation.ui` gets `sheet.fn` for lines and `pen.fn` for editing. The provider
`providers/window` gets `letters/letters.cc`, built by `cmake/WindowLetters.cmake`, and the compiler
finds the libraries of the SDK in `driver_library.fn`.

## Tests

`tests/std/unicode.fn` runs a part of the 883,996 cases that Unicode publishes for version 17.
`tools/unicode/cases.py` makes the file with all of them. `tests/cases/accept/ui-writing.fn` edits text
without a window. `providers.window.letters` and `providers.window.page-letters-picture` compare Arabic,
Hebrew, Devanagari, Thai, Japanese and emoji with one picture, and the second one also writes in the
page, with an input method too.

## Alternatives

- HarfBuzz compiled to WebAssembly would add its code and fonts for every script to each page.
- FreeType and ICU do the same work with more code and data to ship.
- A dictionary for Thai, Lao, Khmer and Burmese has to be kept up to date and is larger than the tables.
