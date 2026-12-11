#ifndef KAIROPAD_PS4_PAYLOAD_APP_OBSERVER_H
#define KAIROPAD_PS4_PAYLOAD_APP_OBSERVER_H

#include <stdint.h>
#include "kairopad/lifecycle.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Load SystemService and resolve the two FW 14.00-tested read-only queries:
 * GetAppIdOfBigApp and GetAppFocusedAppStatus. No LNC/UserService init. */
int32_t kp_payload_app_observer_init(void);
void kp_payload_app_observer_shutdown(void);

/* Find the current Big App, including a game behind HOME/Quick Menu focus. */
KpTrackedAppStatus kp_payload_app_observer_find_big_app(uint32_t *app_id);

/* Query the status of the exact Big-App runtime ID selected at session start. */
KpTrackedAppStatus kp_payload_app_observer_query_tracked(
    uint32_t tracked_app_id);

#ifdef __cplusplus
}
#endif

#endif
