#ifndef KAIROPAD_PROFILE_LOADER_H
#define KAIROPAD_PROFILE_LOADER_H

#include "kairopad/game_detector.h"
#include "kairopad/mapper.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KP_PROFILE_PATH_CAP 160u
#define KP_PROFILE_ID_CAP 48u
#define KP_PROFILE_NAME_CAP 96u

/* Bound the lifetime de-duplication table; when full, remote lookups fail closed. */
#define KP_PROFILE_REMOTE_ATTEMPT_CAP 32u

typedef enum KpLoadedProfileSource {
    KP_PROFILE_SOURCE_GAME_LOCAL = 1,
    KP_PROFILE_SOURCE_REMOTE_CACHE = 2,
    KP_PROFILE_SOURCE_DEFAULT = 3,
    KP_PROFILE_SOURCE_BUILTIN = 4
} KpLoadedProfileSource;

typedef struct KpLoadedProfile {
    KpProfile profile;
    char profile_id[KP_PROFILE_ID_CAP];
    char display_name[KP_PROFILE_NAME_CAP];
    KpLoadedProfileSource source;
} KpLoadedProfile;

typedef enum KpProfileLoadResult {
    KP_PROFILE_LOAD_ERROR = -1,
    KP_PROFILE_LOAD_OK = 0
} KpProfileLoadResult;

/*
 * Platform adapter contract:
 * - load_and_decode() reads a bounded JSON file, calls the profile JSON
 *   decoder with expected_game (NULL for default.json), checks all metadata,
 *   copies the result into 'out', and returns 0 only for a complete profile.
 * - fetch_verified_remote() first checks a verified local cache, then may
 *   perform at most one network lookup per (app_id, title_id) identity for
 *   this loader's lifetime. It MUST verify the signed manifest, SHA-256,
 *   allowed HTTPS origin, size limits and profile schema before returning 0.
 *   It should atomically cache verified bytes before returning success.
 * - resolve_game_filename() must return a NUL-terminated basename. The core
 *   independently validates the basename before joining it to the directory.
 *
 * These callbacks are intentionally separate from the pure host-tested core.
 */
typedef int (*KpProfileLoadPathFn)(void *context,
                                   const char *path,
                                   const KpDetectedGame *expected_game,
                                   KpLoadedProfile *out);
typedef int (*KpProfileResolveFilenameFn)(void *context,
                                           const KpDetectedGame *game,
                                           char *filename,
                                           size_t filename_capacity);
typedef int (*KpProfileFetchRemoteFn)(void *context,
                                      const KpDetectedGame *game,
                                      KpLoadedProfile *out);
typedef void (*KpProfileLogFn)(void *context, const char *message,
                               const char *detail);

typedef struct KpProfileLoader {
    char profile_directory[KP_PROFILE_PATH_CAP];
    KpProfileLoadPathFn load_and_decode;
    KpProfileResolveFilenameFn resolve_game_filename;
    KpProfileFetchRemoteFn fetch_verified_remote;
    KpProfileLogFn log;
    void *context;
    KpDetectedGame remote_attempted_games[KP_PROFILE_REMOTE_ATTEMPT_CAP];
    uint8_t remote_attempt_count;
} KpProfileLoader;

int kp_profile_loader_init(KpProfileLoader *loader,
                           const char *profile_directory,
                           KpProfileLoadPathFn load_and_decode,
                           KpProfileResolveFilenameFn resolve_game_filename,
                           KpProfileFetchRemoteFn fetch_verified_remote,
                           KpProfileLogFn log,
                           void *context);

KpProfileLoadResult kp_profile_loader_load(KpProfileLoader *loader,
                                           const KpDetectedGame *game,
                                           KpLoadedProfile *out);

#ifdef __cplusplus
}
#endif
#endif
