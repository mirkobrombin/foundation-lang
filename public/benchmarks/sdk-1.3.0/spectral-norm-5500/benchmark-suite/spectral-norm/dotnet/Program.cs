using System.Globalization;

static void Product(double[] dst, double[] src, bool transpose)
{
    for (int row = 0; row < dst.Length; ++row)
    {
        double r = row;
        double denominator = r * (r + 1.0) * 0.5 + (transpose ? 0.0 : r) + 1.0;
        double delta = r + (transpose ? 2.0 : 1.0);
        double sum = 0.0;
        foreach (double value in src)
        {
            sum += value / denominator;
            denominator += delta;
            delta += 1.0;
        }
        dst[row] = sum;
    }
}

static void Gram(double[] dst, double[] src, double[] scratch)
{
    Product(scratch, src, false);
    Product(dst, scratch, true);
}

static double SpectralNorm(int size)
{
    double[] u = new double[size];
    double[] v = new double[size];
    double[] scratch = new double[size];
    Array.Fill(u, 1.0);
    for (int iteration = 0; iteration < 10; ++iteration)
    {
        Gram(v, u, scratch);
        Gram(u, v, scratch);
    }
    double uv = 0.0;
    double vv = 0.0;
    for (int i = 0; i < size; ++i)
    {
        uv += u[i] * v[i];
        vv += v[i] * v[i];
    }
    return Math.Sqrt(uv / vv);
}

int size = int.Parse(args[0], CultureInfo.InvariantCulture);
if (size < 1 || size > 8192)
    return 2;
Console.WriteLine(SpectralNorm(size).ToString("G17", CultureInfo.InvariantCulture));
return 0;
