using System;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;

string path = "fixtures/" + args[0];
byte[] input = File.ReadAllBytes(path + ".bin");
byte[] expected = File.ReadAllBytes(path + ".sha");
int rounds = int.Parse(args[1]);
byte[] digest = new byte[32];

SHA256.HashData(input, digest);
if (!digest.AsSpan().SequenceEqual(expected))
    throw new InvalidDataException("incorrect SHA-256 digest");

long start = Stopwatch.GetTimestamp();
for (int i = 0; i < rounds; i++)
    SHA256.HashData(input, digest);
long ticks = Stopwatch.GetTimestamp() - start;

if (!digest.AsSpan().SequenceEqual(expected))
    throw new InvalidDataException("incorrect SHA-256 digest");
Console.WriteLine((long)(ticks * (1000000000.0 / Stopwatch.Frequency)));
