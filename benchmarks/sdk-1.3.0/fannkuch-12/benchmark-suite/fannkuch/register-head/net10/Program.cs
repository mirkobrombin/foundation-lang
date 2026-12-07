using System;

if (args.Length != 1 || !int.TryParse(args[0], out int n) || n < 2 || n > 12)
    return 2;

Span<byte> order = stackalloc byte[] {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
Span<byte> rotations = stackalloc byte[12];
rotations.Clear();
Span<byte> work = stackalloc byte[12];
int rank = n;
long maximum = 0, checksum = 0, sign = 1;
while (true)
{
    while (rank > 1)
    {
        rotations[rank - 1] = (byte)rank;
        --rank;
    }
    long flips = 0;
    byte first = order[0];
    if (first != 0)
    {
        if (order[first] == 0)
        {
            flips = 1;
        }
        else
        {
            order.CopyTo(work);
            byte head = first;
            while (head != 0)
            {
                int end = head;
                (head, work[end]) = (work[end], head);
                for (int left = 1, right = end - 1; left < right; ++left, --right)
                    (work[left], work[right]) = (work[right], work[left]);
                ++flips;
            }
        }
    }
    maximum = Math.Max(maximum, flips);
    checksum += sign * flips;
    sign = -sign;

    while (rank < n)
    {
        byte next = order[0];
        for (int index = 0; index < rank; ++index)
            order[index] = order[index + 1];
        order[rank] = next;
        if (--rotations[rank] != 0)
            break;
        ++rank;
    }
    if (rank == n)
        break;
}
Console.WriteLine($"{checksum}\nPfannkuchen({n}) = {maximum}");
return 0;
