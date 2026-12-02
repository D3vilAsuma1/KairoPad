/*
 * KairoPad PS4 input backend.
 *
 * Migration source: the working, device-only parts of D3vilPS4/src/input/input.c.
 * The detour, memory-protection, kernel-fingerprinting and native libSceKeyboard
 * diagnostic paths are intentionally not included here.
 *
 * The IME event ABI below is a community-reconstructed layout that was tested
 * by the D3vilPS4 prototype on PS4 FW 14.00 / GoldHEN 2.4b18.14. It is not a
 * Sony-published ABI. Keep the size/offset assertions and re-validate on other
 * firmware versions before claiming support.
 */
#include "kairopad/platform/ps4/input_backend.h"

#include <Common.h>
#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KP_PS4_IME_SYSMODULE_ID       0x0095u
#define KP_PS4_MOUSE_POLL_US          5000u
#define KP_PS4_IME_POLL_US            10000u
#define KP_PS4_STALE_POLLS            25u
#define KP_PS4_MOUSE_BUTTON_MASK      0x07u
#define KP_PS4_USER_ALREADY_INITIALIZED 0x80960003u

/* D3vilPS4-validated libSceMouse read record (40 bytes). */
typedef struct KpPs4MouseData {
    uint64_t timestamp;
    uint8_t connected;
    uint8_t padding[3];
    uint32_t buttons;
    int32_t x;
    int32_t y;
    int32_t wheel;
    int32_t tilt;
    uint8_t reserved[8];
} KpPs4MouseData;

_Static_assert(sizeof(KpPs4MouseData) == 40, "PS4 mouse record size mismatch");
_Static_assert(offsetof(KpPs4MouseData, connected) == 0x08, "mouse connected offset mismatch");
_Static_assert(offsetof(KpPs4MouseData, buttons) == 0x0C, "mouse buttons offset mismatch");
_Static_assert(offsetof(KpPs4MouseData, x) == 0x10, "mouse X offset mismatch");
_Static_assert(offsetof(KpPs4MouseData, y) == 0x14, "mouse Y offset mismatch");
_Static_assert(offsetof(KpPs4MouseData, wheel) == 0x18, "mouse wheel offset mismatch");

/* Reconstructed libSceIme event ABI copied from the tested D3vilPS4 path. */
typedef struct KpImeEvent KpImeEvent;
typedef void (*KpImeEventHandler)(void *arg, const KpImeEvent *event);

typedef struct KpImeKeyboardParam {
    uint32_t option;
    int8_t reserved1[4];
    void *arg;
    KpImeEventHandler handler;
    int8_t reserved2[8];
} KpImeKeyboardParam;

typedef struct KpImeKeycodeData {
    uint16_t keycode;
    uint16_t character;
    uint32_t status;
    uint8_t reserved[56];
} KpImeKeycodeData;

typedef union KpImeEventParam {
    uint64_t alignment;
    KpImeKeycodeData keycode;
    uint8_t reserved[64];
} KpImeEventParam;

struct KpImeEvent {
    uint32_t id;
    KpImeEventParam param;
};

_Static_assert(sizeof(KpImeKeyboardParam) == 32, "IME keyboard parameter size mismatch");
_Static_assert(offsetof(KpImeKeyboardParam, arg) == 8, "IME keyboard arg offset mismatch");
_Static_assert(offsetof(KpImeKeyboardParam, handler) == 16, "IME keyboard handler offset mismatch");
_Static_assert(sizeof(KpImeEventParam) == 64, "IME event payload size mismatch");
_Static_assert(offsetof(KpImeEvent, param) == 8, "IME event payload offset mismatch");
_Static_assert(sizeof(KpImeEvent) == 72, "IME event size mismatch");

/* Dynamic system-module entry points. Signatures match the D3vilPS4 test. */
typedef int32_t (*KpUserInitFn)(void *);
typedef int32_t (*KpUserInitialFn)(int32_t *);
typedef int32_t (*KpUserTerminateFn)(void);
typedef int32_t (*KpUserLoginListFn)(void *);

typedef int32_t (*KpMouseInitFn)(void);
typedef int32_t (*KpMouseOpenFn)(int32_t, int32_t, int32_t, void *);
typedef int32_t (*KpMouseReadFn)(int32_t, KpPs4MouseData *, int32_t);
typedef int32_t (*KpMouseCloseFn)(int32_t);

