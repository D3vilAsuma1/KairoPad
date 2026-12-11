#ifndef KAIROPAD_PS4_IPC_SENDER_H
#define KAIROPAD_PS4_IPC_SENDER_H

#include <stdint.h>
#include "kairopad/mapper.h"

#ifdef __cplusplus
extern "C" {
#endif

int32_t kp_ps4_ipc_sender_open(void);
int32_t kp_ps4_ipc_sender_send(const KpOutputState *state);
void kp_ps4_ipc_sender_close(void);

#ifdef __cplusplus
}
#endif

#endif
