#include "kairopad/profile_loader.h"
#include "kairopad/profiles.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct FakeContext {
    int provide_game_profile;
    int provide_default_profile;
    int remote_result;
    int remote_invalid_profile;
    int remote_attempts;
    int load_calls;
    char filename_override[48];
    char last_loaded_path[KP_PROFILE_PATH_CAP];
} FakeContext;

static void fill_profile(KpLoadedProfile *out, const char *id,
                         const char *name)
{
    memset(out, 0, sizeof(*out));
    strcpy(out->profile_id, id);
    strcpy(out->display_name, name);
    out->profile.move_forward = KP_HID_KEY_W;
    out->profile.move_backward = KP_HID_KEY_S;
    out->profile.move_left = KP_HID_KEY_A;
    out->profile.move_right = KP_HID_KEY_D;
    out->profile.mouse_sensitivity_q8 = 1048576u;
    out->profile.normalize_diagonal = 1u;
    out->profile.binding_count = 1u;
    out->profile.bindings[0].source = KP_BIND_KEYBOARD;
    out->profile.bindings[0].code = KP_HID_KEY_SPACE;
    out->profile.bindings[0].action = KP_ACTION_CROSS;
}

static int path_ends_with(const char *path, const char *suffix)
{
    size_t path_len = strlen(path);
    size_t suffix_len = strlen(suffix);
    return path_len >= suffix_len &&
           strcmp(path + path_len - suffix_len, suffix) == 0;
}

static int fake_load(void *context, const char *path,
                     const KpDetectedGame *expected_game, KpLoadedProfile *out)
{
    FakeContext *fake = (FakeContext *)context;
    ++fake->load_calls;
    (void)snprintf(fake->last_loaded_path, sizeof(fake->last_loaded_path),
                   "%s", path);

    if (fake->provide_game_profile && path_ends_with(path, "CUSA02624.json")) {
        if (expected_game == NULL || expected_game->running != 1u ||
            strcmp(expected_game->title_id, "CUSA02624") != 0)
            return -1;
        fill_profile(out, "cusa02624_local", "Game-specific local profile");
        return 0;
    }
    if (fake->provide_default_profile && path_ends_with(path, "default.json")) {
        if (expected_game != NULL)
            return -1;
        fill_profile(out, "default", "Default profile");
        return 0;
    }
    return -1;
}

static int fake_resolve(void *context, const KpDetectedGame *game,
                        char *filename, size_t capacity)
{
    FakeContext *fake = (FakeContext *)context;
    int n;

    (void)game;
    if (fake->filename_override[0] != '\0') {
        n = snprintf(filename, capacity, "%s", fake->filename_override);
        return n > 0 && (size_t)n < capacity ? 0 : -1;
    }
    n = snprintf(filename, capacity, "CUSA02624.json");
    return n > 0 && (size_t)n < capacity ? 0 : -1;
}

static int fake_remote(void *context, const KpDetectedGame *game,
                       KpLoadedProfile *out)
{
    FakeContext *fake = (FakeContext *)context;
    (void)game;
    ++fake->remote_attempts;
    if (fake->remote_result != 0)
        return -1;
    if (fake->remote_invalid_profile) {
        fill_profile(out, "../bad", "Invalid remote profile");
        return 0;
    }
    fill_profile(out, "community_profile", "Verified community profile");
    return 0;
}

static void init_loader(KpProfileLoader *loader, FakeContext *fake)
{
    assert(kp_profile_loader_init(loader, "/data/KairoPad/profiles",
                                  fake_load, fake_resolve, fake_remote,
                                  NULL, fake) == 0);
}

static KpDetectedGame make_game(uint32_t app_id, const char *title_id)
{
    KpDetectedGame game;
    memset(&game, 0, sizeof(game));
    game.app_id = app_id;
    game.running = 1u;
    if (title_id != NULL)
        (void)snprintf(game.title_id, sizeof(game.title_id), "%s", title_id);
    return game;
}

