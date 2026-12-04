#include <stddef.h>

size_t book_first_line_boundary(const unsigned char *source, size_t size)
{
    size_t index = 0;
    while (index < size && source[index] != '\n')
        ++index;
    return index;
}
