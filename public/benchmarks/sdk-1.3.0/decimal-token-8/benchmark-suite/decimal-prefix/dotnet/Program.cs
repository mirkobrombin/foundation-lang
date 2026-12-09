using System.Diagnostics;
using System.Globalization;

static ulong Number(string value) => ulong.Parse(value, NumberStyles.None, CultureInfo.InvariantCulture);

ulong rounds = Number(args[0]);
ulong expected = Number(args[1]);
ulong checksum = 0;
long start = Stopwatch.GetTimestamp();
for (ulong round = 0; round < rounds; round++)
{
    for (int index = 2; index < args.Length; index++)
        checksum ^= Number(args[index]);
}
long elapsed = Stopwatch.GetTimestamp() - start;
if (checksum != expected)
    throw new InvalidDataException("Incorrect checksum");
Console.WriteLine((long)(elapsed * (1e9 / Stopwatch.Frequency)));