typedef int32_t (*KpImeOpenFn)(int32_t, const KpImeKeyboardParam *);
typedef int32_t (*KpImeUpdateFn)(KpImeEventHandler);
typedef void (*KpImeCloseFn)(int32_t);

typedef struct KpUserLoginList {
    int32_t user_id[4];
} KpUserLoginList;

static int g_initialized;
static int32_t g_user_id = -1;
static int g_user_service_owned;
static KpUserTerminateFn g_user_terminate;

static int32_t g_user_module = -1;
static int32_t g_mouse_module = -1;
static int32_t g_ime_module = -1;
static int32_t g_mouse_handle = -1;

static KpMouseReadFn g_mouse_read;
static KpMouseCloseFn g_mouse_close;
static KpImeOpenFn g_ime_open;
static KpImeUpdateFn g_ime_update;
static KpImeCloseFn g_ime_close;
static int g_ime_opened;

static OrbisPthread g_mouse_thread;
static OrbisPthread g_ime_thread;
static int g_mouse_thread_created;
static int g_ime_thread_created;
static int g_mouse_thread_stop = 1;
static int g_ime_thread_stop = 1;

static uint64_t g_key_bits[KP_KEY_WORD_COUNT];
static uint32_t g_mouse_buttons;
static int32_t g_mouse_pending_x;
static int32_t g_mouse_pending_y;
static int32_t g_mouse_pending_wheel;
static uint32_t g_keyboard_connected;
static uint32_t g_mouse_connected;
static uint32_t g_ime_raw_modifiers;
static uint32_t g_ime_event_count;
static uint32_t g_ime_update_sequence;
static uint32_t g_mouse_record_count;
static uint32_t g_mouse_read_error_count;
static int32_t g_mouse_last_read_rc;
static int32_t g_ime_last_update_rc;
static uint32_t g_ime_stale;
static uint32_t g_ime_last_seen_sequence;
static uint32_t g_ime_stale_polls;

static KpPs4InputStatus g_status;

static void kp_atomic_add_saturating(int32_t *target, int32_t delta)
{
    int32_t old_value = __atomic_load_n(target, __ATOMIC_RELAXED);

    for (;;) {
        int64_t sum = (int64_t)old_value + (int64_t)delta;
        int32_t new_value;

        if (sum > INT32_MAX) new_value = INT32_MAX;
        else if (sum < INT32_MIN) new_value = INT32_MIN;
        else new_value = (int32_t)sum;

        if (__atomic_compare_exchange_n(target, &old_value, new_value, 0,
                                        __ATOMIC_ACQ_REL, __ATOMIC_RELAXED))
            return;
    }
}

static void kp_clear_keys(void)
{
    uint32_t i;
    for (i = 0; i < KP_KEY_WORD_COUNT; ++i)
        __atomic_store_n(&g_key_bits[i], 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_ime_raw_modifiers, 0u, __ATOMIC_RELEASE);
}

static int32_t kp_try_load_sprx(const char *path)
{
    int32_t start_result = 0;
    return (int32_t)sceKernelLoadStartModule(path, 0, NULL, 0, NULL,
                                             (void *)&start_result);
}

static int32_t kp_load_sprx(const char *filename)
{
    char path[260];
    const char *sandbox;
    int32_t handle;

    if (filename == NULL || filename[0] == '\0')
        return -1;

    sandbox = sceKernelGetFsSandboxRandomWord();
    if (sandbox != NULL && sandbox[0] != '\0') {
        (void)snprintf(path, sizeof(path), "/%s/common/lib/%s", sandbox, filename);
        handle = kp_try_load_sprx(path);
        if (handle >= 0) return handle;

        (void)snprintf(path, sizeof(path), "/%s/priv/lib/%s", sandbox, filename);
        handle = kp_try_load_sprx(path);
        if (handle >= 0) return handle;
    }

    (void)snprintf(path, sizeof(path), "/system/common/lib/%s", filename);
    return kp_try_load_sprx(path);
}

static int32_t kp_resolve(int32_t module, const char *name, void **address)
{
    int32_t rc;
    if (module < 0 || name == NULL || address == NULL)
        return -1;
    *address = NULL;
    rc = sceKernelDlsym(module, name, address);
    if (rc != 0 || *address == NULL)
        return rc != 0 ? rc : -1;
    return 0;
}