static void test_local_profile_has_priority(void)
{
    KpProfileLoader loader;
    KpLoadedProfile loaded;
    KpDetectedGame game = make_game(0x6000190cu, "CUSA02624");
    FakeContext fake = {0};

    fake.provide_game_profile = 1;
    fake.provide_default_profile = 1;
    fake.remote_result = 0;
    init_loader(&loader, &fake);

    assert(kp_profile_loader_load(&loader, &game, &loaded) == KP_PROFILE_LOAD_OK);
    assert(loaded.source == KP_PROFILE_SOURCE_GAME_LOCAL);
    assert(strcmp(loaded.profile_id, "cusa02624_local") == 0);
    assert(loaded.profile.id == loaded.profile_id);
    assert(loaded.profile.display_name == loaded.display_name);
    assert(fake.remote_attempts == 0);
}

static void test_default_after_single_remote_failure(void)
{
    KpProfileLoader loader;
    KpLoadedProfile loaded;
    KpDetectedGame game = make_game(0x6000190cu, "CUSA02624");
    FakeContext fake = {0};

    fake.provide_default_profile = 1;
    fake.remote_result = -1;
    init_loader(&loader, &fake);

    assert(kp_profile_loader_load(&loader, &game, &loaded) == KP_PROFILE_LOAD_OK);
    assert(loaded.source == KP_PROFILE_SOURCE_DEFAULT);
    assert(strcmp(loaded.profile_id, "default") == 0);
    assert(fake.remote_attempts == 1);

    assert(kp_profile_loader_load(&loader, &game, &loaded) == KP_PROFILE_LOAD_OK);
    assert(loaded.source == KP_PROFILE_SOURCE_DEFAULT);
    assert(fake.remote_attempts == 1); /* No retry for this identity. */
}

static void test_remote_success_and_pointer_rebinding(void)
{
    KpProfileLoader loader;
    KpLoadedProfile loaded;
    KpDetectedGame game = make_game(0x6000190cu, "CUSA02624");
    FakeContext fake = {0};

    fake.remote_result = 0;
    init_loader(&loader, &fake);

    assert(kp_profile_loader_load(&loader, &game, &loaded) == KP_PROFILE_LOAD_OK);
    assert(loaded.source == KP_PROFILE_SOURCE_REMOTE_CACHE);
    assert(strcmp(loaded.profile_id, "community_profile") == 0);
    assert(loaded.profile.id == loaded.profile_id);
    assert(loaded.profile.display_name == loaded.display_name);
    assert(fake.remote_attempts == 1);
}

static void test_remote_attempts_are_keyed_by_full_identity(void)
{
    KpProfileLoader loader;
    KpLoadedProfile loaded;
    KpDetectedGame game_a = make_game(0x6000190cu, "CUSA02624");
    KpDetectedGame game_b = make_game(0x6000190cu, "CUSA11111");
    FakeContext fake = {0};

    fake.remote_result = -1;
    fake.provide_default_profile = 1;
    init_loader(&loader, &fake);

    assert(kp_profile_loader_load(&loader, &game_a, &loaded) == KP_PROFILE_LOAD_OK);
    assert(fake.remote_attempts == 1);
    assert(kp_profile_loader_load(&loader, &game_b, &loaded) == KP_PROFILE_LOAD_OK);
    assert(fake.remote_attempts == 2); /* Same App ID, different Title ID. */
    assert(kp_profile_loader_load(&loader, &game_a, &loaded) == KP_PROFILE_LOAD_OK);
    assert(fake.remote_attempts == 2); /* Revisiting A must not retry. */
}

static void test_unsafe_filename_is_rejected_and_identity_fallback_used(void)
{
    KpProfileLoader loader;
    KpLoadedProfile loaded;
    KpDetectedGame game = make_game(0x6000190cu, "CUSA02624");
    FakeContext fake = {0};

    fake.provide_game_profile = 1;
    (void)snprintf(fake.filename_override, sizeof(fake.filename_override),
                   "..\\outside.json");
    init_loader(&loader, &fake);

    assert(kp_profile_loader_load(&loader, &game, &loaded) == KP_PROFILE_LOAD_OK);
    assert(loaded.source == KP_PROFILE_SOURCE_GAME_LOCAL);
    assert(strstr(fake.last_loaded_path, "CUSA02624.json") != NULL);
    assert(strchr(fake.last_loaded_path, '\\') == NULL);
}

