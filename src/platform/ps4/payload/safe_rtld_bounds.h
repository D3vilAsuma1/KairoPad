#ifndef KAIROPAD_PS4_SAFE_RTLD_BOUNDS_H
#define KAIROPAD_PS4_SAFE_RTLD_BOUNDS_H

#include <stddef.h>
#include <stdint.h>

enum KpSafeSegmentFlags {
    KP_SAFE_SEGMENT_READ  = 1u << 0,
    KP_SAFE_SEGMENT_WRITE = 1u << 1,
    KP_SAFE_SEGMENT_EXEC  = 1u << 2
};

typedef struct KpSafeSegmentRange {
    uintptr_t begin;
    uintptr_t end;
    unsigned int flags;
} KpSafeSegmentRange;

/* Overflow-safe containment check for a half-open [begin, end) range. */
static inline int
kp_safe_range_contains(uintptr_t begin, uintptr_t end,
                       uintptr_t address, size_t length)
{
    if (begin >= end || address < begin || address > end) {
        return 0;
    }

    return (uintptr_t)length <= end - address;
}

static inline int
kp_safe_range_in_segments(const KpSafeSegmentRange *segments,
                          size_t segment_count,
                          uintptr_t address,
                          size_t length,
                          unsigned int required_flags)
{
    size_t i;

    if (segments == NULL) {
        return 0;
    }

    for (i = 0u; i < segment_count; ++i) {
        if ((segments[i].flags & required_flags) == required_flags &&
            kp_safe_range_contains(segments[i].begin, segments[i].end,
                                   address, length)) {
            return 1;
        }
    }

    return 0;
}

#endif /* KAIROPAD_PS4_SAFE_RTLD_BOUNDS_H */
