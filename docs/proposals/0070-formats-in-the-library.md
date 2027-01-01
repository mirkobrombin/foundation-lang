# 0070: TOML, YAML, CSV and command lines in the standard library

Status: accepted

## User problem

Most programs read a configuration file, a table or their own arguments. Until now each of these
needed a package: one had to know that it exists, add it, and choose a version.

## Design

Four modules join the standard library:

- `std.toml` reads TOML 1.0 and changes it in place.
- `std.yaml` reads and writes YAML 1.2.
- `std.csv` reads and writes comma-separated values, whole or in parts.
- `std.cli` reads command lines with commands, options and arguments, and writes their help.

They come from the registry packages with the same names and keep their functions. Lists are
`std.array` arrays, and dates are `std.date` stamps. `text.Builder` gains `Add` and `Take`, which
panic on a closed builder instead of giving a `Result`.

An import that finds no package tells where it is. `import toml` names `std.toml`, and
`import regex` shows the line that adds the registry package. The SDK carries the list of packages.

## Not included

Regular expressions stay in the `regex` package, because its Unicode tables are large. Databases,
network protocols and compression stay in the registry as well.

## Compatibility

The change adds names and removes none. A program that uses the packages works as before. A project
with a package of its own named `toml` is not affected, because these modules are under `std`.
