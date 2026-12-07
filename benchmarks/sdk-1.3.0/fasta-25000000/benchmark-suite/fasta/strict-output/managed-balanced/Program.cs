using System.Globalization;

sealed class FastaWriter(Stream output)
{
    private readonly byte[] data = new byte[65536];
    private int used;

    public void Flush()
    {
        output.Write(data.AsSpan(0, used));
        used = 0;
    }

    private Span<byte> Reserve(int length)
    {
        if (used > data.Length - length) Flush();
        Span<byte> reserved = data.AsSpan(used, length);
        used += length;
        return reserved;
    }

    public void Header(ReadOnlySpan<byte> value)
    {
        Flush();
        output.Write(value);
    }

    public void Repeat(ulong length, ReadOnlySpan<byte> template)
    {
        int position = 0;
        ulong periodBases = (ulong)template.Length * 60;
        if (length >= periodBases)
        {
            byte[] period = new byte[template.Length * 61];
            for (int row = 0; row < template.Length; ++row)
            {
                FillRepeat(period.AsSpan(row * 61, 61), template, ref position);
            }
            while (length >= periodBases)
            {
                period.CopyTo(Reserve(period.Length));
                length -= periodBases;
            }
        }
        while (length != 0)
        {
            int width = (int)Math.Min(length, 60);
            FillRepeat(Reserve(width + 1), template, ref position);
            length -= (uint)width;
        }
    }

    private static void FillRepeat(Span<byte> line, ReadOnlySpan<byte> template, ref int position)
    {
        for (int column = 0; column < line.Length - 1; ++column)
        {
            line[column] = template[position++];
            if (position == template.Length) position = 0;
        }
        line[^1] = 10;
    }

    public void Weighted(ulong length, ReadOnlySpan<byte> symbols, ReadOnlySpan<double> weights, ref uint seed)
    {
        Span<double> limits = stackalloc double[15];
        double cumulative = 0;
        for (int i = 0; i < weights.Length; ++i)
        {
            cumulative += weights[i];
            limits[i] = cumulative;
        }
        bool iub = weights.Length == 15;
        while (length != 0)
        {
            int width = (int)Math.Min(length, 60);
            Span<byte> line = Reserve(width + 1);
            for (int column = 0; column < width; ++column)
            {
                seed = (seed * 3877 + 29573) % 139968;
                double sample = seed / 139968.0;
                int selected = iub && sample >= limits[3]
                    ? IubTail(sample, limits)
                    : (sample >= limits[0] ? 1 : 0) +
                      (sample >= limits[1] ? 1 : 0) +
                      (sample >= limits[2] ? 1 : 0);
                line[column] = symbols[selected];
            }
            line[width] = 10;
            length -= (uint)width;
        }
    }

    private static int IubTail(double sample, ReadOnlySpan<double> limits)
    {
        if (sample < limits[9]) {
            if (sample < limits[6]) {
                if (sample < limits[5]) {
                    if (sample < limits[4]) {
                        return 4;
                    }
                    return 5;
                }
                return 6;
            }
            if (sample < limits[8]) {
                if (sample < limits[7]) {
                    return 7;
                }
                return 8;
            }
            return 9;
        }
        if (sample < limits[12]) {
            if (sample < limits[11]) {
                if (sample < limits[10]) {
                    return 10;
                }
                return 11;
            }
            return 12;
        }
        if (sample < limits[13]) {
            return 13;
        }
        return 14;
    }
}

static class Program
{
    static int Main(string[] args)
    {
        if (args.Length != 1 || !ulong.TryParse(args[0], NumberStyles.None, CultureInfo.InvariantCulture, out ulong n)
            || n > 25000000) return 2;
        var writer = new FastaWriter(Console.OpenStandardOutput());
        uint seed = 42;
        writer.Header(">ONE Homo sapiens alu\n"u8);
        writer.Repeat(2 * n, "GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA"u8);
        writer.Header(">TWO IUB ambiguity codes\n"u8);
        writer.Weighted(3 * n, "acgtBDHKMNRSVWY"u8, [
            0.27, 0.12, 0.12, 0.27, 0.02, 0.02, 0.02, 0.02,
            0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02
        ], ref seed);
        writer.Header(">THREE Homo sapiens frequency\n"u8);
        writer.Weighted(5 * n, "acgt"u8, [
            0.3029549426680, 0.1979883004921, 0.1975473066391, 0.3015094502008
        ], ref seed);
        writer.Flush();
        return 0;
    }
}
