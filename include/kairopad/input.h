#ifndef KAIROPAD_INPUT_H
#define KAIROPAD_INPUT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * USB HID Keyboard/Keypad Usage IDs (Usage Page 0x07).
 * These are physical HID usages, not localized character codes.  A backend
 * must normalize native keyboard events to these usages before mapping.
 */
typedef enum KpHidKey {
    KP_HID_KEY_A = 0x04,
    KP_HID_KEY_B = 0x05,
    KP_HID_KEY_C = 0x06,
    KP_HID_KEY_D = 0x07,
    KP_HID_KEY_E = 0x08,
    KP_HID_KEY_F = 0x09,
    KP_HID_KEY_G = 0x0A,
    KP_HID_KEY_H = 0x0B,
    KP_HID_KEY_I = 0x0C,
    KP_HID_KEY_J = 0x0D,
    KP_HID_KEY_K = 0x0E,
    KP_HID_KEY_L = 0x0F,
    KP_HID_KEY_M = 0x10,
    KP_HID_KEY_N = 0x11,
    KP_HID_KEY_O = 0x12,
    KP_HID_KEY_P = 0x13,
    KP_HID_KEY_Q = 0x14,
    KP_HID_KEY_R = 0x15,
    KP_HID_KEY_S = 0x16,
    KP_HID_KEY_T = 0x17,
    KP_HID_KEY_U = 0x18,
    KP_HID_KEY_V = 0x19,
    KP_HID_KEY_W = 0x1A,
    KP_HID_KEY_X = 0x1B,
    KP_HID_KEY_Y = 0x1C,
    KP_HID_KEY_Z = 0x1D,

    KP_HID_KEY_1 = 0x1E,
    KP_HID_KEY_2 = 0x1F,
    KP_HID_KEY_3 = 0x20,
    KP_HID_KEY_4 = 0x21,
    KP_HID_KEY_5 = 0x22,
    KP_HID_KEY_6 = 0x23,
    KP_HID_KEY_7 = 0x24,
    KP_HID_KEY_8 = 0x25,
    KP_HID_KEY_9 = 0x26,
    KP_HID_KEY_0 = 0x27,

    KP_HID_KEY_ENTER = 0x28,
    KP_HID_KEY_ESCAPE = 0x29,
    KP_HID_KEY_BACKSPACE = 0x2A,
    KP_HID_KEY_TAB = 0x2B,
    KP_HID_KEY_SPACE = 0x2C,
    KP_HID_KEY_MINUS = 0x2D,
    KP_HID_KEY_EQUAL = 0x2E,
    KP_HID_KEY_LEFT_BRACKET = 0x2F,
    KP_HID_KEY_RIGHT_BRACKET = 0x30,
    KP_HID_KEY_BACKSLASH = 0x31,
    KP_HID_KEY_SEMICOLON = 0x33,
    KP_HID_KEY_APOSTROPHE = 0x34,
    KP_HID_KEY_GRAVE = 0x35,
    KP_HID_KEY_COMMA = 0x36,
    KP_HID_KEY_PERIOD = 0x37,
    KP_HID_KEY_SLASH = 0x38,
    KP_HID_KEY_CAPS_LOCK = 0x39,

    KP_HID_KEY_F1 = 0x3A,
    KP_HID_KEY_F2 = 0x3B,
    KP_HID_KEY_F3 = 0x3C,
    KP_HID_KEY_F4 = 0x3D,
    KP_HID_KEY_F5 = 0x3E,
    KP_HID_KEY_F6 = 0x3F,
    KP_HID_KEY_F7 = 0x40,
    KP_HID_KEY_F8 = 0x41,
    KP_HID_KEY_F9 = 0x42,
    KP_HID_KEY_F10 = 0x43,
    KP_HID_KEY_F11 = 0x44,
    KP_HID_KEY_F12 = 0x45,

    KP_HID_KEY_PRINT_SCREEN = 0x46,
    KP_HID_KEY_SCROLL_LOCK = 0x47,
    KP_HID_KEY_PAUSE = 0x48,
    KP_HID_KEY_INSERT = 0x49,
    KP_HID_KEY_HOME = 0x4A,
    KP_HID_KEY_PAGE_UP = 0x4B,
    KP_HID_KEY_DELETE = 0x4C,
    KP_HID_KEY_END = 0x4D,
    KP_HID_KEY_PAGE_DOWN = 0x4E,
    KP_HID_KEY_RIGHT = 0x4F,
    KP_HID_KEY_LEFT = 0x50,
    KP_HID_KEY_DOWN = 0x51,
    KP_HID_KEY_UP = 0x52,

    KP_HID_KEY_LEFT_CTRL = 0xE0,
    KP_HID_KEY_LEFT_SHIFT = 0xE1,
    KP_HID_KEY_LEFT_ALT = 0xE2,
    KP_HID_KEY_LEFT_GUI = 0xE3,
    KP_HID_KEY_RIGHT_CTRL = 0xE4,
    KP_HID_KEY_RIGHT_SHIFT = 0xE5,
    KP_HID_KEY_RIGHT_ALT = 0xE6,
    KP_HID_KEY_RIGHT_GUI = 0xE7
} KpHidKey;

#define KP_HID_USAGE_COUNT 256u
#define KP_KEY_WORD_COUNT 4u

typedef enum KpMouseButton {
    KP_MOUSE_BUTTON_LEFT   = 1u << 0,
    KP_MOUSE_BUTTON_RIGHT  = 1u << 1,
    KP_MOUSE_BUTTON_MIDDLE = 1u << 2,
    KP_MOUSE_BUTTON_4      = 1u << 3,
    KP_MOUSE_BUTTON_5      = 1u << 4
} KpMouseButton;

/*
 * One normalized input sample. mouse_dx/dy are accumulated deltas since the
 * previous sample. wheel_y is a signed per-sample delta: positive is up,
 * negative is down. Backends should clear deltas after each snapshot.
 */
typedef struct KpInputSnapshot {
    uint64_t key_bits[KP_KEY_WORD_COUNT];
    uint16_t mouse_buttons;
    int32_t mouse_dx;
    int32_t mouse_dy;
    int16_t wheel_y;
} KpInputSnapshot;

static inline int kp_input_key_down(const KpInputSnapshot *input,
                                    uint16_t hid_usage)
{
    if (input == 0 || hid_usage == 0 || hid_usage >= KP_HID_USAGE_COUNT)
        return 0;
    return (input->key_bits[hid_usage >> 6] &
            (UINT64_C(1) << (hid_usage & 63u))) != 0;
}

static inline void kp_input_set_key(KpInputSnapshot *input,
                                    uint16_t hid_usage)
{
    if (input == 0 || hid_usage == 0 || hid_usage >= KP_HID_USAGE_COUNT)
        return;
    input->key_bits[hid_usage >> 6] |=
        (UINT64_C(1) << (hid_usage & 63u));
}

static inline void kp_input_clear_key(KpInputSnapshot *input,
                                      uint16_t hid_usage)
{
    if (input == 0 || hid_usage == 0 || hid_usage >= KP_HID_USAGE_COUNT)
        return;
    input->key_bits[hid_usage >> 6] &=
        ~(UINT64_C(1) << (hid_usage & 63u));
}

static inline int kp_input_mouse_down(const KpInputSnapshot *input,
                                      KpMouseButton button)
{
    return input != 0 &&
           (input->mouse_buttons & (uint16_t)button) != 0;
}

#ifdef __cplusplus
}
#endif

#endif
