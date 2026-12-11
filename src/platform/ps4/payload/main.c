#include "kairopad/ipc.h"
#include "kairopad/lifecycle.h"
#include "kairopad/platform/ps4/payload/app_observer.h"
#include "kairopad/platform/ps4/payload/ipc_receiver.h"
#include "kairopad/platform/ps4/payload/virtual_ds4.h"

#include "xcp_log.h"

#include <orbis/libkernel.h>

#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#define KP_PAYLOAD_STOP_FILE "/data/KairoPad.stop"
#define KP_PAYLOAD_OUTPUT_INTERVAL_US 4000u
#define KP_PAYLOAD_APP_POLL_INTERVAL_US 100000u
#define KP_PAYLOAD_STOP_POLL_INTERVAL_US 1000000u
#define KP_PAYLOAD_LOG_INTERVAL_US 5000000u

static int kp_payload_stop_file_exists(void)
{
    int fd = open(KP_PAYLOAD_STOP_FILE, O_RDONLY);

    if (fd < 0)
        return 0;

    close(fd);
    (void)unlink(KP_PAYLOAD_STOP_FILE);
    return 1;
}

static void kp_payload_force_neutral(KpOutputState *state)
{
    if (state != NULL)
        memset(state, 0, sizeof(*state));
}

static int32_t kp_payload_start_game_session(uint32_t app_id)
{
    int32_t rc;

    printf("[KairoPad][PAYLOAD] Game session start: app_id=0x%08x\n",
           (unsigned int)app_id);

    /* Bind IPC before VDA startup, matching the proven D3vilPS4 ordering.
     * The main thread waits for AddDevice/klog discovery, so snapshots may
     * queue here; discard that startup backlog before forwarding any input. */
    rc = kp_payload_ipc_receiver_open();
    printf("[KairoPad][PAYLOAD] IPC receiver rc=%d port=%u\n",
           (int)rc, (unsigned int)KP_IPC_PORT);
    if (rc != 0)
        return rc;

    rc = kp_payload_vpad_init();
    printf("[KairoPad][PAYLOAD] Virtual DS4 init rc=0x%08x\n",
           (unsigned int)rc);
    if (rc != 0) {
        kp_payload_ipc_receiver_close();
        return rc;
    }

    /* AddDevice/klog discovery can take several seconds. The PRX socket
     * queue may contain those pre-session snapshots; discard them so the
     * newly-created DS4 starts from neutral and only receives fresh state. */
    rc = kp_payload_ipc_receiver_discard_pending();
    printf("[KairoPad][PAYLOAD] Startup IPC backlog discarded: %d packets\n",
           (int)rc);
    if (rc < 0) {
        kp_payload_vpad_shutdown();
        kp_payload_ipc_receiver_close();
        return rc;
    }

    printf("[KairoPad][PAYLOAD] Session active. Output=250 Hz, state timeout=%u us.\n",
           (unsigned int)KP_IPC_STATE_TIMEOUT_US);
    return 0;
}

static void kp_payload_stop_game_session(void)
{
    KpOutputState neutral;

    kp_payload_force_neutral(&neutral);
    if (kp_payload_vpad_is_active()) {
        (void)kp_payload_vpad_update(&neutral);
        sceKernelUsleep(KP_PAYLOAD_OUTPUT_INTERVAL_US);
        kp_payload_vpad_shutdown();
    }
    kp_payload_ipc_receiver_close();
}

