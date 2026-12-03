# Standard input and output

`std.io` reads and writes process standard streams.

`WriteStdoutText` and `WriteStderrText` write UTF-8 text without adding a line
terminator. `WriteStdoutBytes` and `WriteStderrBytes` write arbitrary bytes.

`ReadStdinLine` reads one UTF-8 line without its line terminator. It returns
`None` after end of input and rejects lines larger than 1 MiB.

`ReadStdinText` reads standard input to its end as one UTF-8 string. It rejects input larger than
the given limit with `TooLarge` and input that is not valid UTF-8 with `InvalidUTF8`.

`ReadStdinBytes(limit)` reads up to `limit` bytes without text conversion and
blocks until they arrive. The result is shorter than `limit` only at end of
input and is empty when no byte remains. It shares the buffer of
`ReadStdinLine`, so the two can be mixed on one stream.
