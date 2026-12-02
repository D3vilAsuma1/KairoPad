#ifndef KAIROPAD_MAPPER_H
#define KAIROPAD_MAPPER_H

#include <stdint.h>
#include "kairopad/input.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Internal logical DS4 controls. These are NOT OrbisPadData button masks. */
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
    KP_BTN_DPAD_UP     = 1u << 10
} KpButton;

typedef struct KpMapperConfig {
    /* Fixed point Q8: 256 = 1.0x. Tune only after measuring the PS4 mouse path. */
    uint16_t mouse_sensitivity_q8;
    uint8_t invert_mouse_y;
} KpMapperConfig;

typedef struct KpOutputState {
    uint32_t buttons;
    int16_t lx;
    int16_t ly;
    int16_t rx;
    int16_t ry;
    uint8_t l2;
    uint8_t r2;
} KpOutputState;

void kp_mapper_default_config(KpMapperConfig *config);
void kp_map_warzone_qwertz(const KpInputSnapshot *input,
                           const KpMapperConfig *config,
                           KpOutputState *output);

#ifdef __cplusplus
}
#endif

#endif
