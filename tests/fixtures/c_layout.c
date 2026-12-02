#include <stddef.h>
#include <stdint.h>

struct timestamp {
    int64_t seconds;
    int64_t nanoseconds;
};

struct file_status {
    uint64_t device;
    uint32_t mode;
    uint8_t flags;
    uint8_t name[5];
    struct timestamp modified;
    int64_t spare[3];
};

void foundation_native_status(struct file_status *status) {
    status->device = 7;
    status->name[0] = 'f';
    status->name[4] = 'n';
    status->modified.nanoseconds = 9;
    status->spare[2] = 11;
}

size_t foundation_native_layout(int32_t which) {
    switch (which) {
    case 0:
        return sizeof(struct file_status);
    case 1:
        return _Alignof(struct file_status);
    case 2:
        return offsetof(struct file_status, mode);
    case 3:
        return offsetof(struct file_status, flags);
    case 4:
        return offsetof(struct file_status, name);
    case 5:
        return offsetof(struct file_status, modified);
    case 6:
        return offsetof(struct file_status, modified.nanoseconds);
    case 7:
        return offsetof(struct file_status, spare);
    default:
        return 0;
    }
}
