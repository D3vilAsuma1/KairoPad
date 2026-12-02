#include "kairopad/mapper.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_neutral_state(void)
{
    KpInputSnapshot in = {0};
    KpMapperConfig cfg;
    KpOutputState out;
    kp_mapper_default_config(&cfg);
    kp_map_warzone_qwertz(&in, &cfg, &out);
    assert(out.buttons == 0);
    assert(out.lx == 0 && out.ly == 0 && out.rx == 0 && out.ry == 0);
    assert(out.l2 == 0 && out.r2 == 0);
}

static void test_wasd_and_diagonal(void)
{
    KpInputSnapshot in = {0};
    KpOutputState out;
    in.keys_down = KP_KEY_BIT(KP_KEY_W);
    kp_map_warzone_qwertz(&in, NULL, &out);
    assert(out.lx == 0 && out.ly == -32767);

    in.keys_down |= KP_KEY_BIT(KP_KEY_D);
    kp_map_warzone_qwertz(&in, NULL, &out);
    assert(out.lx == 23170 && out.ly == -23170);

    in.keys_down |= KP_KEY_BIT(KP_KEY_A);
    kp_map_warzone_qwertz(&in, NULL, &out);
    assert(out.lx == 0 && out.ly == -32767);
}

static void test_warzone_buttons(void)
{
    KpInputSnapshot in = {0};
    KpOutputState out;
    in.keys_down = KP_KEY_BIT(KP_KEY_SPACE) |
                   KP_KEY_BIT(KP_KEY_LSHIFT) |
                   KP_KEY_BIT(KP_KEY_C) |
                   KP_KEY_BIT(KP_KEY_Q) |
                   KP_KEY_BIT(KP_KEY_G) |
                   KP_KEY_BIT(KP_KEY_E) |
                   KP_KEY_BIT(KP_KEY_M) |
                   KP_KEY_BIT(KP_KEY_ESCAPE);
    kp_map_warzone_qwertz(&in, NULL, &out);
    assert((out.buttons & KP_BTN_CROSS) != 0);
    assert((out.buttons & KP_BTN_L3) != 0);
    assert((out.buttons & KP_BTN_CIRCLE) != 0);
    assert((out.buttons & KP_BTN_L1) != 0);
    assert((out.buttons & KP_BTN_R1) != 0);
    assert((out.buttons & KP_BTN_R3) != 0);
    assert((out.buttons & KP_BTN_TOUCHPAD) != 0);
    assert((out.buttons & KP_BTN_OPTIONS) != 0);
}

static void test_mouse_and_weapon_actions(void)
{
    KpInputSnapshot in = {0};
    KpOutputState out;
    in.mouse_buttons = KP_MOUSE_LEFT | KP_MOUSE_RIGHT | KP_MOUSE_MIDDLE;
    in.mouse_dx = 100;
    in.mouse_dy = -50;
    in.wheel_y = 1;
    kp_map_warzone_qwertz(&in, NULL, &out);
    assert(out.r2 == 255 && out.l2 == 255);
    assert(out.rx == 200 && out.ry == -100);
    assert((out.buttons & KP_BTN_DPAD_UP) != 0);
    assert((out.buttons & KP_BTN_TRIANGLE) != 0);
}

static void test_mouse_clamp_and_invert(void)
{
    KpInputSnapshot in = {0};
    KpMapperConfig cfg;
    KpOutputState out;
    kp_mapper_default_config(&cfg);
    cfg.mouse_sensitivity_q8 = 4096;
    cfg.invert_mouse_y = 1;
    in.mouse_dx = 100000;
    in.mouse_dy = 100;
    kp_map_warzone_qwertz(&in, &cfg, &out);
    assert(out.rx == 32767);
    assert(out.ry == -1600);
}

int main(void)
{
    test_neutral_state();
    test_wasd_and_diagonal();
    test_warzone_buttons();
    test_mouse_and_weapon_actions();
    test_mouse_clamp_and_invert();
    puts("KairoPad host tests: all tests passed");
    return 0;
}