static void test_invalid_remote_profile_falls_back_to_default(void)
{
    KpProfileLoader loader;
    KpLoadedProfile loaded;
    KpDetectedGame game = make_game(0x6000190cu, "CUSA02624");
    FakeContext fake = {0};

    fake.remote_result = 0;
    fake.remote_invalid_profile = 1;
    fake.provide_default_profile = 1;
    init_loader(&loader, &fake);

    assert(kp_profile_loader_load(&loader, &game, &loaded) == KP_PROFILE_LOAD_OK);
    assert(loaded.source == KP_PROFILE_SOURCE_DEFAULT);
    assert(strcmp(loaded.profile_id, "default") == 0);
    assert(fake.remote_attempts == 1);
}

static void test_builtin_fallback(void)
{
    KpProfileLoader loader;
    KpLoadedProfile loaded;
    KpDetectedGame game = make_game(0x6000190cu, "CUSA02624");
    FakeContext fake = {0};

    fake.remote_result = -1;
    init_loader(&loader, &fake);

    assert(kp_profile_loader_load(&loader, &game, &loaded) == KP_PROFILE_LOAD_OK);
    assert(loaded.source == KP_PROFILE_SOURCE_BUILTIN);
    assert(strcmp(loaded.profile_id, KP_PROFILE_WARZONE_QWERTZ.id) == 0);
    assert(loaded.profile.id == loaded.profile_id);
    assert(loaded.profile.display_name == loaded.display_name);
}

static void test_remote_attempt_table_is_bounded(void)
{
    KpProfileLoader loader;
    KpLoadedProfile loaded;
    FakeContext fake = {0};
    unsigned int i;

    fake.remote_result = -1;
    fake.provide_default_profile = 1;
    init_loader(&loader, &fake);

    for (i = 0u; i < KP_PROFILE_REMOTE_ATTEMPT_CAP + 1u; ++i) {
        KpDetectedGame game;
        char title_id[KP_GAME_TITLE_ID_CAP];
        (void)snprintf(title_id, sizeof(title_id), "CUSA%05u", i + 1u);
        game = make_game(0x6000190cu + i, title_id);
        assert(kp_profile_loader_load(&loader, &game, &loaded) == KP_PROFILE_LOAD_OK);
    }

    assert(fake.remote_attempts == (int)KP_PROFILE_REMOTE_ATTEMPT_CAP);
    assert(loader.remote_attempt_count == KP_PROFILE_REMOTE_ATTEMPT_CAP);
}

static void test_nonrunning_game_uses_default_without_remote(void)
{
    KpProfileLoader loader;
    KpLoadedProfile loaded;
    KpDetectedGame no_game;
    FakeContext fake = {0};

    memset(&no_game, 0, sizeof(no_game));
    no_game.app_id = KP_GAME_APP_ID_NONE;
    fake.provide_default_profile = 1;
    fake.remote_result = 0;
    init_loader(&loader, &fake);

    assert(kp_profile_loader_load(&loader, &no_game, &loaded) == KP_PROFILE_LOAD_OK);
    assert(loaded.source == KP_PROFILE_SOURCE_DEFAULT);
    assert(fake.remote_attempts == 0);
}

int main(void)
{
    test_local_profile_has_priority();
    test_default_after_single_remote_failure();
    test_remote_success_and_pointer_rebinding();
    test_remote_attempts_are_keyed_by_full_identity();
    test_unsafe_filename_is_rejected_and_identity_fallback_used();
    test_invalid_remote_profile_falls_back_to_default();
    test_builtin_fallback();
    test_remote_attempt_table_is_bounded();
    test_nonrunning_game_uses_default_without_remote();

    puts("KairoPad ProfileLoader tests: all tests passed");
    return 0;
}
