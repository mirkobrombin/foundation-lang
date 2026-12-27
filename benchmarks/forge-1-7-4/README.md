# The nine programs of the Forge 1.7.4 article

These are the sources behind the numbers in [Foundation 1.7.4 rebuilds a small program in 10 ms](https://lang.foundation/forge-1-7-4/).
Every program exists in Foundation, Rust and Blood, uses the same algorithm in the three languages and prints the same answer.
`bodies` and `spectral` print a decimal number, and its last digits can differ.

| Program | Argument | What it does |
| --- | --- | --- |
| `names` | 3000000 | Counts names in a map |
| `calls` | 38 | Calls a recursive function |
| `matrix` | 60 | Multiplies matrices of decimal numbers |
| `spectral` | 10 | Finds the spectral norm of a matrix |
| `sieve` | 1500 | Finds prime numbers |
| `sort` | 30 | Sorts whole numbers |
| `fannkuch` | 10 | Reverses parts of small arrays |
| `bodies` | 5000000 | Moves planets |
| `boxes` | 60 | Builds and frees trees |

## Building

```sh
foundationc build names.fn --backend forge -o names
foundationc build names.fn -o names    # with LLVM
rustc -C opt-level=3 -C overflow-checks=on -C lto=fat -C codegen-units=1 -C panic=abort names.rs -o names
BLOOD_CPU=generic blood build -o names
```

`spectral` uses the package `vec`, so run `foundationc package fetch .` in its folder first, then `foundationc build .` with the same options.
In the article, the number of Rust is the better of this build and one with `-C target-cpu=x86-64-v3`. For Blood there are two
numbers: plain `blood build`, which writes code for the processor of the machine, and the best of that build, the one above and
one with `--opt 3 --lto full`.

## Measuring

Run times are the median CPU time of nine runs on one core, in a different order each round. Build times are the median of five
builds, each after a change in the source: with Forge for Foundation, with `opt-level=3` and without LTO for Rust, and the
quicker of `blood build` and `blood build --dev` for Blood.
