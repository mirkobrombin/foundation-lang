using System;

static ulong Finish(double zr, double zi, double cr, double ci, ulong count)
{
    while (count < 60 && zr * zr + zi * zi <= 4.0)
    {
        double next = zr * zr - zi * zi + cr;
        zi = 2.0 * zr * zi + ci;
        zr = next;
        count++;
    }
    return count;
}

static ulong Orbit(double cr, double ci)
{
    return Finish(cr * cr - ci * ci + cr, 2.0 * cr * ci + ci, cr, ci, 2);
}

static (ulong Left, ulong Right) Pair(double a, double b, double ci)
{
    double ar = a * a - ci * ci + a, ai = 2.0 * a * ci + ci;
    double br = b * b - ci * ci + b, bi = 2.0 * b * ci + ci;
    ulong count = 2;
    while (count < 60 && ar * ar + ai * ai <= 4.0 && br * br + bi * bi <= 4.0)
    {
        double nextA = ar * ar - ai * ai + a;
        double nextB = br * br - bi * bi + b;
        ai = 2.0 * ar * ai + ci;
        bi = 2.0 * br * bi + ci;
        ar = nextA;
        br = nextB;
        count++;
    }
    return (Finish(ar, ai, a, ci, count), Finish(br, bi, b, ci, count));
}

static bool Interior(double cr, double ci)
{
    double x = cr - 0.25, yy = ci * ci;
    double q = x * x + yy, bulb = cr + 1.0;
    return q * (q + x) < yy * 0.25 - 1e-12 || bulb * bulb + yy < 0.0625 - 1e-12;
}

ulong total = 0;
if (args.Length != 0 && args[0] == "verify")
{
    for (int y = 0; y < 900; y++)
    {
        double ci = (y - 450) / 512.0;
        for (int x = 0; x < 1200; x += 2)
        {
            double a = (x - 770) / 512.0, b = (x - 769) / 512.0;
            var (left, right) = Pair(a, b, ci);
            if (left != Finish(0, 0, a, ci, 0) || right != Finish(0, 0, b, ci, 0) ||
                (Interior(a, ci) && left != 60) || (Interior(b, ci) && right != 60))
                throw new InvalidOperationException("orbit pairing changed an escape count");
            total += left + right;
        }
    }
}
else
{
    for (int y = 0; y <= 450; y++)
    {
        double ci = (y - 450) / 512.0;
        ulong row = 0;
        for (int x = 0; x < 1200; x += 2)
        {
            double a = (x - 770) / 512.0, b = (x - 769) / 512.0;
            bool la = Interior(a, ci), lb = Interior(b, ci);
            if (la || lb)
                row += (la ? 60 : Orbit(a, ci)) + (lb ? 60 : Orbit(b, ci));
            else
            {
                var (left, right) = Pair(a, b, ci);
                row += left + right;
            }
        }
        total += y == 0 || y == 450 ? row : 2 * row;
    }
}
Console.WriteLine($"mandelbrot {total}");
