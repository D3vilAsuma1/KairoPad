#include "kairopad/mapper.h"

#include <stddef.h>

#define KP_DIAGONAL_AXIS 23170
#define KP_VALID_MOUSE_BUTTONS ((uint16_t)0x001Fu)
#define KP_VALID_BUTTON_MASK ((uint32_t)0x3FFFu)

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

static int valid_hid_movement_key(uint16_t key)
{
    return key == 0 || key < KP_HID_USAGE_COUNT;
}

static int valid_action(uint8_t action)
{
    return action >= KP_ACTION_CROSS && action <= KP_ACTION_DPAD_RIGHT;
}

KpProfileResult kp_profile_validate(const KpProfile *profile)
{
    uint8_t i;

    if (profile == NULL) return KP_PROFILE_ERROR_NULL;

    if (!valid_hid_movement_key(profile->move_forward) ||
        !valid_hid_movement_key(profile->move_backward) ||
        !valid_hid_movement_key(profile->move_left) ||
        !valid_hid_movement_key(profile->move_right))
        return KP_PROFILE_ERROR_MOVEMENT_KEY;

    if (profile->invert_mouse_y > 1 || profile->normalize_diagonal > 1)
        return KP_PROFILE_ERROR_FLAGS;

    if (profile->binding_count > KP_PROFILE_MAX_BINDINGS)
        return KP_PROFILE_ERROR_BINDING_COUNT;

    for (i = 0; i < profile->binding_count; ++i) {
        const KpDigitalBinding *binding = &profile->bindings[i];

        if (binding->source < KP_BIND_KEYBOARD ||
            binding->source > KP_BIND_MOUSE_WHEEL)
            return KP_PROFILE_ERROR_BINDING_SOURCE;

        if (binding->source == KP_BIND_KEYBOARD) {
            /* HID usage 0 is reserved; 1..255 are representable usages. */
            if (binding->code == 0 || binding->code >= KP_HID_USAGE_COUNT)
                return KP_PROFILE_ERROR_BINDING_CODE;
        } else if (binding->source == KP_BIND_MOUSE_BUTTON) {
            if (binding->code == 0 ||
                (binding->code & (uint16_t)(binding->code - 1u)) != 0 ||
                (binding->code & (uint16_t)~KP_VALID_MOUSE_BUTTONS) != 0)
                return KP_PROFILE_ERROR_BINDING_CODE;
        } else {
            if (binding->code > KP_WHEEL_DOWN)
                return KP_PROFILE_ERROR_BINDING_CODE;
        }

        if (!valid_action(binding->action))
            return KP_PROFILE_ERROR_BINDING_ACTION;
    }

    return KP_PROFILE_OK;
}

static int binding_active(const KpInputSnapshot *input,
                          const KpDigitalBinding *binding)
{
    switch ((KpBindingSource)binding->source) {
        case KP_BIND_KEYBOARD:
            return kp_input_key_down(input, binding->code);

        case KP_BIND_MOUSE_BUTTON:
            return (input->mouse_buttons & binding->code) != 0;

        case KP_BIND_MOUSE_WHEEL:
            if (binding->code == KP_WHEEL_ANY)
                return input->wheel_y != 0;
            if (binding->code == KP_WHEEL_UP)
                return input->wheel_y > 0;
            return input->wheel_y < 0;

        default:
            return 0;
    }
}

static void apply_action(KpOutputState *output, KpAction action)
{
    switch (action) {
        case KP_ACTION_CROSS:        output->buttons |= KP_BTN_CROSS; break;
        case KP_ACTION_CIRCLE:       output->buttons |= KP_BTN_CIRCLE; break;
        case KP_ACTION_SQUARE:       output->buttons |= KP_BTN_SQUARE; break;
        case KP_ACTION_TRIANGLE:     output->buttons |= KP_BTN_TRIANGLE; break;
        case KP_ACTION_L1:           output->buttons |= KP_BTN_L1; break;
        case KP_ACTION_R1:           output->buttons |= KP_BTN_R1; break;
        case KP_ACTION_L2:           output->l2 = 255; break;
        case KP_ACTION_R2:           output->r2 = 255; break;
        case KP_ACTION_L3:           output->buttons |= KP_BTN_L3; break;
        case KP_ACTION_R3:           output->buttons |= KP_BTN_R3; break;
        case KP_ACTION_OPTIONS:      output->buttons |= KP_BTN_OPTIONS; break;
        case KP_ACTION_TOUCHPAD:     output->buttons |= KP_BTN_TOUCHPAD; break;
        case KP_ACTION_DPAD_UP:      output->buttons |= KP_BTN_DPAD_UP; break;
        case KP_ACTION_DPAD_DOWN:    output->buttons |= KP_BTN_DPAD_DOWN; break;
        case KP_ACTION_DPAD_LEFT:    output->buttons |= KP_BTN_DPAD_LEFT; break;
        case KP_ACTION_DPAD_RIGHT:   output->buttons |= KP_BTN_DPAD_RIGHT; break;
        default: break;
    }
}

KpProfileResult kp_mapper_map(const KpInputSnapshot *input,
                              const KpProfile *profile,
                              KpOutputState *output)
{
    KpProfileResult result;
    int forward, backward, left, right;
    int64_t mouse_scale;
    int64_t rx, ry;
    uint8_t i;

    if (output == NULL) return KP_PROFILE_ERROR_NULL;
    *output = (KpOutputState){0};

    if (input == NULL) return KP_PROFILE_ERROR_NULL;
    result = kp_profile_validate(profile);
    if (result != KP_PROFILE_OK) return result;

    forward = profile->move_forward != 0 &&
              kp_input_key_down(input, profile->move_forward);
    backward = profile->move_backward != 0 &&
               kp_input_key_down(input, profile->move_backward);
    left = profile->move_left != 0 &&
           kp_input_key_down(input, profile->move_left);
    right = profile->move_right != 0 &&
            kp_input_key_down(input, profile->move_right);

    output->lx = digital_axis(right, left);
    output->ly = digital_axis(backward, forward);

    if (profile->normalize_diagonal && output->lx != 0 && output->ly != 0) {
        output->lx = output->lx > 0 ? KP_DIAGONAL_AXIS : -KP_DIAGONAL_AXIS;
        output->ly = output->ly > 0 ? KP_DIAGONAL_AXIS : -KP_DIAGONAL_AXIS;
    }

    mouse_scale = profile->mouse_sensitivity_q8;
    rx = ((int64_t)input->mouse_dx * mouse_scale) / 256;
    ry = ((int64_t)input->mouse_dy * mouse_scale) / 256;
    if (profile->invert_mouse_y) ry = -ry;
    output->rx = clamp_axis(rx);
    output->ry = clamp_axis(ry);

    for (i = 0; i < profile->binding_count; ++i) {
        const KpDigitalBinding *binding = &profile->bindings[i];
        if (binding_active(input, binding))
            apply_action(output, (KpAction)binding->action);
    }

    /* Defensive invariant: no profile may emit unknown logical button bits. */
    output->buttons &= KP_VALID_BUTTON_MASK;
    return KP_PROFILE_OK;
}
