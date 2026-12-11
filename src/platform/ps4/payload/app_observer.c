#include "kairopad/platform/ps4/payload/app_observer.h"

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KP_FOCUS_STATUS_WORDS 3u
#define KP_FOCUS_GUARD_WORDS  2u
#define KP_FOCUS_GUARD_VALUE  0xC0DEC0DEu
#define KP_FOCUS_SENTINEL     0xA5A5A5A5u

/* These two SystemService functions were resolved and exercised on the
 * project's PS4 Slim / FW 14.00 by Safe Observer v6/v7. No private LNC or
 * UserService initialization is required for focus-aware app observation. */
typedef int32_t (*KpSystemGetBigAppIdFn)(void);
typedef int32_t (*KpSystemGetFocusedAppStatusFn)(void *status_out);

typedef struct KpFocusStatusGuarded {
    uint32_t before[KP_FOCUS_GUARD_WORDS];
    uint32_t words[KP_FOCUS_STATUS_WORDS];
    uint32_t after[KP_FOCUS_GUARD_WORDS];
} KpFocusStatusGuarded;

_Static_assert(offsetof(KpFocusStatusGuarded, words) == 8u,
               "focused-status output must start after 8-byte guard");
_Static_assert(offsetof(KpFocusStatusGuarded, after) == 20u,
               "focused-status output must occupy exactly 12 bytes");

static int32_t g_system_service_module = -1;
static KpSystemGetBigAppIdFn g_get_big_app_id;
static KpSystemGetFocusedAppStatusFn g_get_focused_app_status;
static int g_observer_ready;

static int32_t kp_observer_load_system_service(void)
{
    int32_t handle;

    handle = (int32_t)sceKernelLoadStartModule(
        "/system/common/lib/libSceSystemService.sprx",
        0, NULL, 0, NULL, NULL);
    printf("[KairoPad][LIFECYCLE] load SystemService handle=0x%08x (%d)\n",
           (unsigned int)handle, (int)handle);
    if (handle > 0)
        return handle;

    handle = (int32_t)sceKernelLoadStartModule(
        "libSceSystemService.sprx", 0, NULL, 0, NULL, NULL);
    printf("[KairoPad][LIFECYCLE] load SystemService fallback handle=0x%08x (%d)\n",
           (unsigned int)handle, (int)handle);
    return handle;
}

static int32_t kp_observer_resolve(int32_t module, const char *name,
                                   void **address)
{
    int32_t rc;

    if (module <= 0 || name == NULL || address == NULL)
        return -1;

    *address = NULL;
    rc = (int32_t)sceKernelDlsym(module, name, address);
    printf("[KairoPad][LIFECYCLE] dlsym %s rc=0x%08x address=%p\n",
           name, (unsigned int)rc, *address);
    if (rc != 0 || *address == NULL)
        return rc != 0 ? rc : -1;
    return 0;
}

static void kp_focus_status_guard_init(KpFocusStatusGuarded *guarded)
{
    size_t i;

    for (i = 0u; i < KP_FOCUS_GUARD_WORDS; ++i) {
        guarded->before[i] = KP_FOCUS_GUARD_VALUE;
        guarded->after[i] = KP_FOCUS_GUARD_VALUE;
    }
    for (i = 0u; i < KP_FOCUS_STATUS_WORDS; ++i)
        guarded->words[i] = KP_FOCUS_SENTINEL;
}

static int kp_focus_status_guards_ok(const KpFocusStatusGuarded *guarded)
{
    size_t i;

    for (i = 0u; i < KP_FOCUS_GUARD_WORDS; ++i) {
        if (guarded->before[i] != KP_FOCUS_GUARD_VALUE ||
            guarded->after[i] != KP_FOCUS_GUARD_VALUE)
            return 0;
    }
    return 1;
}

