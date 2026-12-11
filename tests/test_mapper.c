#include "kairopad/profiles.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void press(KpInputSnapshot *input, KpHidKey key)
{
    kp_input_set_key(input, (uint16_t)key);
}

static void test_profile_is_valid(void)
{
    assert(kp_profile_validate(&KP_PROFILE_WARZONE_QWERTZ) == KP_PROFILE_OK);
}

static void test_neutral_state(void)
{
    KpInputSnapshot in = {0};
    KpOutputState out;

    assert(kp_mapper_map(&in, &KP_PROFILE_WARZONE_QWERTZ, &out) == KP_PROFILE_OK);
    assert(out.buttons == 0);
    assert(out.lx == 0 && out.ly == 0 && out.rx == 0 && out.ry == 0);
    assert(out.l2 == 0 && out.r2 == 0);
}

static void test_wasd_and_diagonal(void)
{
    KpInputSnapshot in = {0};
    KpOutputState out;

    press(&in, KP_HID_KEY_W);
    assert(kp_mapper_map(&in, &KP_PROFILE_WARZONE_QWERTZ, &out) == KP_PROFILE_OK);
    assert(out.lx == 0 && out.ly == -32767);

    press(&in, KP_HID_KEY_D);
    assert(kp_mapper_map(&in, &KP_PROFILE_WARZONE_QWERTZ, &out) == KP_PROFILE_OK);
    assert(out.lx == 23170 && out.ly == -23170);

    press(&in, KP_HID_KEY_A);
    assert(kp_mapper_map(&in, &KP_PROFILE_WARZONE_QWERTZ, &out) == KP_PROFILE_OK);
    assert(out.lx == 0 && out.ly == -32767);
}

static void test_profile_bindings(void)
{
    KpInputSnapshot in = {0};
    KpOutputState out;

    press(&in, KP_HID_KEY_SPACE);
    press(&in, KP_HID_KEY_LEFT_SHIFT);
    press(&in, KP_HID_KEY_C);
    press(&in, KP_HID_KEY_Q);
    press(&in, KP_HID_KEY_G);
    press(&in, KP_HID_KEY_E);
    press(&in, KP_HID_KEY_M);
    press(&in, KP_HID_KEY_ESCAPE);
    in.mouse_buttons = KP_MOUSE_BUTTON_LEFT | KP_MOUSE_BUTTON_RIGHT |
                       KP_MOUSE_BUTTON_MIDDLE;

    assert(kp_mapper_map(&in, &KP_PROFILE_WARZONE_QWERTZ, &out) == KP_PROFILE_OK);
    assert((out.buttons & KP_BTN_CROSS) != 0);
    assert((out.buttons & KP_BTN_L3) != 0);
    assert((out.buttons & KP_BTN_CIRCLE) != 0);
    assert((out.buttons & KP_BTN_L1) != 0);
    assert((out.buttons & KP_BTN_R1) != 0);
    assert((out.buttons & KP_BTN_R3) != 0);
    assert((out.buttons & KP_BTN_TOUCHPAD) != 0);
    assert((out.buttons & KP_BTN_OPTIONS) != 0);
    assert((out.buttons & KP_BTN_DPAD_UP) != 0);
    assert(out.l2 == 255 && out.r2 == 255);
}


static void test_arrow_keys_map_to_dpad(void)
{
    static const struct {
        uint16_t hid;
        uint32_t button;
    } cases[] = {
        { KP_HID_KEY_UP, KP_BTN_DPAD_UP },
        { KP_HID_KEY_DOWN, KP_BTN_DPAD_DOWN },
        { KP_HID_KEY_LEFT, KP_BTN_DPAD_LEFT },
        { KP_HID_KEY_RIGHT, KP_BTN_DPAD_RIGHT }
    };
    size_t i;

    for (i = 0u; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        KpInputSnapshot in = {0};
        KpOutputState out;
        kp_input_set_key(&in, cases[i].hid);
        assert(kp_mapper_map(&in, &KP_PROFILE_WARZONE_QWERTZ, &out) == KP_PROFILE_OK);
        assert(out.buttons == cases[i].button);
    }
}

