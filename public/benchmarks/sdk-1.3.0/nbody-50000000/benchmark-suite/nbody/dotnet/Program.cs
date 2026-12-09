using System;

struct Body(double x, double y, double z, double vx, double vy, double vz, double mass)
{
    public double X = x, Y = y, Z = z, VX = vx, VY = vy, VZ = vz, Mass = mass;
}

static class Program
{
    static void Offset(Span<Body> bodies)
    {
        double x = 0.0, y = 0.0, z = 0.0;
        foreach (ref readonly Body item in bodies)
        {
            x += item.VX * item.Mass;
            y += item.VY * item.Mass;
            z += item.VZ * item.Mass;
        }
        ref Body sun = ref bodies[0];
        sun.VX = -x / sun.Mass;
        sun.VY = -y / sun.Mass;
        sun.VZ = -z / sun.Mass;
    }

    static void Advance(Span<Body> bodies)
    {
        for (int i = 0; i < bodies.Length; ++i)
        {
            ref Body item = ref bodies[i];
            for (int j = i + 1; j < bodies.Length; ++j)
            {
                ref Body other = ref bodies[j];
                double x = item.X - other.X, y = item.Y - other.Y, z = item.Z - other.Z;
                double squared = x * x + y * y + z * z;
                double factor = 0.01 / (squared * Math.Sqrt(squared));
                double left = other.Mass * factor, right = item.Mass * factor;
                item.VX -= x * left;
                item.VY -= y * left;
                item.VZ -= z * left;
                other.VX += x * right;
                other.VY += y * right;
                other.VZ += z * right;
            }
            item.X += 0.01 * item.VX;
            item.Y += 0.01 * item.VY;
            item.Z += 0.01 * item.VZ;
        }
    }

    static double Energy(ReadOnlySpan<Body> bodies)
    {
        double total = 0.0;
        for (int i = 0; i < bodies.Length; ++i)
        {
            ref readonly Body item = ref bodies[i];
            total += 0.5 * item.Mass * (item.VX * item.VX + item.VY * item.VY + item.VZ * item.VZ);
            for (int j = i + 1; j < bodies.Length; ++j)
            {
                ref readonly Body other = ref bodies[j];
                double x = item.X - other.X, y = item.Y - other.Y, z = item.Z - other.Z;
                total -= item.Mass * other.Mass / Math.Sqrt(x * x + y * y + z * z);
            }
        }
        return total;
    }

    static int Main(string[] args)
    {
        if (args.Length != 1 || !int.TryParse(args[0], out int count) || count < 1 || count > 50000000)
            return 2;
        var bodies = Initial();
        Offset(bodies);
        Console.WriteLine(FormattableString.Invariant($"{Energy(bodies):F9}"));
        for (int step = 0; step < count; ++step)
            Advance(bodies);
        Console.WriteLine(FormattableString.Invariant($"{Energy(bodies):F9}"));
        return 0;
    }
    static Body[] Initial() =>
    [
        new(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 39.47841760435743),
        new(4.841431442464721, -1.1603200440274284, -0.10362204447112311, 0.606326392995832, 2.81198684491626, -0.02521836165988763, 0.03769367487038949),
        new(8.34336671824458, 4.124798564124305, -0.4035234171143214, -1.0107743461787924, 1.8256623712304119, 0.008415761376584157, 0.011286326131968767),
        new(12.894369562139131, -15.111151401698631, -0.22330757889265573, 1.0827910064415354, 0.8687130181696082, -0.010832637401363653, 0.0017237240570597112),
        new(15.379697114850917, -25.919314609987964, 0.17925877295037118, 0.979090732243898, 0.5946989986476762, -0.03475595550407811, 0.0020336868699246304),
    ];
}
