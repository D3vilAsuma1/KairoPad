#include "../src/platform/ps4/payload/safe_rtld_bounds.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return EXIT_FAILURE; \
    } \
} while (0)

int main(void)
{
    static const KpSafeSegmentRange segments[] = {
        { 0x0000u, 0x197au, KP_SAFE_SEGMENT_READ | KP_SAFE_SEGMENT_EXEC },
        { 0x4000u, 0x8150u, KP_SAFE_SEGMENT_READ | KP_SAFE_SEGMENT_WRITE },
        { 0xc000u, 0xc160u, KP_SAFE_SEGMENT_READ | KP_SAFE_SEGMENT_WRITE }
    };

    CHECK(kp_safe_range_in_segments(segments, 3u, 0x0000u, 1u,
                                    KP_SAFE_SEGMENT_READ));
    CHECK(kp_safe_range_in_segments(segments, 3u, 0x196au, 16u,
                                    KP_SAFE_SEGMENT_EXEC));
    CHECK(!kp_safe_range_in_segments(segments, 3u, 0x196au, 16u,
                                     KP_SAFE_SEGMENT_WRITE));

    /* RELATIVE relocation values must designate an actual mapped byte.
     * One-past-end addresses and unmapped gaps are rejected. */
    CHECK(kp_safe_range_in_segments(segments, 3u, 0x4160u, 1u,
                                    KP_SAFE_SEGMENT_READ));
    CHECK(!kp_safe_range_in_segments(segments, 3u, 0x197au, 1u,
                                     KP_SAFE_SEGMENT_EXEC));
    CHECK(!kp_safe_range_in_segments(segments, 3u, 0x9000u, 1u,
                                     KP_SAFE_SEGMENT_READ));

    CHECK(kp_safe_range_in_segments(segments, 3u, 0x4310u, 8u,
                                    KP_SAFE_SEGMENT_WRITE));
    CHECK(kp_safe_range_in_segments(segments, 3u, 0xc158u, 8u,
                                    KP_SAFE_SEGMENT_WRITE));

    /* The unmapped gap between PT_LOAD #2 and PT_LOAD #3 must be rejected. */
    CHECK(!kp_safe_range_in_segments(segments, 3u, 0x9000u, 8u,
                                     KP_SAFE_SEGMENT_READ));
    CHECK(!kp_safe_range_in_segments(segments, 3u, 0x9000u, 8u,
                                     KP_SAFE_SEGMENT_WRITE));

    /* A request crossing a segment boundary is not contained in one segment. */
    CHECK(!kp_safe_range_in_segments(segments, 3u, 0x8148u, 16u,
                                     KP_SAFE_SEGMENT_WRITE));
    CHECK(!kp_safe_range_in_segments(segments, 3u, 0xc15cu, 8u,
                                     KP_SAFE_SEGMENT_WRITE));

    /* Invalid / overflowing address ranges must fail closed. */
    CHECK(!kp_safe_range_contains(UINTPTR_MAX - 7u, UINTPTR_MAX,
                                  UINTPTR_MAX - 3u, 8u));
    CHECK(!kp_safe_range_contains(0x100u, 0x100u, 0x100u, 0u));
    CHECK(!kp_safe_range_in_segments(NULL, 3u, 0x4000u, 1u,
                                     KP_SAFE_SEGMENT_READ));

    puts("KairoPad Safe RTLD bounds tests: all tests passed");
    return EXIT_SUCCESS;
}
