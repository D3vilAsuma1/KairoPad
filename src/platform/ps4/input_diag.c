#include "kairopad/platform/ps4/input_backend.h"
#include "kairopad/platform/ps4/ipc_sender.h"
#include "kairopad/ipc.h"
#include "kairopad/profiles.h"
#include "kairopad/platform/ps4/profile_file.h"

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "kairopad/platform/ps4/log.h"

#define KP_PUBLIC __attribute__((visibility("default")))
#define KP_HIDDEN __attribute__((visibility("hidden")))

KP_PUBLIC const char *g_pluginName = "KairoPad Input Bridge";
KP_PUBLIC const char *g_pluginDesc =
    "KairoPad PS4 Keyboard and Mouse Input Bridge";
KP_PUBLIC const char *g_pluginAuth = "D3vilAsuma";
KP_PUBLIC uint32_t g_pluginVersion = 0x00000103;

static volatile uint32_t g_diag_stop;
static volatile uint32_t g_diag_input_ready;
static int g_diag_thread_created;
static int g_plugin_started;
static int g_ipc_sender_ready;
static OrbisPthread g_diag_thread;
static KpLoadedProfile g_active_profile;

/* GoldHEN/ShellUI toast. The OpenOrbis notification request ABI is 0xC30
 * bytes on PS4; type 0 is NotificationRequest. Keep every field zeroed so
 * the shell never sees uninitialized request metadata. */
_Static_assert(sizeof(OrbisNotificationRequest) == 0xC30u,
               "unexpected OrbisNotificationRequest ABI size");

static void kp_diag_notify(const char *message)
{
    OrbisNotificationRequest request;
    int32_t rc;

    if (message == NULL)
        return;

    memset(&request, 0, sizeof(request));
    request.type = 0; /* OrbisNotificationRequestType::NotificationRequest */
    request.unk3 = 0;
    request.useIconImageUri = 1;
    request.targetId = -1;
    (void)snprintf(request.message, sizeof(request.message), "%s", message);
    (void)snprintf(request.iconUri, sizeof(request.iconUri),
                   "%s", "cxml://psnotification/tex_icon_system");

    rc = sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
    final_printf("[KairoPad][NOTIFY] sceKernelSendNotificationRequest rc=0x%08x\n",
           (unsigned int)rc);
}

static int kp_diag_mapping_digital_equal(const KpOutputState *a,
                                          const KpOutputState *b)
{
    return a->buttons == b->buttons &&
           a->lx == b->lx && a->ly == b->ly &&
           a->l2 == b->l2 && a->r2 == b->r2;
}

static void kp_diag_print_mapping_digital(const KpOutputState *mapped)
{
    final_printf("[KairoPad][MAP] logical_buttons=0x%08x LX=%d LY=%d L2=%u R2=%u\n",
           (unsigned int)mapped->buttons,
           (int)mapped->lx,
           (int)mapped->ly,
           (unsigned int)mapped->l2,
           (unsigned int)mapped->r2);
}

static void kp_diag_print_status(const KpPs4InputStatus *s)
{
    if (s == NULL)
        return;

    final_printf("[KairoPad][InputDiag] User: id=%d service_rc=0x%08x\n",
           s->user_id, (unsigned int)s->user_service_rc);

    final_printf("[KairoPad][InputDiag][Mouse] open=%u connected=%u "
           "handle=%d init_rc=0x%08x thread_rc=0x%08x "
           "records=%u errors=%u last_read=%d\n",
           (unsigned int)s->mouse_open,
           (unsigned int)s->mouse_connected,
           s->mouse_handle,
           (unsigned int)s->mouse_init_rc,
           (unsigned int)s->mouse_thread_rc,
           (unsigned int)s->mouse_records,
           (unsigned int)s->mouse_read_errors,
           s->mouse_last_read_rc);

    final_printf("[KairoPad][InputDiag][Keyboard] open=%u connected=%u stale=%u "
           "sysmodule_rc=0x%08x module=%d init_rc=0x%08x handle=%d "
           "thread_rc=0x%08x reads=%u errors=%u last_read=0x%08x "
           "modifiers=0x%08x\n",
           (unsigned int)s->keyboard_open,
           (unsigned int)s->keyboard_connected,
           (unsigned int)s->keyboard_stale,
           (unsigned int)s->keyboard_sysmodule_rc,
           s->keyboard_module_rc,
           (unsigned int)s->keyboard_init_rc,
           s->keyboard_handle,
           (unsigned int)s->keyboard_thread_rc,
           (unsigned int)s->keyboard_reads,
           (unsigned int)s->keyboard_read_errors,
           (unsigned int)s->keyboard_last_read_rc,
           (unsigned int)s->keyboard_raw_modifiers);
}

