static ulong Matrix()
{
    const int size = 448;
    byte[] left = new byte[size * size];
    byte[] right = new byte[size * size];
    for (int index = 0; index < size * size; index++)
    {
        left[index] = (byte)(index % 29);
        right[index] = (byte)((index * 3 + 7) % 31);
    }
    ulong total = 0;
    for (int row = 0; row < size; row++)
    {
        for (int column = 0; column < size; column++)
        {
            ulong dot = 0;
            for (int k = 0; k < size; k++)
                dot += (ulong)left[row * size + k] * right[column * size + k];
            total += dot;
        }
    }
    return total;
}

System.Console.WriteLine($"matrix {Matrix()}");
