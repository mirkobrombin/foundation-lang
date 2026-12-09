using System;
using System.IO;
using System.Text.Unicode;

if (args.Length != 2 || !int.TryParse(args[1], out int iterations) || iterations < 1)
    return 2;

byte[] input = File.ReadAllBytes(args[0]);
int valid = 0;
for (int iteration = 0; iteration < iterations; iteration++)
{
    if (Utf8.IsValid(input))
        valid++;
}
Console.WriteLine(valid);
return 0;
