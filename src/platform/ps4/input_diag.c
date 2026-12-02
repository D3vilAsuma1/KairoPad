#include "kairopad/platform/ps4/input_backend.h"

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KP_PUBLIC __attribute__((visibility("default")))
#define KP_HIDDEN __attribute__((visibility("hidden")))

KP_PUBLIC const char *g_pluginName = "KairoPad InputDiag";
KP_PUBLIC const char *g_pluginDesc =
    "KairoPad PlayStation 4 Keyboard and Mouse Diagnostics";
KP_PUBLIC const char *g_pluginAuth = "D3vilAsuma";
KP_PUBLIC uint32_t g_pluginVersion = 0x00000100;

static volatile uint32_t g_diag_stop;
static volatile uint32_t g_diag_input_ready;
static int g_diag_thread_created;
static int g_plugin_started;
static OrbisPthread g_diag_thread;

static void kp_diag_print_status(const KpPs4InputStatus *s)
{
    if (s == NULL)
        return;

    printf("[KairoPad][InputDiag] User: id=%d service_rc=0x%08x\n",
           s->user_id, (unsigned int)s->user_service_rc);

    printf("[KairoPad][InputDiag][Mouse] open=%u connected=%u "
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

    printf("[KairoPad][InputDiag][IME] open=%u connected=%u stale=%u "
           "module=%d open_rc=0x%08x thread_rc=0x%08x "
           "events=%u updates=%u update_rc=0x%08x modifiers=0x%08x\n",
           (unsigned int)s->keyboard_open,
           (unsigned int)s->keyboard_connected,
           (unsigned int)s->keyboard_stale,
           s->ime_module_rc,
           (unsigned int)s->ime_open_rc,
           (unsigned int)s->ime_thread_rc,
           (unsigned int)s->ime_events,
           (unsigned int)s->ime_update_calls,
           (unsigned int)s->ime_last_update_rc,
           (unsigned int)s->ime_raw_modifiers);
}

static void *kp_diag_worker(void *arg)
{
    KpInputSnapshot current;
    KpInputSnapshot previous;
    KpPs4InputStatus status;

    uint32_t ticks = 0;
    int64_t accumulated_x = 0;
    int64_t accumulated_y = 0;
    int64_t accumulated_wheel = 0;

    (void)arg;
    memset(&previous, 0, sizeof(previous));

    printf("[KairoPad][InputDiag] Monitor thread created; waiting for input backend.\n");

    while (__atomic_load_n(&g_diag_input_ready, __ATOMIC_ACQUIRE) == 0u &&
           __atomic_load_n(&g_diag_stop, __ATOMIC_ACQUIRE) == 0u) {
        sceKernelUsleep(10000u);
    }

    if (__atomic_load_n(&g_diag_stop, __ATOMIC_ACQUIRE) != 0u)
        return NULL;

    printf("[KairoPad][InputDiag] Monitor started (100 Hz).\n");

    while (__atomic_load_n(&g_diag_stop, __ATOMIC_ACQUIRE) == 0) {
        int32_t rc = kp_ps4_input_poll(&current, &status);

        if (rc == 0) {
            uint16_t usage;

            /* Report key transitions, not every repeated key-down event. */
            for (usage = 1; usage < KP_HID_USAGE_COUNT; ++usage) {
                int was_down = kp_input_key_down(&previous, usage);
                int is_down = kp_input_key_down(&current, usage);

                if (was_down != is_down) {
                    printf("[KairoPad][KEY] HID=0x%02X %s\n",
                           (unsigned int)usage,
                           is_down ? "DOWN" : "UP");
                }
            }

            if (current.mouse_buttons != previous.mouse_buttons) {
                printf("[KairoPad][MOUSE] buttons=0x%04X\n",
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
                    printf("[KairoPad][MOUSE] dx=%lld dy=%lld wheel=%lld\n",
                           (long long)accumulated_x,
                           (long long)accumulated_y,
                           (long long)accumulated_wheel);
                }

                accumulated_x = 0;
                accumulated_y = 0;
                accumulated_wheel = 0;
            }

            /* Device and worker counters once per second. */
            if ((ticks % 100u) == 0u)
                kp_diag_print_status(&status);
        }

        sceKernelUsleep(10000u);
    }

    printf("[KairoPad][InputDiag] Monitor stopped.\n");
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
            printf("[KairoPad][InputDiag] Monitor join failed: 0x%08x\n",
                   (unsigned int)rc);
            return rc;
        }

        g_diag_thread_created = 0;
    }

    /*
     * The backend joins its input workers before closing their handles.
     * sceImeUpdate can block, so this call may wait indefinitely.
     * Never unload the PRX while one of its workers is still executing.
     */
    rc = kp_ps4_input_shutdown();
    if (rc != 0) {
        printf("[KairoPad][InputDiag] Backend shutdown failed: 0x%08x\n",
               (unsigned int)rc);
        return rc;
    }

    g_plugin_started = 0;
    printf("[KairoPad][InputDiag] Shutdown completed.\n");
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

    printf("[KairoPad][InputDiag] Starting version 1.00.\n");

    /*
     * Create the monitor before starting backend workers. This ensures that
     * a monitor-thread creation failure cannot leave a blocking IME worker
     * behind during the plugin_load error path.
     */
    rc = scePthreadCreate(&g_diag_thread, NULL, kp_diag_worker, NULL,
                          "KairoPadDiag");

    if (rc != 0) {
        printf("[KairoPad][InputDiag] Monitor creation failed: 0x%08x\n",
               (unsigned int)rc);
        g_plugin_started = 0;
        return rc;
    }

    g_diag_thread_created = 1;

    rc = kp_ps4_input_init(&status);
    kp_diag_print_status(&status);

    if (rc != 0) {
        printf("[KairoPad][InputDiag] Input initialization failed: 0x%08x\n",
               (unsigned int)rc);
        /* No input workers are started when init returns an error. */
        (void)kp_diag_stop();
        return rc;
    }

    __atomic_store_n(&g_diag_input_ready, 1u, __ATOMIC_RELEASE);

    printf("[KairoPad][InputDiag] Input diagnostics active.\n");
    return 0;
}

int32_t KP_PUBLIC plugin_unload(int32_t argc, const char *argv[])
{
    (void)argc;
    (void)argv;

    printf("[KairoPad][InputDiag] plugin_unload called.\n");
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

    printf("[KairoPad][InputDiag] module_stop called.\n");
    return kp_diag_stop();
}
