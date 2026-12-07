using System.Diagnostics;
using System.Security.Cryptography;

byte[] input = File.ReadAllBytes(Path.Combine("fixtures", args[0] + ".bin"));
int rounds = int.Parse(args[1]);
byte[] result = input.AsSpan().ToArray();
if (!result.AsSpan().SequenceEqual(input))
    throw new InvalidDataException("Incorrect byte copy");
long start = Stopwatch.GetTimestamp();
for (int i = 0; i < rounds; i++)
{
    byte[] previous = result;
    result = input.AsSpan().ToArray();
    CryptographicOperations.ZeroMemory(previous);
}
long elapsed = Stopwatch.GetTimestamp() - start;
if (!result.AsSpan().SequenceEqual(input))
    throw new InvalidDataException("Incorrect byte copy");
Console.WriteLine((long)(elapsed * (1e9 / Stopwatch.Frequency)));
