#include "kairopad/platform/ps4/ipc_sender.h"
#include "kairopad/ipc.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <string.h>

static int g_sender_fd = -1;
static uint32_t g_sender_sequence;

int32_t kp_ps4_ipc_sender_open(void)
{
    if (g_sender_fd >= 0)
        return 0;

    g_sender_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_sender_fd < 0)
        return -1;

    g_sender_sequence = 0u;
    return 0;
}

int32_t kp_ps4_ipc_sender_send(const KpOutputState *state)
{
    uint8_t packet[KP_IPC_PACKET_SIZE];
    struct sockaddr_in destination;
    ssize_t sent;
    int encoded;

    if (g_sender_fd < 0 || state == NULL)
        return -1;

    ++g_sender_sequence;
    if (g_sender_sequence == 0u)
        ++g_sender_sequence;

    encoded = kp_ipc_packet_encode(packet, sizeof(packet),
                                   g_sender_sequence, state);
    if (encoded != (int)sizeof(packet))
        return -2;

    memset(&destination, 0, sizeof(destination));
    destination.sin_family = AF_INET;
    destination.sin_port = htons((uint16_t)KP_IPC_PORT);
    destination.sin_addr.s_addr = htonl(0x7F000001u);

    sent = sendto(g_sender_fd, packet, sizeof(packet), 0,
                  (const struct sockaddr *)&destination,
                  (socklen_t)sizeof(destination));
    if (sent != (ssize_t)sizeof(packet))
        return -3;

    return 0;
}

void kp_ps4_ipc_sender_close(void)
{
    if (g_sender_fd >= 0)
        close(g_sender_fd);
    g_sender_fd = -1;
    g_sender_sequence = 0u;
}
