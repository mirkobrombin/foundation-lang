using System;
using System.IO;

static ulong Sieve()
{
    const int limit = 8_000_000;
    byte[] composite = new byte[limit];
    for (int prime = 2; prime * prime < limit; prime++)
    {
        if (composite[prime] == 0)
        {
            for (int multiple = prime * prime; multiple < limit; multiple += prime)
                composite[multiple] = 1;
        }
    }
    ulong count = 0;
    for (int index = 2; index < limit; index++)
    {
        if (composite[index] == 0)
            count++;
    }
    return count;
}

static ulong Matrix()
{
    const int size = 448;
    ulong[] left = new ulong[size * size];
    ulong[] right = new ulong[size * size];
    for (int index = 0; index < size * size; index++)
    {
        left[index] = (ulong)(index % 29);
        right[index] = (ulong)((index * 3 + 7) % 31);
    }
    ulong total = 0;
    for (int row = 0; row < size; row++)
    {
        for (int column = 0; column < size; column++)
        {
            ulong dot = 0;
            for (int k = 0; k < size; k++)
                dot += left[row * size + k] * right[column * size + k];
            total += dot;
        }
    }
    return total;
}

static ulong Mandelbrot()
{
    ulong total = 0;
    for (int y = 0; y < 900; y++)
    {
        double ci = (y - 450) / 512.0;
        for (int x = 0; x < 1200; x++)
        {
            double cr = (x - 770) / 512.0;
            double zr = 0;
            double zi = 0;
            ulong count = 0;
            while (count < 60 && zr * zr + zi * zi <= 4.0)
            {
                double next = zr * zr - zi * zi + cr;
                zi = 2.0 * zr * zi + ci;
                zr = next;
                count++;
            }
            total += count;
        }
    }
    return total;
}

static ulong Decimal(string path)
{
    byte[] input = File.ReadAllBytes(path);
    ulong total = 0;
    ulong value = 0;
    foreach (byte byteValue in input)
    {
        if (byteValue == 10)
        {
            total += value;
            value = 0;
        }
        else
        {
            value = value * 10 + (ulong)(byteValue - 48);
        }
    }
    return total;
}

string name = args[0];
ulong result = name switch
{
    "sieve" => Sieve(),
    "matrix" => Matrix(),
    "mandelbrot" => Mandelbrot(),
    "decimal" => Decimal(args[1]),
    _ => throw new ArgumentException("Unknown benchmark")
};
Console.WriteLine($"{name} {result}");
