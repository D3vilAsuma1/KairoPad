#ifndef KAIROPAD_PROFILE_JSON_H
#define KAIROPAD_PROFILE_JSON_H

#include "kairopad/profile_loader.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Hard limit for a single profile document, including whitespace. */
#define KP_PROFILE_JSON_MAX_BYTES 16384u

/* Keep community profiles at or below the currently validated 4096x gain. */
#define KP_PROFILE_JSON_MAX_SENSITIVITY_Q8 1048576u

typedef enum KpProfileJsonResult {
    KP_PROFILE_JSON_OK = 0,
    KP_PROFILE_JSON_ERROR_ARGUMENT = -1,
    KP_PROFILE_JSON_ERROR_TOO_LARGE = -2,
    KP_PROFILE_JSON_ERROR_SYNTAX = -3,
    KP_PROFILE_JSON_ERROR_SCHEMA = -4,
    KP_PROFILE_JSON_ERROR_GAME_MISMATCH = -5,
    KP_PROFILE_JSON_ERROR_PROFILE = -6
} KpProfileJsonResult;

/*
 * Decode the KairoPad profile schema_version 3 document into an owned
 * KpLoadedProfile. No heap allocation is performed. json_size is explicit
 * and must not exceed KP_PROFILE_JSON_MAX_BYTES.
 *
 * expected_game:
 *   - non-NULL + running: requires a matching game-specific profile
 *   - NULL (or running == 0): requires the universal game_id "*" and null
 *     title_id/app_id metadata (the default.json case)
 *
 * The decoder validates profile metadata and kp_profile_validate(). On
 * success, profile.id and profile.display_name point into out's own arrays.
 * Do not copy KpLoadedProfile by value after decoding without rebinding them.
 */
KpProfileJsonResult kp_profile_json_decode(const char *json,
                                           size_t json_size,
                                           const KpDetectedGame *expected_game,
                                           KpLoadedProfile *out);

#ifdef __cplusplus
}
#endif
#endif
