#include "kairopad/platform/ps4/payload/ipc_receiver.h"
#include "kairopad/ipc.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <limits.h>
#include <string.h>

#include <orbis/libkernel.h>

static int g_receiver_fd = -1;

static int16_t kp_clamp_i16_sum(int64_t value)
{
    if (value > INT16_MAX)
        return INT16_MAX;
    if (value < -INT16_MAX)
        return (int16_t)-INT16_MAX;
    return (int16_t)value;
}

int32_t kp_payload_ipc_receiver_open(void)
{
    struct sockaddr_in address;
    int fd;

    if (g_receiver_fd >= 0)
        return 0;

    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return -1;

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons((uint16_t)KP_IPC_PORT);
    address.sin_addr.s_addr = htonl(0x7F000001u);

    if (bind(fd, (const struct sockaddr *)&address,
             (socklen_t)sizeof(address)) != 0) {
        close(fd);
        return -2;
    }

    {
        int flags = fcntl(fd, F_GETFL, 0);
        if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
            close(fd);
            return -3;
        }
    }

    g_receiver_fd = fd;
    return 0;
}

int32_t kp_payload_ipc_receiver_discard_pending(void)
{
    uint8_t packet[64];
    int32_t discarded = 0;
    const int32_t maximum = 4096;

    if (g_receiver_fd < 0)
        return -1;

    /* Socket is nonblocking. Drain only the finite startup backlog; the
     * regular 250 Hz loop starts receiving fresh reports after this. */
    while (discarded < maximum) {
        ssize_t got = recv(g_receiver_fd, packet, sizeof(packet), 0);
        if (got < 0)
            return discarded;
        ++discarded;
    }

    /* Reaching the safety bound means the queue did not become empty. Refuse
     * to start the virtual-pad session with a possibly stale input backlog. */
    return -1;
}

int32_t kp_payload_ipc_receiver_poll(KpOutputState *state,
                                     uint32_t *last_sequence,
                                     uint64_t *last_receive_time_us)
{
    uint8_t packet[64];
    KpOutputState newest;
    uint32_t newest_sequence;
    int have_newest = 0;
    int64_t accumulated_rx = 0;
    int64_t accumulated_ry = 0;
    unsigned i;
    uint64_t now_us;
    int reset_sequence_epoch;

    if (g_receiver_fd < 0 || state == NULL || last_sequence == NULL ||
        last_receive_time_us == NULL)
        return -1;

    newest = *state;
    newest_sequence = *last_sequence;
    now_us = sceKernelGetProcessTime();
    reset_sequence_epoch = (*last_receive_time_us == 0u ||
                            now_us - *last_receive_time_us > 500000u);
    if (reset_sequence_epoch)
        newest_sequence = 0u;

    for (i = 0; i < KP_IPC_MAX_RX_BURST; ++i) {
        KpOutputState candidate;
        uint32_t sequence = 0u;
        ssize_t got = recv(g_receiver_fd, packet, sizeof(packet), 0);

        if (got < 0) {
            /*
             * This socket is nonblocking. EAGAIN/EWOULDBLOCK means the
             * receive queue is empty; EINTR can also interrupt recv().
             * The PS4 payload CRT exposes FreeBSD errno through __error(),
             * while the OpenOrbis errno.h header may emit the musl
             * __errno_location symbol. Do not bind this payload source to
             * either errno ABI: leave the burst and retry on the next
             * 4 ms output tick. This matches the already-tested D3vilPS4
             * payload receiver behavior.
             */
            break;
        }
        if (got == 0)
            continue;
        if (!kp_ipc_packet_decode(packet, (size_t)got,
                                  &candidate, &sequence))
            continue;

        /* Permit a fresh PRX sender sequence after a quiet half-second or
         * after the caller explicitly reset the receive timestamp on resume. */
        if (!kp_ipc_sequence_is_newer(sequence, newest_sequence))
            continue;

        accumulated_rx += candidate.rx;
        accumulated_ry += candidate.ry;
        newest = candidate;
        newest_sequence = sequence;
        have_newest = 1;
    }

    if (!have_newest)
        return 0;

    /* Mouse movement is a per-snapshot impulse; preserve it across a drained
     * burst, but the payload consumes it only once after the next DS4 report. */
    newest.rx = kp_clamp_i16_sum(accumulated_rx);
    newest.ry = kp_clamp_i16_sum(accumulated_ry);

    *state = newest;
    *last_sequence = newest_sequence;
    *last_receive_time_us = sceKernelGetProcessTime();
    return 1;
}

void kp_payload_ipc_receiver_close(void)
{
    if (g_receiver_fd >= 0)
        close(g_receiver_fd);
    g_receiver_fd = -1;
}
