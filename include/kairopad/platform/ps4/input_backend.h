#ifndef KAIROPAD_PS4_INPUT_BACKEND_H
#define KAIROPAD_PS4_INPUT_BACKEND_H

#include <stdint.h>
#include "kairopad/input.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct KpPs4InputStatus {
    int32_t user_id;
    int32_t user_service_rc;

    int32_t mouse_sysmodule_rc;
    int32_t mouse_module_rc;
    int32_t mouse_init_rc;
    int32_t mouse_handle; /* positive handle after a successful open */
    int32_t mouse_thread_rc;
    int32_t mouse_last_read_rc;

    int32_t ime_sysmodule_rc;
    int32_t ime_module_rc;
    int32_t ime_open_rc;
    int32_t ime_thread_rc;
    int32_t ime_last_update_rc;

    uint32_t mouse_records;
    uint32_t mouse_read_errors;
    uint32_t ime_events;
    uint32_t ime_update_calls;
    uint32_t ime_raw_modifiers;

    uint8_t keyboard_open;
    uint8_t keyboard_connected;
    uint8_t keyboard_stale;
    uint8_t mouse_open;
    uint8_t mouse_connected;
    uint8_t reserved[3];
} KpPs4InputStatus;

/*
 * Initialize UserService, then independently attempt IME keyboard and mouse.
 * A successfully resolved user is sufficient for init to return 0; inspect
 * the status structure to see which devices opened successfully.
 */
int32_t kp_ps4_input_init(KpPs4InputStatus *status);

/*
 * Produce one normalized snapshot. Consume-on-read mouse deltas are cleared
 * after this call. Call from the mapping loop at approximately 100 Hz.
 */
int32_t kp_ps4_input_poll(KpInputSnapshot *snapshot,
                          KpPs4InputStatus *status);

/* Request workers to stop. Safe to call before shutdown. */
void kp_ps4_input_request_stop(void);

/* Join workers and close device handles. See backend documentation for the
 * known sceImeUpdate blocking caveat before unloading a plugin. */
int32_t kp_ps4_input_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif
