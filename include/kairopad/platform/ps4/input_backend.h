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

    /* Native libSceKeyboard status (PS4 FW 14.00 test path). */
    int32_t keyboard_sysmodule_rc;
    int32_t keyboard_module_rc;
    int32_t keyboard_init_rc;
    int32_t keyboard_handle;
    int32_t keyboard_thread_rc;
    int32_t keyboard_last_read_rc;

    uint32_t keyboard_reads;
    uint32_t keyboard_read_errors;
    uint32_t keyboard_raw_modifiers;

    /* Deprecated IME diagnostics retained for source compatibility. The
     * native-keyboard backend leaves these fields zero. */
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

/* Initialize UserService, then independently attempt native keyboard and mouse.
 * A successfully resolved user is sufficient for init to return 0; inspect
 * the status structure to see which devices opened successfully. */
int32_t kp_ps4_input_init(KpPs4InputStatus *status);

/* Produce one normalized snapshot. Consume-on-read mouse deltas are cleared
 * after this call. Call from the mapping loop at approximately 100 Hz. */
int32_t kp_ps4_input_poll(KpInputSnapshot *snapshot,
                          KpPs4InputStatus *status);

/* Request workers to stop. Safe to call before shutdown. */
void kp_ps4_input_request_stop(void);

/* Join workers and close device handles. */
int32_t kp_ps4_input_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif
