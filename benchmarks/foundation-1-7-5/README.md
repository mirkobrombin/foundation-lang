# The twelve programs of the Foundation 1.7.5 article

These are the sources behind the numbers in [the article about Foundation 1.7.5](https://lang.foundation/foundation-1-7-5/).
In every language they use the same algorithm and print the same answer.

| Program | What it does |
| --- | --- |
| `tail_lcg` | Repeats one small calculation 50 million times |
| `vec_churn` | Fills and frees a list of a million numbers, 500 times |
| `collatz` | Counts the Collatz steps of every number up to a million |
| `binary_trees` | Builds and frees trees |
| `floyd` | Finds the shortest paths between 700 places |
| `mandelbrot` | Computes 1200 x 1200 points of the Mandelbrot set |
| `vec_sum` | Reads a list of a million numbers, 500 times |
| `sha256` | Hashes 32 MB |
| `sieve_50m` | Finds the prime numbers up to 50 million |
| `lru` | Reads a cache of 10,000 entries 5 million times |
| `quicksort_2m` | Sorts 2 million numbers |
| `queens` | Places 13 queens on a board |

`blood/main.blood` has `floyd`, `lru`, `mandelbrot`, `queens` and `sha256`. The Blood sources of the other seven
come from another project, so they are not in this folder.

## Building

```sh
foundationc build floyd.fn --backend forge -o floyd
rustc -C opt-level=3 -C overflow-checks=on -C lto=fat -C codegen-units=1 -C panic=abort floyd.rs -o floyd
blood build --release -o floyd    # with entry: "heavy.floyd.main" in package.blood
```

In the article, the number of Rust is the better of this build and one with `-C target-cpu=x86-64-v3`.

## Measuring

Run times are the median of nine or eleven runs on one core, in a different order each round.
