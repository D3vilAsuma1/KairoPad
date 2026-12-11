#include "kairopad/platform/ps4/profile_file.h"
#include "kairopad/profiles.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifndef KP_PS4_PROFILE_DIRECTORY
#error KP_PS4_PROFILE_DIRECTORY must be set by the host test target
#endif

#define KP_TEST_DEFAULT_PATH KP_PS4_PROFILE_DIRECTORY "/default.json"

static int verify_dpad_bindings(const KpLoadedProfile *loaded)
{
    static const struct {
        uint16_t hid;
        uint32_t button;
    } cases[] = {
        { 0x52u, KP_BTN_DPAD_UP },
        { 0x51u, KP_BTN_DPAD_DOWN },
        { 0x50u, KP_BTN_DPAD_LEFT },
        { 0x4Fu, KP_BTN_DPAD_RIGHT }
    };
    size_t i;

    for (i = 0u; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        KpInputSnapshot input = {0};
        KpOutputState output;
        kp_input_set_key(&input, cases[i].hid);
        if (kp_mapper_map(&input, &loaded->profile, &output) != KP_PROFILE_OK ||
            output.buttons != cases[i].button)
            return 0;
    }
    return 1;
}

int main(void)
{
    KpLoadedProfile loaded;

    if (kp_ps4_profile_load_default(&loaded) != 0) {
        fprintf(stderr, "Profile file adapter failed to load default.json\n");
        return 1;
    }
    if (loaded.source != KP_PROFILE_SOURCE_DEFAULT ||
        loaded.profile.mouse_sensitivity_q8 != 1048576u ||
        loaded.profile.binding_count != 21u ||
        strcmp(loaded.profile.id, "default_warzone_qwertz") != 0) {
        fprintf(stderr, "Loaded default profile did not match expected values\n");
        return 1;
    }

    if (!verify_dpad_bindings(&loaded)) {
        fprintf(stderr, "JSON default profile D-Pad arrow bindings failed\n");
        return 1;
    }

    if (unlink(KP_TEST_DEFAULT_PATH) != 0) {
        fprintf(stderr, "Could not remove test fixture default.json\n");
        return 1;
    }

    if (kp_ps4_profile_load_default(&loaded) != 0) {
        fprintf(stderr, "Profile file adapter failed to use built-in fallback\n");
        return 1;
    }
    if (loaded.source != KP_PROFILE_SOURCE_BUILTIN ||
        loaded.profile.mouse_sensitivity_q8 != 1048576u ||
        loaded.profile.binding_count != 21u ||
        strcmp(loaded.profile.id, KP_PROFILE_WARZONE_QWERTZ.id) != 0) {
        fprintf(stderr, "Missing-file fallback did not select built-in Warzone\n");
        return 1;
    }

    if (!verify_dpad_bindings(&loaded)) {
        fprintf(stderr, "Built-in fallback D-Pad arrow bindings failed\n");
        return 1;
    }

    puts("KairoPad PS4 profile file adapter tests: all tests passed");
    return 0;
}
