#ifndef KAIROPAD_INPUT_H
#define KAIROPAD_INPUT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Logical keys. Platform backends translate native keycodes to these IDs. */
typedef enum KpKey {
    KP_KEY_W = 0,
    KP_KEY_A,
    KP_KEY_S,
    KP_KEY_D,
    KP_KEY_SPACE,
    KP_KEY_LSHIFT,
    KP_KEY_C,
    KP_KEY_LCTRL,
    KP_KEY_R,
    KP_KEY_F,
    KP_KEY_Q,
    KP_KEY_G,
    KP_KEY_E,
    KP_KEY_1,
    KP_KEY_2,
    KP_KEY_ESCAPE,
    KP_KEY_M,
    KP_KEY_COUNT
} KpKey;

#define KP_KEY_BIT(key) (UINT64_C(1) << (unsigned)(key))

typedef enum KpMouseButton {
    KP_MOUSE_LEFT   = 1u << 0,
    KP_MOUSE_RIGHT  = 1u << 1,
    KP_MOUSE_MIDDLE = 1u << 2
} KpMouseButton;

typedef struct KpInputSnapshot {
    uint64_t keys_down;
    uint8_t mouse_buttons;
    int32_t mouse_dx;
    int32_t mouse_dy;
    int8_t wheel_y;
} KpInputSnapshot;

static inline int kp_key_down(const KpInputSnapshot *input, KpKey key)
{
    return input != 0 && key >= 0 && key < KP_KEY_COUNT &&
           (input->keys_down & KP_KEY_BIT(key)) != 0;
}

static inline int kp_mouse_down(const KpInputSnapshot *input, KpMouseButton button)
{
    return input != 0 && (input->mouse_buttons & (uint8_t)button) != 0;
}

#ifdef __cplusplus
}
#endif

#endif
