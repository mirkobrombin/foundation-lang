using System;

static ulong Convert(ulong timestamp, ulong origin, ulong basis)
{
    return basis + (timestamp - origin) * 48000 / 1000000000;
}

ulong checksum = 0;
ulong timestamp = 1000000000000;
for (ulong index = 0; index < 120000000; index++)
{
    checksum ^= Convert(timestamp, 999999000000, 7);
    timestamp += 20833 + (index & 7);
}
Console.WriteLine($"timestamps {checksum}");
