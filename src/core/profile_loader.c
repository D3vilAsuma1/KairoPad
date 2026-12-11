#include "kairopad/profile_loader.h"
#include "kairopad/profiles.h"

#include <stdio.h>
#include <string.h>

static void log_message(KpProfileLoader *loader,
                        const char *message,
                        const char *detail)
{
    if (loader->log != NULL)
        loader->log(loader->context, message, detail != NULL ? detail : "");
}

static int bounded_length(const char *text, size_t capacity, size_t *length)
{
    const char *end;

    if (text == NULL || capacity == 0u)
        return 0;
    end = (const char *)memchr(text, '\0', capacity);
    if (end == NULL)
        return 0;
    if (length != NULL)
        *length = (size_t)(end - text);
    return 1;
}

static int copy_text(char *dst, size_t capacity, const char *src)
{
    size_t length;

    if (dst == NULL || src == NULL || capacity == 0u)
        return 0;
    length = strlen(src);
    if (length == 0u || length >= capacity)
        return 0;
    memcpy(dst, src, length + 1u);
    return 1;
}

static int valid_profile_key(const char *key, size_t capacity)
{
    size_t i;
    size_t length;

    if (!bounded_length(key, capacity, &length) || length == 0u ||
        length > 31u)
        return 0;

    for (i = 0u; i < length; ++i) {
        char c = key[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return 0;
    }
    return 1;
}

static int valid_title_id(const char *title_id, size_t capacity)
{
    size_t i;
    size_t length;

    if (!bounded_length(title_id, capacity, &length))
        return 0;
    if (length == 0u)
        return 1; /* Title ID is optional; Big App ID remains usable. */
    if (length < 4u || length >= KP_GAME_TITLE_ID_CAP)
        return 0;

    for (i = 0u; i < length; ++i) {
        char c = title_id[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '-'))
            return 0;
    }
    return 1;
}

static int valid_game_identity(const KpDetectedGame *game)
{
    return game != NULL && game->running != 0u &&
           game->app_id != KP_GAME_APP_ID_NONE &&
           valid_title_id(game->title_id, sizeof(game->title_id));
}