static void test_mouse_look_and_wheel(void)
{
    KpInputSnapshot in = {0};
    KpOutputState out;

    in.mouse_dx = 1;
    in.mouse_dy = -1;
    in.wheel_y = 1;
    assert(kp_mapper_map(&in, &KP_PROFILE_WARZONE_QWERTZ, &out) == KP_PROFILE_OK);
    assert(out.rx == 4096 && out.ry == -4096);
    assert((out.buttons & KP_BTN_TRIANGLE) != 0);

    in.wheel_y = -1;
    assert(kp_mapper_map(&in, &KP_PROFILE_WARZONE_QWERTZ, &out) == KP_PROFILE_OK);
    assert((out.buttons & KP_BTN_TRIANGLE) != 0);
}

static void test_mouse_events_are_snapshot_scoped(void)
{
    KpInputSnapshot in = {0};
    KpOutputState out;

    in.mouse_dx = 2;
    in.mouse_dy = -1;
    in.wheel_y = 1;
    assert(kp_mapper_map(&in, &KP_PROFILE_WARZONE_QWERTZ, &out) == KP_PROFILE_OK);
    assert(out.rx == 8192 && out.ry == -4096);
    assert((out.buttons & KP_BTN_TRIANGLE) != 0);

    /* A fresh snapshot with no mouse event must not replay the prior event. */
    memset(&in, 0, sizeof(in));
    assert(kp_mapper_map(&in, &KP_PROFILE_WARZONE_QWERTZ, &out) == KP_PROFILE_OK);
    assert(out.rx == 0 && out.ry == 0);
    assert((out.buttons & KP_BTN_TRIANGLE) == 0);
}

static void test_mouse_clamp_and_inversion(void)
{
    KpInputSnapshot in = {0};
    KpProfile profile = KP_PROFILE_WARZONE_QWERTZ;
    KpOutputState out;

    profile.mouse_sensitivity_q8 = 4096;
    profile.invert_mouse_y = 1;
    in.mouse_dx = 100000;
    in.mouse_dy = 100;

    assert(kp_mapper_map(&in, &profile, &out) == KP_PROFILE_OK);
    assert(out.rx == 32767);
    assert(out.ry == -1600);
}

static void test_custom_profile_is_game_agnostic(void)
{
    KpInputSnapshot in = {0};
    KpProfile custom = KP_PROFILE_WARZONE_QWERTZ;
    KpOutputState out;

    /* A different game/layout can move forward on I without changing the core. */
    custom.move_forward = KP_HID_KEY_I;
    press(&in, KP_HID_KEY_I);
    assert(kp_mapper_map(&in, &custom, &out) == KP_PROFILE_OK);
    assert(out.ly == -32767);
}

static void test_invalid_profile_is_rejected_and_output_neutralized(void)
{
    KpInputSnapshot in = {0};
    KpProfile invalid = KP_PROFILE_WARZONE_QWERTZ;
    KpOutputState out;

    press(&in, KP_HID_KEY_W);
    out.buttons = UINT32_MAX;
    out.lx = out.ly = out.rx = out.ry = 123;
    out.l2 = out.r2 = 255;

    invalid.binding_count = (uint8_t)(KP_PROFILE_MAX_BINDINGS + 1u);
    assert(kp_mapper_map(&in, &invalid, &out) == KP_PROFILE_ERROR_BINDING_COUNT);
    assert(out.buttons == 0);
    assert(out.lx == 0 && out.ly == 0 && out.rx == 0 && out.ry == 0);
    assert(out.l2 == 0 && out.r2 == 0);
}

int main(void)
{
    test_profile_is_valid();
    test_neutral_state();
    test_wasd_and_diagonal();
    test_profile_bindings();
    test_arrow_keys_map_to_dpad();
    test_mouse_look_and_wheel();
    test_mouse_events_are_snapshot_scoped();
    test_mouse_clamp_and_inversion();
    test_custom_profile_is_game_agnostic();
    test_invalid_profile_is_rejected_and_output_neutralized();
    puts("KairoPad mapper tests: all tests passed");
    return 0;
}
