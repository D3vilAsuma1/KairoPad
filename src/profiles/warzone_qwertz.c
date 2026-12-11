#include "kairopad/profiles.h"

/*
 * Warzone-inspired German QWERTZ starter preset.
 * This is only data: the mapping engine contains no game/title detection.
 * HID values refer to physical USB Keyboard/Keypad Usage IDs.
 */
const KpProfile KP_PROFILE_WARZONE_QWERTZ = {
    .id = "warzone_qwertz",
    .display_name = "Warzone-inspired (German QWERTZ)",
    .move_forward = KP_HID_KEY_W,
    .move_backward = KP_HID_KEY_S,
    .move_left = KP_HID_KEY_A,
    .move_right = KP_HID_KEY_D,
    .mouse_sensitivity_q8 = 1048576u,
    .invert_mouse_y = 0,
    .normalize_diagonal = 1,
    .binding_count = 21,
    .bindings = {
        { KP_BIND_KEYBOARD, KP_HID_KEY_SPACE,       KP_ACTION_CROSS },
        { KP_BIND_KEYBOARD, KP_HID_KEY_LEFT_SHIFT,  KP_ACTION_L3 },
        { KP_BIND_KEYBOARD, KP_HID_KEY_C,           KP_ACTION_CIRCLE },
        { KP_BIND_KEYBOARD, KP_HID_KEY_LEFT_CTRL,   KP_ACTION_CIRCLE },
        { KP_BIND_KEYBOARD, KP_HID_KEY_R,           KP_ACTION_SQUARE },
        { KP_BIND_KEYBOARD, KP_HID_KEY_F,           KP_ACTION_SQUARE },
        { KP_BIND_KEYBOARD, KP_HID_KEY_Q,           KP_ACTION_L1 },
        { KP_BIND_KEYBOARD, KP_HID_KEY_G,           KP_ACTION_R1 },
        { KP_BIND_KEYBOARD, KP_HID_KEY_E,           KP_ACTION_R3 },
        { KP_BIND_KEYBOARD, KP_HID_KEY_1,           KP_ACTION_TRIANGLE },
        { KP_BIND_KEYBOARD, KP_HID_KEY_2,           KP_ACTION_TRIANGLE },
        { KP_BIND_KEYBOARD, KP_HID_KEY_M,           KP_ACTION_TOUCHPAD },
        { KP_BIND_KEYBOARD, KP_HID_KEY_ESCAPE,      KP_ACTION_OPTIONS },
        { KP_BIND_KEYBOARD, 0x52u, KP_ACTION_DPAD_UP },
        { KP_BIND_KEYBOARD, 0x51u, KP_ACTION_DPAD_DOWN },
        { KP_BIND_KEYBOARD, 0x50u, KP_ACTION_DPAD_LEFT },
        { KP_BIND_KEYBOARD, 0x4Fu, KP_ACTION_DPAD_RIGHT },
        { KP_BIND_MOUSE_BUTTON, KP_MOUSE_BUTTON_LEFT,   KP_ACTION_R2 },
        { KP_BIND_MOUSE_BUTTON, KP_MOUSE_BUTTON_RIGHT,  KP_ACTION_L2 },
        { KP_BIND_MOUSE_BUTTON, KP_MOUSE_BUTTON_MIDDLE, KP_ACTION_DPAD_UP },
        { KP_BIND_MOUSE_WHEEL, KP_WHEEL_ANY,             KP_ACTION_TRIANGLE }
    }
};