/* Only a simple ASCII basename ending in .json is accepted. */
static int valid_profile_filename(const char *filename, size_t capacity)
{
    static const char suffix[] = ".json";
    size_t length;
    size_t base_length;
    size_t i;

    if (!bounded_length(filename, capacity, &length) ||
        length <= sizeof(suffix) - 1u)
        return 0;
    if (memcmp(filename + length - (sizeof(suffix) - 1u),
               suffix, sizeof(suffix) - 1u) != 0)
        return 0;

    base_length = length - (sizeof(suffix) - 1u);
    if (base_length == 0u || base_length > 31u)
        return 0;

    for (i = 0u; i < base_length; ++i) {
        char c = filename[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return 0;
    }
    return 1;
}

static int make_path(char *path, size_t capacity,
                     const char *directory, const char *filename)
{
    int n;

    if (path == NULL || directory == NULL || filename == NULL ||
        capacity == 0u)
        return 0;
    n = snprintf(path, capacity, "%s/%s", directory, filename);
    return n > 0 && (size_t)n < capacity;
}

static int finalize_profile(KpLoadedProfile *candidate,
                            KpLoadedProfileSource source)
{
    if (candidate == NULL ||
        !valid_profile_key(candidate->profile_id,
                           sizeof(candidate->profile_id)) ||
        !bounded_length(candidate->display_name,
                        sizeof(candidate->display_name), NULL) ||
        candidate->display_name[0] == '\0')
        return 0;

    /* The decoder/callback may have supplied pointers into temporary memory. */
    candidate->profile.id = candidate->profile_id;
    candidate->profile.display_name = candidate->display_name;
    if (kp_profile_validate(&candidate->profile) != KP_PROFILE_OK)
        return 0;

    candidate->source = source;
    return 1;
}

static void assign_profile(KpLoadedProfile *out,
                           const KpLoadedProfile *candidate)
{
    *out = *candidate;
    /* The struct assignment copies the arrays, so rebind owned pointers. */
    out->profile.id = out->profile_id;
    out->profile.display_name = out->display_name;
}

static int load_path(KpProfileLoader *loader, const char *path,
                     const KpDetectedGame *expected_game,
                     KpLoadedProfile *out, KpLoadedProfileSource source)
{
    KpLoadedProfile candidate;

    if (loader->load_and_decode == NULL)
        return 0;

    memset(&candidate, 0, sizeof(candidate));
    if (loader->load_and_decode(loader->context, path, expected_game,
                                &candidate) != 0 ||
        !finalize_profile(&candidate, source))
        return 0;

    assign_profile(out, &candidate);
    return 1;
}

static int same_identity(const KpDetectedGame *a,
                         const KpDetectedGame *b)
{
    return a->app_id == b->app_id &&
           strcmp(a->title_id, b->title_id) == 0;
}

static int remote_was_attempted(const KpProfileLoader *loader,
                                const KpDetectedGame *game)
{
    uint32_t i;

    for (i = 0u; i < loader->remote_attempt_count; ++i) {
        if (same_identity(&loader->remote_attempted_games[i], game))
            return 1;
    }
    return 0;
}

static int mark_remote_attempted(KpProfileLoader *loader,
                                 const KpDetectedGame *game)
{
    KpDetectedGame *entry;

    if (remote_was_attempted(loader, game))
        return 0;
    if (loader->remote_attempt_count >= KP_PROFILE_REMOTE_ATTEMPT_CAP)
        return -1;

    entry = &loader->remote_attempted_games[loader->remote_attempt_count];
    memset(entry, 0, sizeof(*entry));
    entry->app_id = game->app_id;
    memcpy(entry->title_id, game->title_id, sizeof(entry->title_id));
    entry->running = 1u;
    ++loader->remote_attempt_count;
    return 1;
}

static int try_remote_profile(KpProfileLoader *loader,
                              const KpDetectedGame *game,
                              KpLoadedProfile *out)
{
    KpLoadedProfile candidate;
    int mark_result;

    if (loader->fetch_verified_remote == NULL)
        return 0;

    mark_result = mark_remote_attempted(loader, game);
    if (mark_result == 0)
        return 0; /* This exact identity already used its one remote attempt. */
    if (mark_result < 0) {
        log_message(loader, "Remote profile attempt limit reached",
                    "new remote identities disabled for this loader lifetime");
        return 0;
    }

    memset(&candidate, 0, sizeof(candidate));
    if (loader->fetch_verified_remote(loader->context, game, &candidate) != 0 ||
        !finalize_profile(&candidate, KP_PROFILE_SOURCE_REMOTE_CACHE)) {
        log_message(loader, "Remote profile unavailable/rejected", "using default");
        return 0;
    }

    assign_profile(out, &candidate);
    log_message(loader, "Loaded verified community profile", out->profile_id);
    return 1;
}

static int resolve_game_filename(KpProfileLoader *loader,
                                 const KpDetectedGame *game,
                                 char *filename,
                                 size_t filename_capacity)
{
    int resolved = -1;
    int n;

    if (loader->resolve_game_filename != NULL) {
        /* Poison the buffer so a callback that forgets NUL termination fails. */
        memset(filename, 0xA5, filename_capacity);
        resolved = loader->resolve_game_filename(loader->context, game,
                                                  filename, filename_capacity);
        if (resolved == 0 &&
            valid_profile_filename(filename, filename_capacity))
            return 1;
        if (resolved == 0)
            log_message(loader, "Rejected unsafe profile filename from index",
                        "using validated game identity instead");
    }

    if (game->title_id[0] != '\0') {
        n = snprintf(filename, filename_capacity, "%s.json", game->title_id);
    } else {
        n = snprintf(filename, filename_capacity, "APP_%08X.json",
                     (unsigned int)game->app_id);
    }
    if (n <= 0 || (size_t)n >= filename_capacity)
        return 0;
    return valid_profile_filename(filename, filename_capacity);
}

int kp_profile_loader_init(KpProfileLoader *loader,
                           const char *profile_directory,
                           KpProfileLoadPathFn load_and_decode,
                           KpProfileResolveFilenameFn resolve_game_filename_fn,
                           KpProfileFetchRemoteFn fetch_verified_remote,
                           KpProfileLogFn log,
                           void *context)
{
    if (loader == NULL || profile_directory == NULL ||
        load_and_decode == NULL)
        return -1;

    memset(loader, 0, sizeof(*loader));
    if (!copy_text(loader->profile_directory,
                   sizeof(loader->profile_directory), profile_directory))
        return -1;

    loader->load_and_decode = load_and_decode;
    loader->resolve_game_filename = resolve_game_filename_fn;
    loader->fetch_verified_remote = fetch_verified_remote;
    loader->log = log;
    loader->context = context;
    return 0;
}

KpProfileLoadResult kp_profile_loader_load(KpProfileLoader *loader,
                                           const KpDetectedGame *game,
                                           KpLoadedProfile *out)
{
    char path[KP_PROFILE_PATH_CAP];
    char filename[48];
    int valid_game;

    if (loader == NULL || game == NULL || out == NULL)
        return KP_PROFILE_LOAD_ERROR;

    memset(out, 0, sizeof(*out));
    valid_game = valid_game_identity(game);

    /* 1) Game-specific local profile. */
    if (valid_game) {
        if (resolve_game_filename(loader, game, filename, sizeof(filename)) &&
            make_path(path, sizeof(path), loader->profile_directory, filename) &&
            load_path(loader, path, game, out, KP_PROFILE_SOURCE_GAME_LOCAL)) {
            log_message(loader, "Loaded local game profile", out->profile_id);
            return KP_PROFILE_LOAD_OK;
        }
        log_message(loader, "Local game profile missing/invalid",
                    game->title_id[0] != '\0' ? game->title_id : "app-id mapping");

        /* 2) One verified remote/cache lookup per complete identity. */
        if (try_remote_profile(loader, game, out))
            return KP_PROFILE_LOAD_OK;
    } else if (game->running != 0u) {
        log_message(loader, "Invalid game identity; skipping game profile",
                    "using default fallback");
    }

    /* 3) Local default.json. */
    if (make_path(path, sizeof(path), loader->profile_directory,
                  "default.json") &&
        load_path(loader, path, NULL, out, KP_PROFILE_SOURCE_DEFAULT)) {
        log_message(loader, "Loaded default profile", out->profile_id);
        return KP_PROFILE_LOAD_OK;
    }

    /* 4) Built-in emergency profile. */
    log_message(loader, "default.json missing/invalid; using compiled preset",
                KP_PROFILE_WARZONE_QWERTZ.id);
    out->profile = KP_PROFILE_WARZONE_QWERTZ;
    if (!copy_text(out->profile_id, sizeof(out->profile_id),
                   KP_PROFILE_WARZONE_QWERTZ.id) ||
        !copy_text(out->display_name, sizeof(out->display_name),
                   KP_PROFILE_WARZONE_QWERTZ.display_name))
        return KP_PROFILE_LOAD_ERROR;
    out->profile.id = out->profile_id;
    out->profile.display_name = out->display_name;
    out->source = KP_PROFILE_SOURCE_BUILTIN;
    return KP_PROFILE_LOAD_OK;
}