static int32_t kp_get_initial_user(int32_t *user_id)
{
    KpUserInitFn initialize = NULL;
    KpUserInitialFn get_initial = NULL;
    KpUserLoginListFn get_login_list = NULL;
    void *address = NULL;
    uint32_t priority = 0x2BCu;
    int32_t init_rc;
    int32_t user_rc;

    if (user_id == NULL)
        return -1;
    *user_id = -1;

    (void)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_USER_SERVICE);
    g_user_module = kp_load_sprx("libSceUserService.sprx");
    if (g_user_module < 0)
        return g_user_module;

    if (kp_resolve(g_user_module, "sceUserServiceInitialize", &address) != 0)
        return -1;
    initialize = (KpUserInitFn)address;

    address = NULL;
    if (kp_resolve(g_user_module, "sceUserServiceGetInitialUser", &address) != 0)
        return -1;
    get_initial = (KpUserInitialFn)address;

    address = NULL;
    if (kp_resolve(g_user_module, "sceUserServiceTerminate", &address) == 0)
        g_user_terminate = (KpUserTerminateFn)address;

    init_rc = initialize(&priority);
    g_status.user_service_rc = init_rc;
    if (init_rc != 0 && (uint32_t)init_rc != KP_PS4_USER_ALREADY_INITIALIZED)
        return init_rc;

    if (init_rc == 0 && g_user_terminate != NULL)
        g_user_service_owned = 1;

    user_rc = get_initial(user_id);

    /* D3vilPS4 observed that a login-list fallback helps when initial-user
     * lookup returns no user even though a PS4 account is logged in. */
    address = NULL;
    if (kp_resolve(g_user_module, "sceUserServiceGetLoginUserIdList", &address) == 0)
        get_login_list = (KpUserLoginListFn)address;

    if ((*user_id < 0 || user_rc != 0) && get_login_list != NULL) {
        KpUserLoginList list;
        int32_t list_rc;
        int32_t i;
        memset(&list, 0xFF, sizeof(list));
        list_rc = get_login_list(&list);
        if (list_rc == 0) {
            for (i = 0; i < 4; ++i) {
                if (list.user_id[i] >= 0) {
                    *user_id = list.user_id[i];
                    user_rc = 0;
                    break;
                }
            }
        }
    }

    return user_rc;
}

static void kp_ime_event_handler(void *arg, const KpImeEvent *event)
{
    uint16_t keycode;
    uint32_t status;
    uint64_t mask;
    uint32_t word;

    (void)arg;
    if (event == NULL)
        return;

    __atomic_add_fetch(&g_ime_event_count, 1u, __ATOMIC_RELAXED);

    switch (event->id) {
    case 256u: /* keyboard open */
        break;
    case 257u: /* key down */
    case 258u: /* key up */
    case 259u: /* key repeat */
        keycode = event->param.keycode.keycode;
        status = event->param.keycode.status;
        __atomic_store_n(&g_ime_raw_modifiers, status, __ATOMIC_RELEASE);
        if (keycode == 0u || keycode >= KP_HID_USAGE_COUNT)
            break;
        word = (uint32_t)keycode >> 6;
        mask = UINT64_C(1) << (keycode & 63u);
        if (event->id == 258u)
            __atomic_fetch_and(&g_key_bits[word], ~mask, __ATOMIC_ACQ_REL);
        else
            __atomic_fetch_or(&g_key_bits[word], mask, __ATOMIC_ACQ_REL);
        if (event->id == 257u || event->id == 259u)
            __atomic_store_n(&g_keyboard_connected, 1u, __ATOMIC_RELEASE);
        break;
    case 260u: /* keyboard connected */
        __atomic_store_n(&g_keyboard_connected, 1u, __ATOMIC_RELEASE);
        break;
    case 261u: /* keyboard disconnected */
    case 262u: /* keyboard aborted */
        __atomic_store_n(&g_keyboard_connected, 0u, __ATOMIC_RELEASE);
        kp_clear_keys();
        break;
    default:
        break;
    }
}

static void *kp_ime_worker(void *arg)
{
    (void)arg;
    while (__atomic_load_n(&g_ime_thread_stop, __ATOMIC_ACQUIRE) == 0) {
        int32_t rc;
        if (g_ime_update == NULL || !g_ime_opened)
            break;
        rc = g_ime_update(kp_ime_event_handler);
        __atomic_store_n(&g_ime_last_update_rc, rc, __ATOMIC_RELEASE);
        __atomic_add_fetch(&g_ime_update_sequence, 1u, __ATOMIC_RELEASE);
        sceKernelUsleep(KP_PS4_IME_POLL_US);
    }
    return NULL;
}

