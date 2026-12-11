#include "kairopad/profile_json.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char DEFAULT_JSON[] =
    "{"
    "\"schema_version\":3,"
    "\"profile\":\"default_test\","
    "\"display_name\":\"Default \\u2013 QWERTZ\","
    "\"game\":{\"game_id\":\"*\",\"title_id\":null,"
        "\"app_id\":null,\"game_name\":\"Universal fallback\"},"
    "\"movement\":{\"forward_hid\":\"0x1A\",\"backward_hid\":\"0x16\","
        "\"left_hid\":\"0x04\",\"right_hid\":\"0x07\","
        "\"diagonal_normalization\":true},"
    "\"aim\":{\"source\":\"mouse_delta\",\"invert_y\":false,"
        "\"sensitivity_q8\":1048576},"
    "\"bindings\":["
        "{\"source\":\"keyboard\",\"hid\":\"0x2C\",\"action\":\"cross\"},"
        "{\"source\":\"mouse_button\",\"button\":\"left\",\"action\":\"r2\"},"
        "{\"source\":\"mouse_wheel\",\"direction\":\"any\",\"action\":\"triangle\"}"
    "]"
    "}";

static const char GAME_JSON[] =
    "{"
    "\"schema_version\":3,"
    "\"profile\":\"cusa02624_test\","
    "\"display_name\":\"Game-specific \\u2013 QWERTZ\","
    "\"game\":{\"game_id\":\"CUSA02624\",\"title_id\":\"CUSA02624\","
        "\"app_id\":\"0x6000190c\",\"game_name\":\"Example game\"},"
    "\"movement\":{\"forward_hid\":\"0x1A\",\"backward_hid\":\"0x16\","
        "\"left_hid\":\"0x04\",\"right_hid\":\"0x07\","
        "\"diagonal_normalization\":true},"
    "\"aim\":{\"source\":\"mouse_delta\",\"invert_y\":false,"
        "\"sensitivity_q8\":1048576},"
    "\"bindings\":["
        "{\"source\":\"keyboard\",\"hid\":\"0x2C\",\"action\":\"cross\"}"
    "]"
    "}";


static const char APP_ONLY_JSON[] =
    "{"
    "\"schema_version\":3,"
    "\"profile\":\"app_only_test\","
    "\"display_name\":\"App-ID profile\","
    "\"game\":{\"game_id\":\"APP_6000190C\",\"title_id\":null,"
        "\"app_id\":\"0x6000190c\",\"game_name\":\"App only game\"},"
    "\"movement\":{\"forward_hid\":\"0x1A\",\"backward_hid\":\"0x16\","
        "\"left_hid\":\"0x04\",\"right_hid\":\"0x07\","
        "\"diagonal_normalization\":true},"
    "\"aim\":{\"source\":\"mouse_delta\",\"invert_y\":false,"
        "\"sensitivity_q8\":1048576},"
    "\"bindings\":[]"
    "}";

static KpDetectedGame make_game(const char *title_id, uint32_t app_id)
{
    KpDetectedGame game;
    memset(&game, 0, sizeof(game));
    game.app_id = app_id;
    game.running = 1u;
    (void)snprintf(game.title_id, sizeof(game.title_id), "%s", title_id);
    return game;
}

static void test_default_profile_and_unicode(void)
{
    KpLoadedProfile loaded;
    assert(kp_profile_json_decode(DEFAULT_JSON, sizeof(DEFAULT_JSON) - 1u,
                                  NULL, &loaded) == KP_PROFILE_JSON_OK);
    assert(strcmp(loaded.profile_id, "default_test") == 0);
    assert(strcmp(loaded.display_name, "Default \xE2\x80\x93 QWERTZ") == 0);
    assert(loaded.profile.id == loaded.profile_id);
    assert(loaded.profile.display_name == loaded.display_name);
    assert(loaded.profile.mouse_sensitivity_q8 == 1048576u);
    assert(loaded.profile.binding_count == 3u);
    assert(loaded.profile.bindings[1].source == KP_BIND_MOUSE_BUTTON);
    assert(loaded.profile.bindings[2].source == KP_BIND_MOUSE_WHEEL);
}

static void test_game_profile_matches_full_metadata(void)
{
    KpLoadedProfile loaded;
    KpDetectedGame game = make_game("CUSA02624", 0x6000190cu);
    assert(kp_profile_json_decode(GAME_JSON, sizeof(GAME_JSON) - 1u,
                                  &game, &loaded) == KP_PROFILE_JSON_OK);
    assert(strcmp(loaded.profile_id, "cusa02624_test") == 0);
    assert(loaded.profile.id == loaded.profile_id);
    assert(loaded.profile.display_name == loaded.display_name);
}


static void test_app_id_only_identity(void)
{
    KpLoadedProfile loaded;
    KpDetectedGame game;
    memset(&game, 0, sizeof(game));
    game.app_id = 0x6000190cu;
    game.running = 1u;
    assert(kp_profile_json_decode(APP_ONLY_JSON, sizeof(APP_ONLY_JSON) - 1u,
                                  &game, &loaded) == KP_PROFILE_JSON_OK);
    assert(strcmp(loaded.profile_id, "app_only_test") == 0);
}

