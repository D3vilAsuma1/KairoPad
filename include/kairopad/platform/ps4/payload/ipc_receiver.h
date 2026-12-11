#ifndef KAIROPAD_PS4_PAYLOAD_IPC_RECEIVER_H
#define KAIROPAD_PS4_PAYLOAD_IPC_RECEIVER_H

#include <stdint.h>
#include "kairopad/mapper.h"

#ifdef __cplusplus
extern "C" {
#endif

int32_t kp_payload_ipc_receiver_open(void);
/* Discard reports queued while the virtual DS4 was being created. */
int32_t kp_payload_ipc_receiver_discard_pending(void);
/* Returns 1 when a newer valid state was received, 0 when none is queued. */
int32_t kp_payload_ipc_receiver_poll(KpOutputState *state,
                                     uint32_t *last_sequence,
                                     uint64_t *last_receive_time_us);
void kp_payload_ipc_receiver_close(void);

#ifdef __cplusplus
}
#endif

#endif