static int32_t kp_start_ime_worker(void)
{
    int32_t rc;
    if (g_ime_thread_created || g_ime_update == NULL || !g_ime_opened)
        return -1;
    __atomic_store_n(&g_ime_thread_stop, 0, __ATOMIC_RELEASE);
    rc = scePthreadCreate(&g_ime_thread, NULL, kp_ime_worker, NULL,
                          "KairoPadIME");
    if (rc == 0)
        g_ime_thread_created = 1;
    else
        __atomic_store_n(&g_ime_thread_stop, 1, __ATOMIC_RELEASE);
    return rc;
}

static void kp_init_ime(void)
{
    void *address = NULL;
    KpImeKeyboardParam param;
    uint32_t sys_rc;

    sys_rc = sceSysmoduleLoadModule((enum OrbisSysModule)KP_PS4_IME_SYSMODULE_ID);
    g_status.ime_sysmodule_rc = (int32_t)sys_rc;

    g_ime_module = kp_load_sprx("libSceIme.sprx");
    g_status.ime_module_rc = g_ime_module;
    if (g_ime_module < 0)
        return;

    if (kp_resolve(g_ime_module, "sceImeKeyboardOpen", &address) != 0)
        return;
    g_ime_open = (KpImeOpenFn)address;

    address = NULL;
    if (kp_resolve(g_ime_module, "sceImeUpdate", &address) != 0)
        return;
    g_ime_update = (KpImeUpdateFn)address;

    address = NULL;
    if (kp_resolve(g_ime_module, "sceImeKeyboardClose", &address) == 0)
        g_ime_close = (KpImeCloseFn)address;

    memset(&param, 0, sizeof(param));
    param.option = 0u;
    param.arg = &g_user_id;
    param.handler = kp_ime_event_handler;

    g_status.ime_open_rc = g_ime_open(g_user_id, &param);
    if (g_status.ime_open_rc != 0)
        return;

    g_ime_opened = 1;
    g_status.keyboard_open = 1;
    g_status.ime_thread_rc = kp_start_ime_worker();
}

static void kp_mouse_clear_state(void)
{
    __atomic_store_n(&g_mouse_connected, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mouse_buttons, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mouse_pending_x, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mouse_pending_y, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mouse_pending_wheel, 0, __ATOMIC_RELEASE);
}

static void *kp_mouse_worker(void *arg)
{
    (void)arg;
    while (__atomic_load_n(&g_mouse_thread_stop, __ATOMIC_ACQUIRE) == 0) {
        KpPs4MouseData data;
        int32_t rc;

        if (g_mouse_read == NULL || g_mouse_handle <= 0)
            break;

        memset(&data, 0, sizeof(data));
        rc = g_mouse_read(g_mouse_handle, &data, 1);
        __atomic_store_n(&g_mouse_last_read_rc, rc, __ATOMIC_RELEASE);

        if (rc == 1) {
            __atomic_add_fetch(&g_mouse_record_count, 1u, __ATOMIC_RELAXED);
            if (data.connected != 0u) {
                __atomic_store_n(&g_mouse_connected, 1u, __ATOMIC_RELEASE);
                __atomic_store_n(&g_mouse_buttons,
                                 data.buttons & KP_PS4_MOUSE_BUTTON_MASK,
                                 __ATOMIC_RELEASE);
                kp_atomic_add_saturating(&g_mouse_pending_x, data.x);
                kp_atomic_add_saturating(&g_mouse_pending_y, data.y);
                kp_atomic_add_saturating(&g_mouse_pending_wheel, data.wheel);
            } else {
                kp_mouse_clear_state();
            }
            sceKernelUsleep(KP_PS4_MOUSE_POLL_US);
        } else if (rc == 0) {
            /* No report available this cycle; keep the last button state. */
            sceKernelUsleep(KP_PS4_MOUSE_POLL_US);
        } else {
            __atomic_add_fetch(&g_mouse_read_error_count, 1u, __ATOMIC_RELAXED);
            kp_mouse_clear_state();
            /* Keep retrying slowly: a transient disconnect must not kill the
             * backend worker. The current sceMouse API does not expose a
             * verified re-open sequence here, so no guessed re-open is made. */
            sceKernelUsleep(100000u);
        }
    }
    return NULL;
}

