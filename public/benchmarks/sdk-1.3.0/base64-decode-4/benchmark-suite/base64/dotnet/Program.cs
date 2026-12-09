using System.Diagnostics;

string path = Path.Combine("fixtures", args[1]);
byte[] raw = File.ReadAllBytes(path + ".bin");
string encoded = File.ReadAllText(path + ".b64");
int rounds = int.Parse(args[2]);

if (args[0] == "encode")
{
    string result = Convert.ToBase64String(raw);
    if (result != encoded)
        throw new InvalidDataException("Incorrect encoding");
    long start = Stopwatch.GetTimestamp();
    for (int i = 0; i < rounds; i++)
        result = Convert.ToBase64String(raw);
    long elapsed = Stopwatch.GetTimestamp() - start;
    if (result != encoded)
        throw new InvalidDataException("Incorrect encoding");
    Console.WriteLine((long)(elapsed * (1e9 / Stopwatch.Frequency)));
}
else
{
    byte[] result = Convert.FromBase64String(encoded);
    if (!result.AsSpan().SequenceEqual(raw))
        throw new InvalidDataException("Incorrect decoding");
    long start = Stopwatch.GetTimestamp();
    for (int i = 0; i < rounds; i++)
        result = Convert.FromBase64String(encoded);
    long elapsed = Stopwatch.GetTimestamp() - start;
    if (!result.AsSpan().SequenceEqual(raw))
        throw new InvalidDataException("Incorrect decoding");
    Console.WriteLine((long)(elapsed * (1e9 / Stopwatch.Frequency)));
}
