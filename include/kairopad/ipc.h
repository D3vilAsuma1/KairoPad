#ifndef KAIROPAD_IPC_H
#define KAIROPAD_IPC_H

#include <stddef.h>
#include <stdint.h>
#include "kairopad/mapper.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Localhost UDP protocol between the game PRX and the manually-started payload. */
#define KP_IPC_PORT 3233u
#define KP_IPC_PROTOCOL_VERSION 1u
#define KP_IPC_PACKET_SIZE 32u
/* Sender runs at 100 Hz; tolerate short PS4 scheduling/logging stalls. */
#define KP_IPC_STATE_TIMEOUT_US 100000u
#define KP_IPC_MAX_RX_BURST 16u

/* Encode/decode are platform-independent and have host unit tests. */
int kp_ipc_packet_encode(uint8_t *packet, size_t capacity,
                         uint32_t sequence, const KpOutputState *state);
int kp_ipc_packet_decode(const uint8_t *packet, size_t length,
                         KpOutputState *state, uint32_t *sequence);

/* Modular sequence comparison; sequence zero is reserved as invalid. */
int kp_ipc_sequence_is_newer(uint32_t candidate, uint32_t previous);

#ifdef __cplusplus
}
#endif

#endif
