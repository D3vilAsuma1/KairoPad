#include "kairopad/ipc.h"

#include <limits.h>
#include <string.h>

#define KP_IPC_MAGIC_0 'K'
#define KP_IPC_MAGIC_1 'P'
#define KP_IPC_MAGIC_2 'A'
#define KP_IPC_MAGIC_3 'D'
#define KP_IPC_BUTTON_MASK 0x00003FFFu
#define KP_IPC_FLAGS_NONE 0u

static void put_u16_be(uint8_t *dst, uint16_t value)
{
    dst[0] = (uint8_t)(value >> 8);
    dst[1] = (uint8_t)value;
}

static void put_u32_be(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t)(value >> 24);
    dst[1] = (uint8_t)(value >> 16);
    dst[2] = (uint8_t)(value >> 8);
    dst[3] = (uint8_t)value;
}

static uint16_t get_u16_be(const uint8_t *src)
{
    return (uint16_t)(((uint16_t)src[0] << 8) | (uint16_t)src[1]);
}

static uint32_t get_u32_be(const uint8_t *src)
{
    return ((uint32_t)src[0] << 24) |
           ((uint32_t)src[1] << 16) |
           ((uint32_t)src[2] << 8) |
           (uint32_t)src[3];
}

static void put_i16_be(uint8_t *dst, int16_t value)
{
    uint16_t raw;
    memcpy(&raw, &value, sizeof(raw));
    put_u16_be(dst, raw);
}

static int16_t get_i16_be(const uint8_t *src)
{
    uint16_t raw = get_u16_be(src);
    int16_t value;
    memcpy(&value, &raw, sizeof(value));
    return value;
}

static uint32_t crc32_ieee(const uint8_t *data, size_t length)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;

    for (i = 0; i < length; ++i) {
        unsigned bit;
        crc ^= data[i];
        for (bit = 0; bit < 8u; ++bit) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static int state_is_valid(const KpOutputState *state)
{
    if (state == NULL)
        return 0;
    if ((state->buttons & ~KP_IPC_BUTTON_MASK) != 0u)
        return 0;
    if (state->lx == INT16_MIN || state->ly == INT16_MIN ||
        state->rx == INT16_MIN || state->ry == INT16_MIN)
        return 0;
    return 1;
}

int kp_ipc_packet_encode(uint8_t *packet, size_t capacity,
                         uint32_t sequence, const KpOutputState *state)
{
    if (packet == NULL || capacity < KP_IPC_PACKET_SIZE || sequence == 0u ||
        !state_is_valid(state))
        return -1;

    memset(packet, 0, KP_IPC_PACKET_SIZE);
    packet[0] = KP_IPC_MAGIC_0;
    packet[1] = KP_IPC_MAGIC_1;
    packet[2] = KP_IPC_MAGIC_2;
    packet[3] = KP_IPC_MAGIC_3;
    put_u16_be(packet + 4, KP_IPC_PROTOCOL_VERSION);
    put_u16_be(packet + 6, KP_IPC_PACKET_SIZE);
    put_u32_be(packet + 8, sequence);
    put_u32_be(packet + 12, state->buttons);
    put_i16_be(packet + 16, state->lx);
    put_i16_be(packet + 18, state->ly);
    put_i16_be(packet + 20, state->rx);
    put_i16_be(packet + 22, state->ry);
    packet[24] = state->l2;
    packet[25] = state->r2;
    put_u16_be(packet + 26, KP_IPC_FLAGS_NONE);
    put_u32_be(packet + 28, crc32_ieee(packet, 28u));
    return (int)KP_IPC_PACKET_SIZE;
}

int kp_ipc_packet_decode(const uint8_t *packet, size_t length,
                         KpOutputState *state, uint32_t *sequence)
{
    KpOutputState candidate;
    uint32_t packet_sequence;
    uint32_t expected_crc;

    if (packet == NULL || state == NULL || length != KP_IPC_PACKET_SIZE)
        return 0;
    if (packet[0] != KP_IPC_MAGIC_0 || packet[1] != KP_IPC_MAGIC_1 ||
        packet[2] != KP_IPC_MAGIC_2 || packet[3] != KP_IPC_MAGIC_3)
        return 0;
    if (get_u16_be(packet + 4) != KP_IPC_PROTOCOL_VERSION ||
        get_u16_be(packet + 6) != KP_IPC_PACKET_SIZE ||
        get_u16_be(packet + 26) != KP_IPC_FLAGS_NONE)
        return 0;

    expected_crc = get_u32_be(packet + 28);
    if (expected_crc != crc32_ieee(packet, 28u))
        return 0;

    packet_sequence = get_u32_be(packet + 8);
    if (packet_sequence == 0u)
        return 0;

    memset(&candidate, 0, sizeof(candidate));
    candidate.buttons = get_u32_be(packet + 12);
    candidate.lx = get_i16_be(packet + 16);
    candidate.ly = get_i16_be(packet + 18);
    candidate.rx = get_i16_be(packet + 20);
    candidate.ry = get_i16_be(packet + 22);
    candidate.l2 = packet[24];
    candidate.r2 = packet[25];

    if (!state_is_valid(&candidate))
        return 0;

    *state = candidate;
    if (sequence != NULL)
        *sequence = packet_sequence;
    return 1;
}

int kp_ipc_sequence_is_newer(uint32_t candidate, uint32_t previous)
{
    if (candidate == 0u || candidate == previous)
        return 0;
    if (previous == 0u)
        return 1;
    return (int32_t)(candidate - previous) > 0;
}