static void *kp_diag_worker(void *arg)
{
    KpInputSnapshot current;
    KpInputSnapshot previous;
    KpPs4InputStatus status;
    KpOutputState mapped;
    KpOutputState previous_mapped;

    uint32_t ticks = 0;
    uint32_t ipc_send_packets = 0u;
    uint32_t ipc_send_errors = 0u;
    uint32_t input_poll_errors = 0u;
    uint64_t last_loop_start_us = 0u;
    uint64_t max_loop_gap_us = 0u;
    uint64_t next_health_log_us = 0u;
    int64_t accumulated_x = 0;
    int64_t accumulated_y = 0;
    int64_t accumulated_wheel = 0;
    int64_t mapped_rx_accumulated = 0;
    int64_t mapped_ry_accumulated = 0;
    uint32_t mapped_aim_samples = 0;
    int mapping_error_reported = 0;

    (void)arg;
    memset(&previous, 0, sizeof(previous));
    memset(&previous_mapped, 0, sizeof(previous_mapped));

    final_printf("[KairoPad][MappingDiag] Monitor thread created; waiting for input backend.\n");

    while (__atomic_load_n(&g_diag_input_ready, __ATOMIC_ACQUIRE) == 0u &&
           __atomic_load_n(&g_diag_stop, __ATOMIC_ACQUIRE) == 0u) {
        sceKernelUsleep(10000u);
    }

    if (__atomic_load_n(&g_diag_stop, __ATOMIC_ACQUIRE) != 0u)
        return NULL;

    final_printf("[KairoPad][MappingDiag] Monitor started (100 Hz).\n");

    while (__atomic_load_n(&g_diag_stop, __ATOMIC_ACQUIRE) == 0) {
        uint64_t loop_start_us = sceKernelGetProcessTime();
        int32_t rc;

        if (last_loop_start_us != 0u && loop_start_us >= last_loop_start_us) {
            uint64_t gap_us = loop_start_us - last_loop_start_us;
            if (gap_us > max_loop_gap_us)
                max_loop_gap_us = gap_us;
        }
        last_loop_start_us = loop_start_us;

        if (next_health_log_us == 0u)
            next_health_log_us = loop_start_us + 1000000u;
        else if (loop_start_us >= next_health_log_us) {
            final_printf("[KairoPad][IPC][HEALTH] TX=%u TX_errors=%u poll_errors=%u max_loop_gap_us=%llu\n",
                   (unsigned int)ipc_send_packets,
                   (unsigned int)ipc_send_errors,
                   (unsigned int)input_poll_errors,
                   (unsigned long long)max_loop_gap_us);
            max_loop_gap_us = 0u;
            next_health_log_us = loop_start_us + 1000000u;
        }

        rc = kp_ps4_input_poll(&current, &status);
        if (rc == 0) {
            uint16_t usage;
            KpProfileResult map_rc;

            /* Map every normalized 100 Hz input snapshot through profile data. */
            map_rc = kp_mapper_map(&current, &g_active_profile.profile, &mapped);
            if (map_rc != KP_PROFILE_OK) {
                if (!mapping_error_reported) {
                    final_printf("[KairoPad][MAP] profile mapping failed: %d\n",
                           (int)map_rc);
                    mapping_error_reported = 1;
                }
                memset(&mapped, 0, sizeof(mapped));
            }

            if (!kp_diag_mapping_digital_equal(&mapped, &previous_mapped))
                kp_diag_print_mapping_digital(&mapped);

            previous_mapped = mapped;

            /* Send the current mapped sample to the manually-started system
             * payload. rx/ry are one-snapshot impulses, not persistent axes. */
            if (g_ipc_sender_ready) {
                int32_t send_rc = kp_ps4_ipc_sender_send(&mapped);
                if (send_rc == 0) {
                    ++ipc_send_packets;
                    /* One line immediately proves that the PRX sender is
                     * producing valid KPAD-v1 datagrams. Then report every
                     * 250 packets (2.5 seconds at the 100 Hz mapping rate). */
                    if (ipc_send_packets == 1u ||
                        (ipc_send_packets % 250u) == 0u) {
                        final_printf("[KairoPad][IPC] UDP TX packets=%u destination=127.0.0.1:%u\n",
                               (unsigned int)ipc_send_packets,
                               (unsigned int)KP_IPC_PORT);
                    }
                } else {
                    ++ipc_send_errors;
                    if (ipc_send_errors <= 3u ||
                        (ipc_send_errors % 100u) == 0u) {
                        final_printf("[KairoPad][IPC] UDP send failed: %d count=%u\n",
                               (int)send_rc, (unsigned int)ipc_send_errors);
                    }
                }
            }

            /* Aggregate mouse movement for compact diagnostics only. */
            if (mapped.rx != 0 || mapped.ry != 0) {
                mapped_rx_accumulated += mapped.rx;
                mapped_ry_accumulated += mapped.ry;
                ++mapped_aim_samples;
            }

            /* Report key transitions, not every repeated key-down event. */
            for (usage = 1; usage < KP_HID_USAGE_COUNT; ++usage) {
                int was_down = kp_input_key_down(&previous, usage);
                int is_down = kp_input_key_down(&current, usage);

                if (was_down != is_down) {
                    final_printf("[KairoPad][KEY] HID=0x%02X %s\n",
                           (unsigned int)usage,
                           is_down ? "DOWN" : "UP");
                }
            }

            if (current.mouse_buttons != previous.mouse_buttons) {
                final_printf("[KairoPad][MOUSE] buttons=0x%04X\n",
                       (unsigned int)current.mouse_buttons);
            }

            accumulated_x += current.mouse_dx;
            accumulated_y += current.mouse_dy;
            accumulated_wheel += current.wheel_y;

            previous = current;
            ++ticks;

            /* Aggregate mouse movement over 100 ms to limit log traffic. */
            if ((ticks % 10u) == 0u) {
                if (accumulated_x != 0 ||
                    accumulated_y != 0 ||
                    accumulated_wheel != 0) {
                    final_printf("[KairoPad][MOUSE] dx=%lld dy=%lld wheel=%lld\n",
                           (long long)accumulated_x,
                           (long long)accumulated_y,
                           (long long)accumulated_wheel);
                }

                accumulated_x = 0;
                accumulated_y = 0;
                accumulated_wheel = 0;

                if (mapped_aim_samples != 0u) {
                    final_printf("[KairoPad][MAP][AIM] right_stick_sample_sum_x=%lld "
                           "right_stick_sample_sum_y=%lld samples=%u\n",
                           (long long)mapped_rx_accumulated,
                           (long long)mapped_ry_accumulated,
                           (unsigned int)mapped_aim_samples);
                }

                mapped_rx_accumulated = 0;
                mapped_ry_accumulated = 0;
                mapped_aim_samples = 0;
            }

            /* Device and worker counters once per second. */
            if ((ticks % 100u) == 0u)
                kp_diag_print_status(&status);
        } else {
            ++input_poll_errors;
            if (input_poll_errors <= 3u || (input_poll_errors % 100u) == 0u) {
                final_printf("[KairoPad][InputDiag] input poll failed: %d count=%u\n",
                       (int)rc, (unsigned int)input_poll_errors);
            }
            /* Keep the IPC heartbeat alive with a neutral report on a poll
             * error; otherwise the payload mistakes a transient backend error
             * for a dead controller stream and forces its own timeout. */
            if (g_ipc_sender_ready) {
                KpOutputState neutral = {0};
                int32_t send_rc = kp_ps4_ipc_sender_send(&neutral);
                if (send_rc == 0)
                    ++ipc_send_packets;
                else
                    ++ipc_send_errors;
            }
        }

        sceKernelUsleep(10000u);
    }

    final_printf("[KairoPad][MappingDiag] Monitor stopped.\n");
    return NULL;
}