static int32_t kp_start_mouse_worker(void)
{
    int32_t rc;
    if (g_mouse_thread_created || g_mouse_read == NULL || g_mouse_handle <= 0)
        return -1;
    __atomic_store_n(&g_mouse_thread_stop, 0, __ATOMIC_RELEASE);
    rc = scePthreadCreate(&g_mouse_thread, NULL, kp_mouse_worker, NULL,
                          "KairoPadMouse");
    if (rc == 0)
        g_mouse_thread_created = 1;
    else
        __atomic_store_n(&g_mouse_thread_stop, 1, __ATOMIC_RELEASE);
    return rc;
}

static void kp_init_mouse(void)
{
    void *address = NULL;
    KpMouseInitFn mouse_init = NULL;
    KpMouseOpenFn mouse_open = NULL;
    uint32_t sys_rc;

    sys_rc = sceSysmoduleLoadModule(ORBIS_SYSMODULE_MOUSE);
    g_status.mouse_sysmodule_rc = (int32_t)sys_rc;

    g_mouse_module = kp_load_sprx("libSceMouse.sprx");
    g_status.mouse_module_rc = g_mouse_module;
    if (g_mouse_module < 0)
        return;

    if (kp_resolve(g_mouse_module, "sceMouseInit", &address) != 0)
        return;
    mouse_init = (KpMouseInitFn)address;

    address = NULL;
    if (kp_resolve(g_mouse_module, "sceMouseOpen", &address) != 0)
        return;
    mouse_open = (KpMouseOpenFn)address;

    address = NULL;
    if (kp_resolve(g_mouse_module, "sceMouseRead", &address) != 0)
        return;
    g_mouse_read = (KpMouseReadFn)address;

    address = NULL;
    if (kp_resolve(g_mouse_module, "sceMouseClose", &address) != 0)
        return;
    g_mouse_close = (KpMouseCloseFn)address;

    g_status.mouse_init_rc = mouse_init();
    if (g_status.mouse_init_rc != 0)
        return;

    g_mouse_handle = mouse_open(g_user_id, 0, 0, NULL);
    g_status.mouse_handle = g_mouse_handle;
    if (g_mouse_handle <= 0)
        return;

    g_status.mouse_open = 1;
    g_status.mouse_thread_rc = kp_start_mouse_worker();
}

static void kp_copy_status(KpPs4InputStatus *status)
{
    if (status == NULL)
        return;
    *status = g_status;
    status->keyboard_connected = (uint8_t)__atomic_load_n(&g_keyboard_connected, __ATOMIC_ACQUIRE);
    status->mouse_connected = (uint8_t)__atomic_load_n(&g_mouse_connected, __ATOMIC_ACQUIRE);
    status->ime_events = __atomic_load_n(&g_ime_event_count, __ATOMIC_ACQUIRE);
    status->ime_update_calls = __atomic_load_n(&g_ime_update_sequence, __ATOMIC_ACQUIRE);
    status->ime_raw_modifiers = __atomic_load_n(&g_ime_raw_modifiers, __ATOMIC_ACQUIRE);
    status->ime_last_update_rc = __atomic_load_n(&g_ime_last_update_rc, __ATOMIC_ACQUIRE);
    status->mouse_records = __atomic_load_n(&g_mouse_record_count, __ATOMIC_ACQUIRE);
    status->mouse_read_errors = __atomic_load_n(&g_mouse_read_error_count, __ATOMIC_ACQUIRE);
    status->mouse_last_read_rc = __atomic_load_n(&g_mouse_last_read_rc, __ATOMIC_ACQUIRE);
    status->keyboard_stale = (uint8_t)__atomic_load_n(&g_ime_stale, __ATOMIC_ACQUIRE);
}

int32_t kp_ps4_input_init(KpPs4InputStatus *status)
{
    int32_t rc;
    if (g_initialized) {
        kp_copy_status(status);
        return 0;
    }

    memset(&g_status, 0, sizeof(g_status));
    g_status.user_id = -1;
    g_status.mouse_handle = -1;
    g_user_id = -1;
    kp_clear_keys();
    kp_mouse_clear_state();
    __atomic_store_n(&g_keyboard_connected, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_ime_event_count, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_ime_update_sequence, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mouse_record_count, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mouse_read_error_count, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_ime_stale, 0u, __ATOMIC_RELEASE);
    g_ime_last_seen_sequence = 0u;
    g_ime_stale_polls = 0u;
    __atomic_store_n(&g_mouse_last_read_rc, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_ime_last_update_rc, 0, __ATOMIC_RELEASE);

    rc = kp_get_initial_user(&g_user_id);
    g_status.user_service_rc = rc;
    g_status.user_id = g_user_id;
    if (rc != 0 || g_user_id < 0) {
        kp_copy_status(status);
        return rc != 0 ? rc : -1;
    }

    g_initialized = 1;
    kp_init_mouse();
    kp_init_ime();
    kp_copy_status(status);
    return 0;
}