static int32_t kp_observer_read_system_focus(
    KpSystemFocusObservation *observation)
{
    KpFocusStatusGuarded guarded;
    int32_t big_app_result;
    int32_t rc;

    if (observation == NULL || g_get_big_app_id == NULL ||
        g_get_focused_app_status == NULL)
        return -1;

    memset(observation, 0, sizeof(*observation));
    observation->big_app_id = KP_LIFECYCLE_NO_APP_ID;

    big_app_result = g_get_big_app_id();
    if (big_app_result == -1) {
        observation->big_app_id = KP_LIFECYCLE_NO_APP_ID;
    } else if (big_app_result < 0 ||
               !kp_lifecycle_is_big_app_id((uint32_t)big_app_result)) {
        printf("[KairoPad][LIFECYCLE] GetAppIdOfBigApp returned unexpected value: 0x%08x\n",
               (unsigned int)big_app_result);
        return -1;
    } else {
        observation->big_app_id = (uint32_t)big_app_result;
    }
    observation->big_app_query_ok = 1u;

    kp_focus_status_guard_init(&guarded);
    rc = g_get_focused_app_status((void *)guarded.words);
    if (rc != 0) {
        printf("[KairoPad][LIFECYCLE] GetAppFocusedAppStatus failed: rc=0x%08x\n",
               (unsigned int)rc);
        return rc;
    }
    if (!kp_focus_status_guards_ok(&guarded)) {
        printf("[KairoPad][LIFECYCLE] GetAppFocusedAppStatus guard check failed.\n");
        return -1;
    }

    /* v6/v7 established word 0 as the focused app ID on FW 14.00. The other
     * two words deliberately remain uninterpreted. */
    observation->focused_app_id = guarded.words[0];
    observation->focus_query_ok = 1u;
    return 0;
}

int32_t kp_payload_app_observer_init(void)
{
    void *address = NULL;
    int32_t rc;

    if (g_observer_ready)
        return 0;

    g_system_service_module = kp_observer_load_system_service();
    if (g_system_service_module <= 0)
        return g_system_service_module;

    rc = kp_observer_resolve(g_system_service_module,
                             "sceSystemServiceGetAppIdOfBigApp", &address);
    if (rc != 0)
        goto fail;
    g_get_big_app_id = (KpSystemGetBigAppIdFn)address;

    address = NULL;
    rc = kp_observer_resolve(g_system_service_module,
                             "sceSystemServiceGetAppFocusedAppStatus",
                             &address);
    if (rc != 0)
        goto fail;
    g_get_focused_app_status = (KpSystemGetFocusedAppStatusFn)address;

    g_observer_ready = 1;
    printf("[KairoPad][LIFECYCLE] SystemService focus observer ready. App presence=GetAppIdOfBigApp; focus=GetAppFocusedAppStatus word0. LNC/UserService are not required.\n");
    return 0;

fail:
    g_get_big_app_id = NULL;
    g_get_focused_app_status = NULL;
    g_observer_ready = 0;
    return rc;
}

KpTrackedAppStatus kp_payload_app_observer_find_big_app(uint32_t *app_id)
{
    KpSystemFocusObservation observation;
    KpSystemFocusState state;
    int32_t rc;

    if (!g_observer_ready || app_id == NULL)
        return KP_TRACKED_APP_UNKNOWN;

    *app_id = KP_LIFECYCLE_NO_APP_ID;
    rc = kp_observer_read_system_focus(&observation);
    if (rc != 0)
        return KP_TRACKED_APP_UNKNOWN;

    state = kp_lifecycle_classify_system_focus(&observation);
    if (state == KP_GAME_FOCUSED) {
        *app_id = observation.big_app_id;
        return KP_TRACKED_APP_RUNNING;
    }
    if (state == KP_SYSTEM_UI_FOCUSED) {
        *app_id = observation.big_app_id;
        return KP_TRACKED_APP_SYSTEM_UI_FOCUSED;
    }

    return KP_TRACKED_APP_UNKNOWN;
}

KpTrackedAppStatus kp_payload_app_observer_query_tracked(
    uint32_t tracked_app_id)
{
    KpSystemFocusObservation observation;
    int32_t rc;

    if (!g_observer_ready || !kp_lifecycle_is_big_app_id(tracked_app_id))
        return KP_TRACKED_APP_UNKNOWN;

    rc = kp_observer_read_system_focus(&observation);
    if (rc != 0)
        return KP_TRACKED_APP_UNKNOWN;

    return kp_lifecycle_classify_tracked_focus(tracked_app_id, &observation);
}

void kp_payload_app_observer_shutdown(void)
{
    /* Keep SystemService loaded; it is a shared system module. This observer
     * owns no UserService/LNC initialization and has nothing to terminate. */
    g_observer_ready = 0;
    g_system_service_module = -1;
    g_get_big_app_id = NULL;
    g_get_focused_app_status = NULL;
}