static int32_t kp_diag_stop(void)
{
    int32_t rc;

    if (!g_plugin_started && !g_diag_thread_created)
        return 0;

    __atomic_store_n(&g_diag_input_ready, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_diag_stop, 1u, __ATOMIC_RELEASE);

    if (g_diag_thread_created) {
        rc = scePthreadJoin(g_diag_thread, NULL);
        if (rc != 0) {
            final_printf("[KairoPad][MappingDiag] Monitor join failed: 0x%08x\n",
                   (unsigned int)rc);
            return rc;
        }

        g_diag_thread_created = 0;
    }

    /*
     * The backend joins its input workers before closing their handles.
     * Input worker joins must complete before its handles are closed.
     * Never unload the PRX while one of its workers is still executing.
     */
    kp_ps4_ipc_sender_close();
    g_ipc_sender_ready = 0;

    rc = kp_ps4_input_shutdown();
    if (rc != 0) {
        final_printf("[KairoPad][MappingDiag] Backend shutdown failed: 0x%08x\n",
               (unsigned int)rc);
        return rc;
    }

    g_plugin_started = 0;
    final_printf("[KairoPad][MappingDiag] Shutdown completed.\n");
    return 0;
}

int32_t KP_PUBLIC plugin_load(int32_t argc, const char *argv[])
{
    KpPs4InputStatus status;
    int32_t rc;

    (void)argc;
    (void)argv;

    if (g_plugin_started)
        return 0;

    g_plugin_started = 1;
    __atomic_store_n(&g_diag_stop, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_diag_input_ready, 0u, __ATOMIC_RELEASE);

    rc = kp_ps4_profile_load_default(&g_active_profile);
    if (rc != 0) {
        /* Last-resort guard: profile loading must never disable input. */
        memset(&g_active_profile, 0, sizeof(g_active_profile));
        g_active_profile.profile = KP_PROFILE_WARZONE_QWERTZ;
        g_active_profile.source = KP_PROFILE_SOURCE_BUILTIN;
        final_printf("[KairoPad][PROFILE] Adapter initialization failed; using compiled Warzone fallback.\n");
    }

    final_printf("[KairoPad][MappingDiag] Starting version 1.02.\n");
    final_printf("[KairoPad][MappingDiag] Profile: %s (%s), mouse_sensitivity_q8=%u, "
           "invert_y=%u, normalize_diagonal=%u, source=%u\n",
           g_active_profile.profile.id,
           g_active_profile.profile.display_name,
           (unsigned int)g_active_profile.profile.mouse_sensitivity_q8,
           (unsigned int)g_active_profile.profile.invert_mouse_y,
           (unsigned int)g_active_profile.profile.normalize_diagonal,
           (unsigned int)g_active_profile.source);

    /*
     * Create the monitor before starting backend workers. This ensures that
     * a monitor-thread creation failure cannot leave a blocking IME worker
     * behind during the plugin_load error path.
     */
    rc = scePthreadCreate(&g_diag_thread, NULL, kp_diag_worker, NULL,
                          "KairoPadDiag");

    if (rc != 0) {
        final_printf("[KairoPad][MappingDiag] Monitor creation failed: 0x%08x\n",
               (unsigned int)rc);
        g_plugin_started = 0;
        return rc;
    }

    g_diag_thread_created = 1;

    rc = kp_ps4_input_init(&status);
    kp_diag_print_status(&status);

    if (rc != 0) {
        final_printf("[KairoPad][MappingDiag] Input initialization failed: 0x%08x\n",
               (unsigned int)rc);
        kp_diag_notify("KairoPad could not initialize.\nCheck the plugin log.");
        /* No input workers are started when init returns an error. */
        (void)kp_diag_stop();
        return rc;
    }

    rc = kp_ps4_ipc_sender_open();
    if (rc == 0) {
        g_ipc_sender_ready = 1;
        final_printf("[KairoPad][IPC] UDP sender active at 127.0.0.1:%u; payload must be started manually.\n",
               (unsigned int)KP_IPC_PORT);
    } else {
        g_ipc_sender_ready = 0;
        final_printf("[KairoPad][IPC] UDP sender unavailable: %d; input diagnostics remain active.\n",
               (int)rc);
    }

    __atomic_store_n(&g_diag_input_ready, 1u, __ATOMIC_RELEASE);

    if (g_ipc_sender_ready) {
        kp_diag_notify("KairoPad loaded successfully!\nKeyboard and mouse bridge is ready.");
    } else {
        kp_diag_notify("KairoPad loaded with a warning.\nUDP input sender is unavailable.");
    }

    final_printf("[KairoPad][MappingDiag] Input mapping and IPC bridge active.\n");
    return 0;
}

int32_t KP_PUBLIC plugin_unload(int32_t argc, const char *argv[])
{
    (void)argc;
    (void)argv;

    final_printf("[KairoPad][MappingDiag] plugin_unload called.\n");
    return kp_diag_stop();
}

int32_t KP_HIDDEN module_start(size_t argc, const void *args)
{
    (void)argc;
    (void)args;
    return 0;
}

int32_t KP_HIDDEN module_stop(size_t argc, const void *args)
{
    (void)argc;
    (void)args;

    final_printf("[KairoPad][MappingDiag] module_stop called.\n");
    return kp_diag_stop();
}
