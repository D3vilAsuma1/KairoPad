#ifndef KAIROPAD_MAPPER_H
#define KAIROPAD_MAPPER_H

#include <stdint.h>
#include "kairopad/input.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Internal logical DS4 controls; not OrbisPadData masks. */
typedef enum KpButton {
    KP_BTN_CROSS       = 1u << 0,
    KP_BTN_CIRCLE      = 1u << 1,
    KP_BTN_SQUARE      = 1u << 2,
    KP_BTN_TRIANGLE    = 1u << 3,
    KP_BTN_L1          = 1u << 4,
    KP_BTN_R1          = 1u << 5,
    KP_BTN_L3          = 1u << 6,
    KP_BTN_R3          = 1u << 7,
    KP_BTN_OPTIONS     = 1u << 8,
    KP_BTN_TOUCHPAD    = 1u << 9,
    KP_BTN_DPAD_UP     = 1u << 10,
    KP_BTN_DPAD_DOWN   = 1u << 11,
    KP_BTN_DPAD_LEFT   = 1u << 12,
    KP_BTN_DPAD_RIGHT  = 1u << 13
} KpButton;

typedef enum KpBindingSource {
    KP_BIND_KEYBOARD = 1,
    KP_BIND_MOUSE_BUTTON,
    KP_BIND_MOUSE_WHEEL
} KpBindingSource;

typedef enum KpWheelBinding {
    KP_WHEEL_ANY = 0,
    KP_WHEEL_UP = 1,
    KP_WHEEL_DOWN = 2
} KpWheelBinding;

/* A binding target is a logical controller action, never a game-specific API. */
typedef enum KpAction {
    KP_ACTION_CROSS = 1,
    KP_ACTION_CIRCLE,
    KP_ACTION_SQUARE,
    KP_ACTION_TRIANGLE,
    KP_ACTION_L1,
    KP_ACTION_R1,
    KP_ACTION_L2,
    KP_ACTION_R2,
    KP_ACTION_L3,
    KP_ACTION_R3,
    KP_ACTION_OPTIONS,
    KP_ACTION_TOUCHPAD,
    KP_ACTION_DPAD_UP,
    KP_ACTION_DPAD_DOWN,
    KP_ACTION_DPAD_LEFT,
    KP_ACTION_DPAD_RIGHT
} KpAction;

#define KP_PROFILE_MAX_BINDINGS 32u

typedef struct KpDigitalBinding {
    uint8_t source;
    uint16_t code;
    uint8_t action;
} KpDigitalBinding;

typedef struct KpProfile {
    const char *id;
    const char *display_name;

    /* Zero disables the corresponding movement direction. */
    uint16_t move_forward;
    uint16_t move_backward;
    uint16_t move_left;
    uint16_t move_right;

    /* Fixed point Q8: 256 = 1.0x. 32-bit is required for current high gain. */
    uint32_t mouse_sensitivity_q8;
    uint8_t invert_mouse_y;
    uint8_t normalize_diagonal;

    uint8_t binding_count;
    KpDigitalBinding bindings[KP_PROFILE_MAX_BINDINGS];
} KpProfile;

typedef enum KpProfileResult {
    KP_PROFILE_OK = 0,
    KP_PROFILE_ERROR_NULL,
    KP_PROFILE_ERROR_MOVEMENT_KEY,
    KP_PROFILE_ERROR_FLAGS,
    KP_PROFILE_ERROR_BINDING_COUNT,
    KP_PROFILE_ERROR_BINDING_SOURCE,
    KP_PROFILE_ERROR_BINDING_CODE,
    KP_PROFILE_ERROR_BINDING_ACTION
} KpProfileResult;

/*
 * Logical DS4 output for one normalized input snapshot.
 * Buttons, left-stick axes, and trigger values represent the current level
 * state. Mouse-wheel bindings may create one-snapshot button events. RX/RY
 * are scaled mouse-delta values for this snapshot, not an integrated stick
 * position. A downstream writer may hold the resulting absolute stick
 * deflection in reports until the next input snapshot, but must never add the
 * same sample to an accumulated stick position on every output tick.
 */
typedef struct KpOutputState {
    uint32_t buttons;
    int16_t lx;
    int16_t ly;
    int16_t rx;
    int16_t ry;
    uint8_t l2;
    uint8_t r2;
} KpOutputState;

KpProfileResult kp_profile_validate(const KpProfile *profile);
KpProfileResult kp_mapper_map(const KpInputSnapshot *input,
                              const KpProfile *profile,
                              KpOutputState *output);

#ifdef __cplusplus
}
#endif

#endif
