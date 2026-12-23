#include "sample_bridge.h"

#include <string.h>

static int32_t increment(int32_t value) {
    return value + 1;
}

int main(void) {
    fdn_string label = sample_bridge_label();
    fdn_string name = sample_bridge_greeting(&label);
    fdn_string_drop(&label);
    sample_bridge_shout(&name);
    sample_bridge_shout(&name);
    if (sample_bridge_length(&name) != 14 || memcmp(name.data, "hello bridge!!", 14)) return 1;
    fdn_string_drop(&name);

    sample_bridge_Point point = sample_bridge_make_point(18, 19);
    if (!point.Ready || point.X != 18 || point.Y != 19) return 2;
    sample_bridge_move(&point, 3);
    if (sample_bridge_sum(&point) != 40) return 3;
    int32_t value = point.X;
    sample_bridge_count(&value);
    if (value != 22) return 4;
    bool flag = false;
    if (sample_bridge_raise(&flag) || !flag) return 5;
    return sample_bridge_apply(increment, 41) == 42 ? 0 : 6;
}
