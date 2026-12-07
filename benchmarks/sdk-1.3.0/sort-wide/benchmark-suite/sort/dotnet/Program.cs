using System;
using System.Buffers.Binary;
using System.Diagnostics;
using System.IO;

static ulong[] Read(string path)
{
    byte[] bytes = File.ReadAllBytes(path);
    if (bytes.Length != 800000) throw new InvalidDataException(path);
    ulong[] values = new ulong[bytes.Length / 8];
    for (int i = 0; i < values.Length; i++)
        values[i] = BinaryPrimitives.ReadUInt64LittleEndian(bytes.AsSpan(i * 8));
    return values;
}

string profile = args[0];
ulong[] input = Read($"fixtures/{profile}.in");
ulong[] expected = Read($"fixtures/{profile}.out");
ulong[] values = new ulong[input.Length];
for (int i = 0; i < 13; i++)
{
    input.CopyTo(values, 0);
    long start = Stopwatch.GetTimestamp();
    Array.Sort(values);
    long elapsed = Stopwatch.GetTimestamp() - start;
    if (!values.AsSpan().SequenceEqual(expected))
        throw new InvalidDataException("incorrectly sorted output");
    Console.WriteLine($"{profile} {elapsed * 1000000000 / Stopwatch.Frequency}");
}