int32_t kp_ps4_input_poll(KpInputSnapshot *snapshot, KpPs4InputStatus *status)
{
    uint32_t i;
    uint32_t sequence;
    int32_t wheel;

    if (snapshot == NULL || !g_initialized)
        return -1;

    memset(snapshot, 0, sizeof(*snapshot));
    for (i = 0; i < KP_KEY_WORD_COUNT; ++i)
        snapshot->key_bits[i] = __atomic_load_n(&g_key_bits[i], __ATOMIC_ACQUIRE);

    snapshot->mouse_buttons = (uint16_t)__atomic_load_n(&g_mouse_buttons, __ATOMIC_ACQUIRE);
    snapshot->mouse_dx = __atomic_exchange_n(&g_mouse_pending_x, 0, __ATOMIC_ACQ_REL);
    snapshot->mouse_dy = __atomic_exchange_n(&g_mouse_pending_y, 0, __ATOMIC_ACQ_REL);
    wheel = __atomic_exchange_n(&g_mouse_pending_wheel, 0, __ATOMIC_ACQ_REL);
    if (wheel > INT16_MAX) wheel = INT16_MAX;
    if (wheel < INT16_MIN) wheel = INT16_MIN;
    snapshot->wheel_y = (int16_t)wheel;

    /* The original D3vilPS4 mapper ran at ~100 Hz. If the IME update worker
     * fails to complete for 25 polls (~250 ms at that cadence), clear held
     * keys so stale input cannot stick. Mouse forwarding remains independent. */
    if (g_ime_opened) {
        sequence = __atomic_load_n(&g_ime_update_sequence, __ATOMIC_ACQUIRE);
        if (sequence != g_ime_last_seen_sequence) {
            g_ime_last_seen_sequence = sequence;
            g_ime_stale_polls = 0u;
            __atomic_store_n(&g_ime_stale, 0u, __ATOMIC_RELEASE);
        } else if (g_ime_stale_polls < KP_PS4_STALE_POLLS) {
            ++g_ime_stale_polls;
            if (g_ime_stale_polls >= KP_PS4_STALE_POLLS) {
                kp_clear_keys();
                __atomic_store_n(&g_keyboard_connected, 0u, __ATOMIC_RELEASE);
                __atomic_store_n(&g_ime_stale, 1u, __ATOMIC_RELEASE);
                memset(snapshot->key_bits, 0, sizeof(snapshot->key_bits));
            }
        }
    }

    kp_copy_status(status);
    return 0;
}

void kp_ps4_input_request_stop(void)
{
    __atomic_store_n(&g_mouse_thread_stop, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&g_ime_thread_stop, 1, __ATOMIC_RELEASE);
}

int32_t kp_ps4_input_shutdown(void)
{
    int join_failed = 0;
    int32_t rc;

    kp_ps4_input_request_stop();

    if (g_mouse_thread_created) {
        rc = scePthreadJoin(g_mouse_thread, NULL);
        if (rc == 0) g_mouse_thread_created = 0;
        else join_failed = 1;
    }

    /* sceImeUpdate was observed as a potentially blocking call in D3vilPS4.
     * Do not close its handle or terminate UserService if the worker has not
     * returned: doing so could leave a live thread using unloaded state. */
    if (g_ime_thread_created) {
        rc = scePthreadJoin(g_ime_thread, NULL);
        if (rc == 0) g_ime_thread_created = 0;
        else join_failed = 1;
    }

    if (join_failed)
        return -1;

    if (g_ime_opened && g_ime_close != NULL)
        g_ime_close(g_user_id);
    g_ime_opened = 0;

    if (g_mouse_handle > 0 && g_mouse_close != NULL)
        (void)g_mouse_close(g_mouse_handle);
    g_mouse_handle = -1;

    if (g_user_service_owned && g_user_terminate != NULL)
        (void)g_user_terminate();
    g_user_service_owned = 0;
    g_initialized = 0;
    kp_clear_keys();
    kp_mouse_clear_state();
    __atomic_store_n(&g_keyboard_connected, 0u, __ATOMIC_RELEASE);
    return 0;
}
