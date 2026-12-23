#include "sample_layout.h"

int main(void) {
    for (unsigned i = 0; i < 256; ++i) {
        sample_layout_Packet packet = sample_layout_make((uint8_t)i);
        for (unsigned j = 0; j < 3; ++j) {
            if (packet.Bytes[j] != i) return 1;
        }
        if (!packet.Flags[0] || packet.Flags[1]) return 2;
        if (packet.Weight != 0.5f) return 3;
    }
    return 0;
}
