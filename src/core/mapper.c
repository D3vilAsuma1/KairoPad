#include "kairopad/mapper.h"

#include <stddef.h>

#define KP_DIAGONAL_AXIS 23170

static int16_t clamp_axis(int64_t value)
{
    if (value > 32767) return 32767;
    if (value < -32767) return -32767;
    return (int16_t)value;
}

static int16_t digital_axis(int positive, int negative)
{
    if (positive == negative) return 0;
    return positive ? 32767 : -32767;
}

static void set_button(KpOutputState *out, KpButton button)
{
    out->buttons |= (uint32_t)button;
}

void kp_mapper_default_config(KpMapperConfig *config)
{
    if (config == NULL) return;
    config->mouse_sensitivity_q8 = 512; /* 2.0x starting point; calibrate on device. */
    config->invert_mouse_y = 0;
}

void kp_map_warzone_qwertz(const KpInputSnapshot *input,
                           const KpMapperConfig *config,
                           KpOutputState *output)
{
    KpMapperConfig defaults;
    int w, a, s, d;
    int diagonal;
    int64_t mouse_scale;
    int64_t rx;
    int64_t ry;

    if (output == NULL) return;
    *output = (KpOutputState){0};
    if (input == NULL) return;

    if (config == NULL) {
        kp_mapper_default_config(&defaults);
        config = &defaults;
    }

    w = kp_key_down(input, KP_KEY_W);
    a = kp_key_down(input, KP_KEY_A);
    s = kp_key_down(input, KP_KEY_S);
    d = kp_key_down(input, KP_KEY_D);

    output->lx = digital_axis(d, a);
    output->ly = digital_axis(s, w);
    diagonal = (output->lx != 0 && output->ly != 0);
    if (diagonal) {
        output->lx = output->lx > 0 ? KP_DIAGONAL_AXIS : -KP_DIAGONAL_AXIS;
        output->ly = output->ly > 0 ? KP_DIAGONAL_AXIS : -KP_DIAGONAL_AXIS;
    }

    mouse_scale = config->mouse_sensitivity_q8;
    rx = ((int64_t)input->mouse_dx * mouse_scale) / 256;
    ry = ((int64_t)input->mouse_dy * mouse_scale) / 256;
    if (config->invert_mouse_y) ry = -ry;
    output->rx = clamp_axis(rx);
    output->ry = clamp_axis(ry);

    if (kp_mouse_down(input, KP_MOUSE_LEFT))  output->r2 = 255;
    if (kp_mouse_down(input, KP_MOUSE_RIGHT)) output->l2 = 255;

    if (kp_key_down(input, KP_KEY_SPACE))  set_button(output, KP_BTN_CROSS);
    if (kp_key_down(input, KP_KEY_LSHIFT)) set_button(output, KP_BTN_L3);
    if (kp_key_down(input, KP_KEY_C) || kp_key_down(input, KP_KEY_LCTRL))
        set_button(output, KP_BTN_CIRCLE);
    if (kp_key_down(input, KP_KEY_R) || kp_key_down(input, KP_KEY_F))
        set_button(output, KP_BTN_SQUARE);
    if (kp_key_down(input, KP_KEY_Q))      set_button(output, KP_BTN_L1);
    if (kp_key_down(input, KP_KEY_G))      set_button(output, KP_BTN_R1);
    if (kp_key_down(input, KP_KEY_E))      set_button(output, KP_BTN_R3);
    if (kp_key_down(input, KP_KEY_1) || kp_key_down(input, KP_KEY_2) || input->wheel_y != 0)
        set_button(output, KP_BTN_TRIANGLE);
    if (kp_mouse_down(input, KP_MOUSE_MIDDLE)) set_button(output, KP_BTN_DPAD_UP);
    if (kp_key_down(input, KP_KEY_M)) set_button(output, KP_BTN_TOUCHPAD);
    if (kp_key_down(input, KP_KEY_ESCAPE)) set_button(output, KP_BTN_OPTIONS);
}
