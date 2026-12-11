#include "kairopad/ipc.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static uint32_t test_crc32_ieee(const uint8_t *data, size_t length)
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

static void test_rewrite_crc(uint8_t *packet)
{
    uint32_t crc = test_crc32_ieee(packet, 28u);
    packet[28] = (uint8_t)(crc >> 24);
    packet[29] = (uint8_t)(crc >> 16);
    packet[30] = (uint8_t)(crc >> 8);
    packet[31] = (uint8_t)crc;
}

static void test_round_trip(void)
{
    uint8_t packet[KP_IPC_PACKET_SIZE];
    KpOutputState input = {
        .buttons = KP_BTN_CROSS | KP_BTN_DPAD_LEFT | KP_BTN_TOUCHPAD,
        .lx = -32767,
        .ly = 23170,
        .rx = 1234,
        .ry = -4321,
        .l2 = 128,
        .r2 = 255
    };
    KpOutputState output;
    uint32_t sequence = 0;

    assert(kp_ipc_packet_encode(packet, sizeof(packet), 42u, &input) ==
           (int)KP_IPC_PACKET_SIZE);
    assert(kp_ipc_packet_decode(packet, sizeof(packet), &output, &sequence) == 1);
    assert(sequence == 42u);
    assert(output.buttons == input.buttons);
    assert(output.lx == input.lx && output.ly == input.ly);
    assert(output.rx == input.rx && output.ry == input.ry);
    assert(output.l2 == input.l2 && output.r2 == input.r2);
}

static void test_rejects_bad_geometry_and_header(void)
{
    uint8_t packet[KP_IPC_PACKET_SIZE];
    KpOutputState state = {0};
    KpOutputState decoded;

    assert(kp_ipc_packet_encode(packet, sizeof(packet), 1u, &state) ==
           (int)KP_IPC_PACKET_SIZE);
    assert(kp_ipc_packet_decode(packet, sizeof(packet) - 1u, &decoded, NULL) == 0);

    packet[0] = 'X';
    assert(kp_ipc_packet_decode(packet, sizeof(packet), &decoded, NULL) == 0);

    assert(kp_ipc_packet_encode(packet, sizeof(packet), 1u, &state) ==
           (int)KP_IPC_PACKET_SIZE);
    packet[4] = 0;
    packet[5] = 2;
    assert(kp_ipc_packet_decode(packet, sizeof(packet), &decoded, NULL) == 0);
}

static void test_rejects_bad_crc_reserved_bits_and_state(void)
{
    uint8_t packet[KP_IPC_PACKET_SIZE];
    KpOutputState state = {0};
    KpOutputState decoded;

    assert(kp_ipc_packet_encode(packet, sizeof(packet), 7u, &state) ==
           (int)KP_IPC_PACKET_SIZE);
    packet[12] ^= 0x01u;
    assert(kp_ipc_packet_decode(packet, sizeof(packet), &decoded, NULL) == 0);

    assert(kp_ipc_packet_encode(packet, sizeof(packet), 7u, &state) ==
           (int)KP_IPC_PACKET_SIZE);
    packet[27] = 1u;
    assert(kp_ipc_packet_decode(packet, sizeof(packet), &decoded, NULL) == 0);

    assert(kp_ipc_packet_encode(packet, sizeof(packet), 7u, &state) ==
           (int)KP_IPC_PACKET_SIZE);
    packet[12] = 0x40u; /* 0x4000: unknown logical button above bit 13. */
    packet[13] = 0x00u;
    test_rewrite_crc(packet);
    assert(kp_ipc_packet_decode(packet, sizeof(packet), &decoded, NULL) == 0);

    assert(kp_ipc_packet_encode(packet, sizeof(packet), 7u, &state) ==
           (int)KP_IPC_PACKET_SIZE);
    packet[8] = packet[9] = packet[10] = packet[11] = 0u;
    test_rewrite_crc(packet);
    assert(kp_ipc_packet_decode(packet, sizeof(packet), &decoded, NULL) == 0);

    state.rx = INT16_MIN;
    assert(kp_ipc_packet_encode(packet, sizeof(packet), 8u, &state) == -1);
    state.rx = 0;
    assert(kp_ipc_packet_encode(packet, sizeof(packet), 0u, &state) == -1);
}

static void test_sequence_wrap(void)
{
    assert(kp_ipc_sequence_is_newer(1u, 0u));
    assert(kp_ipc_sequence_is_newer(2u, 1u));
    assert(kp_ipc_sequence_is_newer(1u, UINT32_MAX));
    assert(!kp_ipc_sequence_is_newer(0u, 1u));
    assert(!kp_ipc_sequence_is_newer(5u, 5u));
    assert(!kp_ipc_sequence_is_newer(4u, 5u));
}

int main(void)
{
    test_round_trip();
    test_rejects_bad_geometry_and_header();
    test_rejects_bad_crc_reserved_bits_and_state();
    test_sequence_wrap();
    puts("KairoPad IPC tests: all tests passed");
    return 0;
}