int main(void)
{
    KpLifecycle lifecycle;
    KpOutputState current_state;
    uint32_t tracked_app_id = 0u;
    uint32_t last_sequence = 0u;
    uint64_t last_receive_time_us = 0u;
    uint64_t next_app_poll_us = 0u;
    uint64_t next_stop_check_us = 0u;
    uint64_t next_wait_log_us = 0u;
    uint64_t next_unknown_log_us = 0u;
    uint32_t loop_count = 0u;
    uint32_t received_packets = 0u;
    uint32_t insert_errors = 0u;
    int session_active = 0;
    int session_input_blocked = 0;
    int timeout_logged = 0;
    int observer_initialized = 0;
    int32_t rc;

    (void)xcp_log_open();
    printf("[KairoPad][PAYLOAD] Manual system payload starting.\n");
    printf("[KairoPad][PAYLOAD] Stop file: %s\n", KP_PAYLOAD_STOP_FILE);

    memset(&current_state, 0, sizeof(current_state));
    kp_lifecycle_init(&lifecycle);

    rc = kp_payload_app_observer_init();
    if (rc != 0) {
        printf("[KairoPad][PAYLOAD] App observer initialization failed: 0x%08x. Exiting rather than running without lifecycle safety.\n",
               (unsigned int)rc);
        kp_payload_app_observer_shutdown();
        xcp_log_close();
        return rc;
    }
    observer_initialized = 1;

    printf("[KairoPad][PAYLOAD] Waiting for a Big App. Start a game or start this payload while a game is already open.\n");
    next_wait_log_us = sceKernelGetProcessTime() + KP_PAYLOAD_LOG_INTERVAL_US;

    for (;;) {
        uint64_t now_us = sceKernelGetProcessTime();
        ++loop_count;

        if (now_us >= next_stop_check_us) {
            next_stop_check_us = now_us + KP_PAYLOAD_STOP_POLL_INTERVAL_US;
            if (kp_payload_stop_file_exists()) {
                printf("[KairoPad][PAYLOAD] Manual stop file detected.\n");
                break;
            }
        }

        if (!session_active) {
            if (now_us >= next_app_poll_us) {
                uint32_t app_id = 0u;
                KpTrackedAppStatus app_status;
                KpLifecycleAction action;

                app_status = kp_payload_app_observer_find_big_app(&app_id);

                if (app_status == KP_TRACKED_APP_RUNNING ||
                    app_status == KP_TRACKED_APP_SYSTEM_UI_FOCUSED) {
                    action = kp_lifecycle_update(&lifecycle, app_status,
                                                 app_id);
                    if (action == KP_LIFECYCLE_ACTION_START_SESSION) {
                        tracked_app_id = app_id;
                        rc = kp_payload_start_game_session(tracked_app_id);
                        if (rc != 0) {
                            printf("[KairoPad][PAYLOAD] Session initialization failed; refusing to retry AddDevice blindly. rc=0x%08x\n",
                                   (unsigned int)rc);
                            kp_payload_stop_game_session();
                            break;
                        }

                        session_active = 1;
                        session_input_blocked =
                            app_status == KP_TRACKED_APP_SYSTEM_UI_FOCUSED;
                        if (session_input_blocked) {
                            kp_payload_force_neutral(&current_state);
                            printf("[KairoPad][LIFECYCLE] Session created while HOME/Quick Menu has focus; virtual-pad output starts neutral.\n");
                        }
                        last_sequence = 0u;
                        last_receive_time_us = 0u;
                        timeout_logged = 0;
                        next_app_poll_us = now_us;
                    }
                }
                next_app_poll_us = now_us + KP_PAYLOAD_APP_POLL_INTERVAL_US;
            }

            if (now_us >= next_wait_log_us) {
                printf("[KairoPad][PAYLOAD] Still waiting for a running Big App.\n");
                next_wait_log_us = now_us + KP_PAYLOAD_LOG_INTERVAL_US;
            }

            sceKernelUsleep(KP_PAYLOAD_OUTPUT_INTERVAL_US * 25u);
            continue;
        }

        if (now_us >= next_app_poll_us) {
            KpTrackedAppStatus app_status =
                kp_payload_app_observer_query_tracked(tracked_app_id);
            KpLifecycleAction action = kp_lifecycle_update(
                &lifecycle, app_status, tracked_app_id);

            if (app_status == KP_TRACKED_APP_SYSTEM_UI_FOCUSED ||
                app_status == KP_TRACKED_APP_SUSPENDED ||
                app_status == KP_TRACKED_APP_UNKNOWN ||
                app_status == KP_TRACKED_APP_CLOSED) {
                /* Fail closed immediately on System UI focus, suspension,
                 * uncertainty, or the first CLOSED observation. Keep draining
                 * queued packets while the lifecycle core gathers its three
                 * close proofs, so the home screen receives no residual input. */
                if (!session_input_blocked) {
                    if (app_status == KP_TRACKED_APP_SYSTEM_UI_FOCUSED) {
                        printf("[KairoPad][LIFECYCLE] HOME/Quick Menu has focus; virtual-pad output held neutral.\n");
                    } else if (app_status == KP_TRACKED_APP_SUSPENDED) {
                        printf("[KairoPad][LIFECYCLE] Tracked game is not the focused Big App; output held neutral.\n");
                    } else if (app_status == KP_TRACKED_APP_CLOSED) {
                        printf("[KairoPad][LIFECYCLE] Tracked game appears closed; neutral output while confirming shutdown.\n");
                    } else {
                        printf("[KairoPad][LIFECYCLE] App state unknown; input blocked and output held neutral.\n");
                    }
                    session_input_blocked = 1;
                }
                kp_payload_force_neutral(&current_state);
                timeout_logged = 0;
            } else if (app_status == KP_TRACKED_APP_RUNNING &&
                       session_input_blocked) {
                /* Start a fresh IPC sequence epoch after game focus returns. */
                printf("[KairoPad][LIFECYCLE] Tracked game is verified focused; accepting fresh input.\n");
                session_input_blocked = 0;
                kp_payload_force_neutral(&current_state);
                last_sequence = 0u;
                last_receive_time_us = 0u;
                timeout_logged = 0;
            }

            if (action == KP_LIFECYCLE_ACTION_STOP_SESSION) {
                printf("[KairoPad][LIFECYCLE] Tracked game closed after %u positive confirmations.\n",
                       (unsigned int)KP_LIFECYCLE_CLOSE_CONFIRMATIONS);
                break;
            }

            if (app_status == KP_TRACKED_APP_UNKNOWN &&
                now_us >= next_unknown_log_us) {
                printf("[KairoPad][LIFECYCLE] App state unknown; keeping payload alive (no stop on API errors).\n");
                next_unknown_log_us = now_us + KP_PAYLOAD_LOG_INTERVAL_US;
            }
            next_app_poll_us = now_us + KP_PAYLOAD_APP_POLL_INTERVAL_US;
        }

        {
            KpOutputState received_state = {0};
            KpOutputState *destination = session_input_blocked
                ? &received_state : &current_state;
            int32_t receive_rc = kp_payload_ipc_receiver_poll(
                destination, &last_sequence, &last_receive_time_us);

            if (session_input_blocked) {
                if (kp_payload_vpad_user_selection_pending() &&
                    receive_rc > 0) {
                    /* During the console-owned account picker, allow only
                     * menu navigation and confirm/back. Normal gameplay input
                     * remains blocked until DEVICE_OWNER_CHANGED is observed. */
                    kp_payload_vpad_filter_user_selection(&received_state,
                                                          &current_state);
                    ++received_packets;
                    timeout_logged = 0;
                    if (received_packets == 1u ||
                        (received_packets % 250u) == 0u) {
                        printf("[KairoPad][USER] Picker input RX=%u buttons=0x%08x LX=%d LY=%d\n",
                               (unsigned int)received_packets,
                               (unsigned int)current_state.buttons,
                               (int)current_state.lx, (int)current_state.ly);
                    }
                } else {
                    /* HOME/Quick Menu remains neutral; while the account
                     * picker is pending, the timeout below also enforces a
                     * fresh state requirement for the filtered controls. */
                    kp_payload_force_neutral(&current_state);
                }
            } else if (receive_rc > 0) {
                ++received_packets;
                timeout_logged = 0;
                if ((received_packets % 250u) == 0u) {
                    printf("[KairoPad][IPC] RX packets=%u seq=%u buttons=0x%08x LX=%d LY=%d RX=%d RY=%d\n",
                           (unsigned int)received_packets,
                           (unsigned int)last_sequence,
                           (unsigned int)current_state.buttons,
                           (int)current_state.lx, (int)current_state.ly,
                           (int)current_state.rx, (int)current_state.ry);
                }
            } else if (receive_rc < 0 && (loop_count % 250u) == 0u) {
                printf("[KairoPad][IPC] Receiver error: %d\n", (int)receive_rc);
            }
        }

        now_us = sceKernelGetProcessTime();
        if ((session_input_blocked &&
             !kp_payload_vpad_user_selection_pending()) ||
            last_receive_time_us == 0u ||
            now_us - last_receive_time_us >= KP_IPC_STATE_TIMEOUT_US) {
            if (!timeout_logged && last_receive_time_us != 0u) {
                printf("[KairoPad][IPC] Input stream timeout after %u us; forcing neutral.\n",
                       (unsigned int)KP_IPC_STATE_TIMEOUT_US);
                timeout_logged = 1;
            }
            kp_payload_force_neutral(&current_state);
        }

        rc = kp_payload_vpad_update(&current_state);
        if (rc != 0) {
            ++insert_errors;
            if (insert_errors <= 5u || (insert_errors % 250u) == 0u) {
                printf("[KairoPad][VPAD] InsertData failed: 0x%08x count=%u\n",
                       (unsigned int)rc, (unsigned int)insert_errors);
            }
        }

        /* rx/ry are the mapped stick deflection for the newest input sample.
         * Hold that absolute report value until the next 100 Hz IPC sample;
         * never integrate/accumulate it again on each 250 Hz output tick. */
        sceKernelUsleep(KP_PAYLOAD_OUTPUT_INTERVAL_US);
    }

    printf("[KairoPad][PAYLOAD] Releasing virtual DS4 and transport.\n");
    if (session_active)
        kp_payload_stop_game_session();
    if (observer_initialized)
        kp_payload_app_observer_shutdown();

    if (lifecycle.phase == KP_LIFECYCLE_STOPPING)
        (void)kp_lifecycle_mark_stopped(&lifecycle);

    printf("[KairoPad][PAYLOAD] Shutdown complete. received_packets=%u insert_errors=%u\n",
           (unsigned int)received_packets, (unsigned int)insert_errors);
    xcp_log_close();
    return 0;
}
