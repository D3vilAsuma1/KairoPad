#ifndef KAIROPAD_PS4_PAYLOAD_VIRTUAL_DS4_H
#define KAIROPAD_PS4_PAYLOAD_VIRTUAL_DS4_H

#include <stdint.h>
#include "kairopad/mapper.h"

#ifdef __cplusplus
extern "C" {
#endif

int32_t kp_payload_vpad_init(void);
int32_t kp_payload_vpad_update(const KpOutputState *state);
void kp_payload_vpad_shutdown(void);
int kp_payload_vpad_is_active(void);
/* True until the PS4 login manager assigns the new virtual pad to a user. */
int kp_payload_vpad_user_selection_pending(void);
/* Pump the retained klog watch once; returns 1 when an owner is confirmed. */
int kp_payload_vpad_poll_user_owner(void);
/* While the user picker is active, pass only D-pad/Cross/Circle controls. */
void kp_payload_vpad_filter_user_selection(const KpOutputState *input,
                                           KpOutputState *filtered);

#ifdef __cplusplus
}
#endif

#endif