static void test_game_metadata_mismatch_is_rejected(void)
{
    KpLoadedProfile loaded;
    KpDetectedGame wrong_title = make_game("CUSA11111", 0x6000190cu);
    KpDetectedGame wrong_app = make_game("CUSA02624", 0x60000000u);
    assert(kp_profile_json_decode(GAME_JSON, sizeof(GAME_JSON) - 1u,
                                  &wrong_title, &loaded) ==
           KP_PROFILE_JSON_ERROR_GAME_MISMATCH);
    assert(kp_profile_json_decode(GAME_JSON, sizeof(GAME_JSON) - 1u,
                                  &wrong_app, &loaded) ==
           KP_PROFILE_JSON_ERROR_GAME_MISMATCH);
    assert(kp_profile_json_decode(GAME_JSON, sizeof(GAME_JSON) - 1u,
                                  NULL, &loaded) ==
           KP_PROFILE_JSON_ERROR_GAME_MISMATCH);
}

static void test_schema_and_syntax_rejections(void)
{
    static const char wrong_schema[] =
        "{\"schema_version\":2,\"profile\":\"x\"}";
    static const char duplicate_key[] =
        "{\"schema_version\":3,\"schema_version\":3}";
    static const char trailing_data[] = "{} trailing";
    static const char unknown_field[] =
        "{\"schema_version\":3,\"unexpected\":true}";
    KpLoadedProfile loaded;

    assert(kp_profile_json_decode(wrong_schema, sizeof(wrong_schema) - 1u,
                                  NULL, &loaded) != KP_PROFILE_JSON_OK);
    assert(kp_profile_json_decode(duplicate_key, sizeof(duplicate_key) - 1u,
                                  NULL, &loaded) != KP_PROFILE_JSON_OK);
    assert(kp_profile_json_decode(trailing_data, sizeof(trailing_data) - 1u,
                                  NULL, &loaded) != KP_PROFILE_JSON_OK);
    assert(kp_profile_json_decode(unknown_field, sizeof(unknown_field) - 1u,
                                  NULL, &loaded) != KP_PROFILE_JSON_OK);
}

static void test_sensitivity_and_binding_limits(void)
{
    char modified[sizeof(DEFAULT_JSON) + 32u];
    char too_many[8192];
    const char *needle = "1048576";
    const char *where = strstr(DEFAULT_JSON, needle);
    size_t prefix;
    size_t used;
    unsigned int i;
    KpLoadedProfile loaded;

    assert(where != NULL);
    prefix = (size_t)(where - DEFAULT_JSON);
    memcpy(modified, DEFAULT_JSON, prefix);
    (void)memcpy(modified + prefix, "1048577", 7u);
    (void)strcpy(modified + prefix + 7u, where + 7u);
    assert(kp_profile_json_decode(modified, strlen(modified), NULL, &loaded) ==
           KP_PROFILE_JSON_ERROR_SCHEMA);

    used = (size_t)snprintf(too_many, sizeof(too_many),
        "{\"schema_version\":3,\"profile\":\"many\","
        "\"display_name\":\"Too many\","
        "\"game\":{\"game_id\":\"*\",\"title_id\":null,"
        "\"app_id\":null,\"game_name\":\"Universal\"},"
        "\"movement\":{\"forward_hid\":\"0x1A\","
        "\"backward_hid\":\"0x16\",\"left_hid\":\"0x04\","
        "\"right_hid\":\"0x07\",\"diagonal_normalization\":true},"
        "\"aim\":{\"source\":\"mouse_delta\",\"invert_y\":false,"
        "\"sensitivity_q8\":256},\"bindings\":[");
    assert(used < sizeof(too_many));
    for (i = 0u; i < KP_PROFILE_MAX_BINDINGS + 1u; ++i) {
        int n = snprintf(too_many + used, sizeof(too_many) - used,
            "%s{\"source\":\"keyboard\",\"hid\":\"0x2C\","
            "\"action\":\"cross\"}", i == 0u ? "" : ",");
        assert(n > 0 && (size_t)n < sizeof(too_many) - used);
        used += (size_t)n;
    }
    assert(used + 3u < sizeof(too_many));
    memcpy(too_many + used, "]}", 3u);
    used += 2u;
    assert(kp_profile_json_decode(too_many, used, NULL, &loaded) ==
           KP_PROFILE_JSON_ERROR_SCHEMA);
}

static void test_input_and_argument_bounds(void)
{
    KpLoadedProfile loaded;
    char huge[KP_PROFILE_JSON_MAX_BYTES + 1u];

    assert(kp_profile_json_decode(NULL, 1u, NULL, &loaded) ==
           KP_PROFILE_JSON_ERROR_ARGUMENT);
    assert(kp_profile_json_decode(DEFAULT_JSON, 0u, NULL, &loaded) ==
           KP_PROFILE_JSON_ERROR_ARGUMENT);
    memset(huge, ' ', sizeof(huge));
    assert(kp_profile_json_decode(huge, sizeof(huge), NULL, &loaded) ==
           KP_PROFILE_JSON_ERROR_TOO_LARGE);
}

int main(void)
{
    test_default_profile_and_unicode();
    test_game_profile_matches_full_metadata();
    test_app_id_only_identity();
    test_game_metadata_mismatch_is_rejected();
    test_schema_and_syntax_rejections();
    test_sensitivity_and_binding_limits();
    test_input_and_argument_bounds();
    puts("KairoPad Profile JSON tests: all tests passed");
    return 0;
}
