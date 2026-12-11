/*
 * KairoPad PS4 input backend.
 *
 * PS4 input backend using the hardware-tested libSceKeyboard and libSceMouse
 * paths. Keyboard ABI and call signatures match the isolated NativeKeyboardDiag
 * test on PS4 FW 14.00 / GoldHEN 2.4b18.14. Re-validate on other firmware before
 * claiming support. Mouse handling is intentionally preserved unchanged.
 */
#include "kairopad/platform/ps4/input_backend.h"
#include "kairopad/user_select.h"

#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>
#include <orbis/_types/keyboard.h>

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "kairopad/platform/ps4/log.h"

#define KP_PS4_MOUSE_POLL_US            5000u
#define KP_PS4_KEYBOARD_POLL_US         10000u
#define KP_PS4_KEYBOARD_STALE_POLLS     25u
#define KP_PS4_MOUSE_BUTTON_MASK        0x07u
#define KP_PS4_USER_ALREADY_INITIALIZED 0x80960003u
#define KP_PS4_HID_MODIFIER_BASE        0xE0u
#define KP_PS4_KEYBOARD_MAX_KEYS        32u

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

/* Dynamic UserService and mouse entry points retained from the proven path. */
typedef int32_t (*KpUserInitFn)(void *);
typedef int32_t (*KpUserInitialFn)(int32_t *);
typedef int32_t (*KpUserForegroundFn)(int32_t *);
typedef int32_t (*KpUserTerminateFn)(void);
typedef int32_t (*KpUserLoginListFn)(void *);

typedef int32_t (*KpMouseInitFn)(void);
typedef int32_t (*KpMouseOpenFn)(int32_t, int32_t, int32_t, void *);
typedef int32_t (*KpMouseReadFn)(int32_t, KpPs4MouseData *, int32_t);
typedef int32_t (*KpMouseCloseFn)(int32_t);

/* Native keyboard entry points; signatures are the ones used by the passing
 * isolated KeyboardNativeDiag test. */
typedef int32_t (*KpKeyboardInitFn)(void);
typedef int32_t (*KpKeyboardOpenFn)(int32_t, int32_t, int32_t, const void *);
typedef int32_t (*KpKeyboardReadStateFn)(int32_t, OrbisKeyboardData *);
typedef int32_t (*KpKeyboardCloseFn)(int32_t);

_Static_assert(sizeof(OrbisKeyboardData) == 96u, "unexpected keyboard data size");
_Static_assert(offsetof(OrbisKeyboardData, unk1) == 16u, "unexpected keyboard unk1 offset");
_Static_assert(offsetof(OrbisKeyboardData, nkeys) == 20u, "unexpected keyboard nkeys offset");
_Static_assert(offsetof(OrbisKeyboardData, locks) == 24u, "unexpected keyboard locks offset");
_Static_assert(offsetof(OrbisKeyboardData, mods) == 28u, "unexpected keyboard mods offset");
_Static_assert(offsetof(OrbisKeyboardData, keycodes) == 32u, "unexpected keyboard keycodes offset");

typedef struct KpUserLoginList {
    int32_t user_id[4];
} KpUserLoginList;

static int g_initialized;
static int32_t g_user_id = -1;
static int g_user_service_owned;
static KpUserTerminateFn g_user_terminate;

static int32_t g_user_module = -1;
static int32_t g_mouse_module = -1;
static int32_t g_keyboard_module = -1;
static int32_t g_mouse_handle = -1;
static int32_t g_keyboard_handle = -1;

static KpMouseReadFn g_mouse_read;
static KpMouseCloseFn g_mouse_close;
static KpKeyboardReadStateFn g_keyboard_read_state;
static KpKeyboardCloseFn g_keyboard_close;

static OrbisPthread g_mouse_thread;
static OrbisPthread g_keyboard_thread;
static int g_mouse_thread_created;
static int g_keyboard_thread_created;
static int g_mouse_thread_stop = 1;
static int g_keyboard_thread_stop = 1;

static uint64_t g_key_bits[KP_KEY_WORD_COUNT];
static uint32_t g_mouse_buttons;
static int32_t g_mouse_pending_x;
static int32_t g_mouse_pending_y;
static int32_t g_mouse_pending_wheel;
static uint32_t g_keyboard_connected;
static uint32_t g_mouse_connected;
static uint32_t g_keyboard_raw_modifiers;
static uint32_t g_keyboard_read_sequence;
static uint32_t g_keyboard_read_count;
static uint32_t g_keyboard_read_error_count;
static int32_t g_keyboard_last_read_rc;
static uint32_t g_keyboard_stale;
static uint32_t g_keyboard_last_seen_sequence;
static uint32_t g_keyboard_stale_polls;
static uint32_t g_mouse_record_count;
static uint32_t g_mouse_read_error_count;
static int32_t g_mouse_last_read_rc;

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
    __atomic_store_n(&g_keyboard_raw_modifiers, 0u, __ATOMIC_RELEASE);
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
    KpUserForegroundFn get_foreground = NULL;
    KpUserLoginListFn get_login_list = NULL;
    KpUserLoginList list;
    void *address = NULL;
    uint32_t priority = 0x2BCu;
    int32_t init_rc;
    int32_t foreground_user = -1;
    int32_t initial_user = -1;
    int32_t foreground_rc = -1;
    int32_t initial_rc = -1;
    int32_t login_rc = -1;
    int auto_accept = 0;
    KpUserSelectionResult selection;

    if (user_id == NULL)
        return -1;
    *user_id = -1;
    memset(&list, 0xFF, sizeof(list));

    (void)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_USER_SERVICE);
    g_user_module = kp_load_sprx("libSceUserService.sprx");
    if (g_user_module < 0)
        return g_user_module;

    if (kp_resolve(g_user_module, "sceUserServiceInitialize", &address) != 0)
        return -1;
    initialize = (KpUserInitFn)address;

    address = NULL;
    if (kp_resolve(g_user_module, "sceUserServiceGetInitialUser", &address) == 0)
        get_initial = (KpUserInitialFn)address;

    address = NULL;
    if (kp_resolve(g_user_module, "sceUserServiceGetForegroundUser", &address) == 0)
        get_foreground = (KpUserForegroundFn)address;

    address = NULL;
    if (kp_resolve(g_user_module, "sceUserServiceGetLoginUserIdList", &address) == 0)
        get_login_list = (KpUserLoginListFn)address;

    address = NULL;
    if (kp_resolve(g_user_module, "sceUserServiceTerminate", &address) == 0)
        g_user_terminate = (KpUserTerminateFn)address;

    init_rc = initialize(&priority);
    g_status.user_service_rc = init_rc;
    if (init_rc != 0 && (uint32_t)init_rc != KP_PS4_USER_ALREADY_INITIALIZED)
        return init_rc;

    if (init_rc == 0 && g_user_terminate != NULL)
        g_user_service_owned = 1;

    /* Foreground user is the best match for the currently active shell/game
     * account. Initial user remains a fallback for a single/primary account. */
    if (get_foreground != NULL)
        foreground_rc = get_foreground(&foreground_user);
    if (get_initial != NULL)
        initial_rc = get_initial(&initial_user);
    if (get_login_list != NULL)
        login_rc = get_login_list(&list);

    final_printf("[KairoPad][USER] Plugin GetForegroundUser rc=0x%08x user=0x%08x\n",
           (unsigned int)foreground_rc, (unsigned int)foreground_user);
    final_printf("[KairoPad][USER] Plugin GetInitialUser rc=0x%08x user=0x%08x\n",
           (unsigned int)initial_rc, (unsigned int)initial_user);

    if (login_rc == 0) {
        selection = kp_user_selection_resolve(
            foreground_rc == 0 ? foreground_user : -1,
            initial_rc == 0 ? initial_user : -1,
            list.user_id, user_id, &auto_accept);
        final_printf("[KairoPad][USER] Plugin login IDs:");
        for (uint32_t i = 0; i < KP_USER_LOGIN_LIST_COUNT; ++i)
            final_printf(" %08x", (unsigned int)list.user_id[i]);
        final_printf("\n");
        if (selection == KP_USER_SELECTION_SELECTED) {
            final_printf("[KairoPad][USER] Plugin input user selected=0x%08x (foreground-first).\n",
                   (unsigned int)*user_id);
            return 0;
        }
        if (selection == KP_USER_SELECTION_AMBIGUOUS) {
            final_printf("[KairoPad][USER] Multiple login users but no verified foreground/initial user; refusing to choose the first account.\n");
            return -1;
        }
        final_printf("[KairoPad][USER] No signed-in human account; keyboard/mouse input backend cannot open for a user yet.\n");
        return -1;
    }

    /* If the login-list export is unavailable on a firmware build, use only
     * a valid explicit UserService foreground/initial result; never invent ID. */
    if (foreground_rc == 0 && kp_user_id_is_human(foreground_user)) {
        *user_id = foreground_user;
        final_printf("[KairoPad][USER] Login list unavailable; using explicit foreground user=0x%08x.\n",
               (unsigned int)*user_id);
        return 0;
    }
    if (initial_rc == 0 && kp_user_id_is_human(initial_user)) {
        *user_id = initial_user;
        final_printf("[KairoPad][USER] Login list unavailable; using explicit initial user=0x%08x.\n",
               (unsigned int)*user_id);
        return 0;
    }

    final_printf("[KairoPad][USER] UserService could not identify a signed-in human account; refusing to guess.\n");
    return login_rc != -1 ? login_rc : -1;
}

/* Build a complete HID bitmap from one libSceKeyboard state report. */
static void kp_native_keyboard_store_state(const OrbisKeyboardData *data)
{
    uint64_t next_bits[KP_KEY_WORD_COUNT];
    int32_t count;
    uint32_t i;
    uint32_t modifiers;

    memset(next_bits, 0, sizeof(next_bits));
    count = data->nkeys;
    if (count < 0)
        count = 0;
    if (count > (int32_t)KP_PS4_KEYBOARD_MAX_KEYS)
        count = (int32_t)KP_PS4_KEYBOARD_MAX_KEYS;

    /* keycodes[] contains USB HID Usage IDs. Empty entries are zero; nkeys
     * may still be one on an idle report, as observed on the test console. */
    for (i = 0; i < (uint32_t)count; ++i) {
        uint32_t usage = (uint32_t)data->keycodes[i];
        uint32_t word;
        if (usage == 0u || usage >= KP_HID_USAGE_COUNT)
            continue;
        word = usage >> 6;
        if (word < KP_KEY_WORD_COUNT)
            next_bits[word] |= UINT64_C(1) << (usage & 63u);
    }

    /* OrbisKeyboardData.mods is treated as the USB HID 8-bit modifier bitmap:
     * bits 0..7 map to usages 0xE0..0xE7 (L/R Ctrl, Shift, Alt, GUI). */
    modifiers = data->mods & 0xFFu;
    for (i = 0; i < 8u; ++i) {
        uint32_t usage = KP_PS4_HID_MODIFIER_BASE + i;
        uint32_t word;
        if ((modifiers & (1u << i)) == 0u || usage >= KP_HID_USAGE_COUNT)
            continue;
        word = usage >> 6;
        if (word < KP_KEY_WORD_COUNT)
            next_bits[word] |= UINT64_C(1) << (usage & 63u);
    }

    for (i = 0; i < KP_KEY_WORD_COUNT; ++i)
        __atomic_store_n(&g_key_bits[i], next_bits[i], __ATOMIC_RELEASE);
    __atomic_store_n(&g_keyboard_raw_modifiers, modifiers, __ATOMIC_RELEASE);
}

static void *kp_keyboard_worker(void *arg)
{
    uint32_t consecutive_errors = 0u;
    (void)arg;

    final_printf("[KairoPad][NativeKeyboard] polling started (100 Hz).\n");
    while (__atomic_load_n(&g_keyboard_thread_stop, __ATOMIC_ACQUIRE) == 0) {
        OrbisKeyboardData data;
        int32_t rc;

        memset(&data, 0, sizeof(data));
        if (g_keyboard_read_state == NULL || g_keyboard_handle < 0)
            break;

        rc = g_keyboard_read_state(g_keyboard_handle, &data);
        __atomic_store_n(&g_keyboard_last_read_rc, rc, __ATOMIC_RELEASE);
        if (rc == 0) {
            consecutive_errors = 0u;
            kp_native_keyboard_store_state(&data);
            __atomic_store_n(&g_keyboard_connected, 1u, __ATOMIC_RELEASE);
            __atomic_store_n(&g_keyboard_stale, 0u, __ATOMIC_RELEASE);
            __atomic_add_fetch(&g_keyboard_read_count, 1u, __ATOMIC_RELAXED);
            __atomic_add_fetch(&g_keyboard_read_sequence, 1u, __ATOMIC_RELEASE);
        } else {
            uint32_t errors = __atomic_add_fetch(
                &g_keyboard_read_error_count, 1u, __ATOMIC_RELAXED);
            ++consecutive_errors;
            if (errors <= 5u || (errors % 100u) == 0u) {
                final_printf("[KairoPad][NativeKeyboard] sceKeyboardReadState "
                             "rc=0x%08x errors=%u\n",
                             (unsigned int)rc, (unsigned int)errors);
            }
            /* Do not discard a held key after one transient error. The main
             * poll loop clears the state after the bounded stale timeout. */
            if (consecutive_errors == KP_PS4_KEYBOARD_STALE_POLLS)
                final_printf("[KairoPad][NativeKeyboard] read stream stalled; "
                             "waiting for recovery.\n");
        }

        sceKernelUsleep(KP_PS4_KEYBOARD_POLL_US);
    }

    final_printf("[KairoPad][NativeKeyboard] polling stopped; reads=%u errors=%u\n",
                 (unsigned int)__atomic_load_n(&g_keyboard_read_count, __ATOMIC_ACQUIRE),
                 (unsigned int)__atomic_load_n(&g_keyboard_read_error_count, __ATOMIC_ACQUIRE));
    return NULL;
}

static int32_t kp_start_keyboard_worker(void)
{
    int32_t rc;
    if (g_keyboard_thread_created || g_keyboard_read_state == NULL ||
        g_keyboard_handle < 0)
        return -1;
    __atomic_store_n(&g_keyboard_thread_stop, 0, __ATOMIC_RELEASE);
    rc = scePthreadCreate(&g_keyboard_thread, NULL, kp_keyboard_worker, NULL,
                          "KairoPadKeyboard");
    if (rc == 0)
        g_keyboard_thread_created = 1;
    else
        __atomic_store_n(&g_keyboard_thread_stop, 1, __ATOMIC_RELEASE);
    return rc;
}

static void kp_init_keyboard(void)
{
    void *address = NULL;
    KpKeyboardInitFn keyboard_init = NULL;
    KpKeyboardOpenFn keyboard_open = NULL;
    uint32_t sys_rc;
    int32_t rc;

    sys_rc = sceSysmoduleLoadModule(ORBIS_SYSMODULE_KEYBOARD);
    g_status.keyboard_sysmodule_rc = (int32_t)sys_rc;
    final_printf("[KairoPad][NativeKeyboard] sceSysmoduleLoadModule(KEYBOARD=0x0106)="
                 "0x%08x\n", (unsigned int)sys_rc);

    g_keyboard_module = kp_load_sprx("libSceKeyboard.sprx");
    g_status.keyboard_module_rc = g_keyboard_module;
    if (g_keyboard_module < 0) {
        final_printf("[KairoPad][NativeKeyboard] module load failed: 0x%08x\n",
                     (unsigned int)g_keyboard_module);
        return;
    }

    rc = kp_resolve(g_keyboard_module, "sceKeyboardInit", &address);
    final_printf("[KairoPad][NativeKeyboard] dlsym sceKeyboardInit rc=0x%08x\n",
                 (unsigned int)rc);
    if (rc != 0)
        return;
    keyboard_init = (KpKeyboardInitFn)address;

    address = NULL;
    rc = kp_resolve(g_keyboard_module, "sceKeyboardOpen", &address);
    final_printf("[KairoPad][NativeKeyboard] dlsym sceKeyboardOpen rc=0x%08x\n",
                 (unsigned int)rc);
    if (rc != 0)
        return;
    keyboard_open = (KpKeyboardOpenFn)address;

    address = NULL;
    rc = kp_resolve(g_keyboard_module, "sceKeyboardReadState", &address);
    final_printf("[KairoPad][NativeKeyboard] dlsym sceKeyboardReadState rc=0x%08x\n",
                 (unsigned int)rc);
    if (rc != 0)
        return;
    g_keyboard_read_state = (KpKeyboardReadStateFn)address;

    address = NULL;
    rc = kp_resolve(g_keyboard_module, "sceKeyboardClose", &address);
    final_printf("[KairoPad][NativeKeyboard] dlsym sceKeyboardClose rc=0x%08x\n",
                 (unsigned int)rc);
    if (rc == 0)
        g_keyboard_close = (KpKeyboardCloseFn)address;

    g_status.keyboard_init_rc = keyboard_init();
    final_printf("[KairoPad][NativeKeyboard] sceKeyboardInit rc=0x%08x\n",
                 (unsigned int)g_status.keyboard_init_rc);
    if (g_status.keyboard_init_rc != 0)
        return;

    g_keyboard_handle = keyboard_open(g_user_id, 0, 0, NULL);
    g_status.keyboard_handle = g_keyboard_handle;
    final_printf("[KairoPad][NativeKeyboard] sceKeyboardOpen handle=%d (0x%08x)\n",
                 (int)g_keyboard_handle, (unsigned int)g_keyboard_handle);
    if (g_keyboard_handle < 0)
        return;

    g_status.keyboard_open = 1u;
    g_status.keyboard_thread_rc = kp_start_keyboard_worker();
    final_printf("[KairoPad][NativeKeyboard] worker create rc=0x%08x\n",
                 (unsigned int)g_status.keyboard_thread_rc);
    if (g_status.keyboard_thread_rc != 0) {
        g_status.keyboard_open = 0u;
        if (g_keyboard_close != NULL) {
            (void)g_keyboard_close(g_keyboard_handle);
            g_keyboard_handle = -1;
            g_status.keyboard_handle = -1;
        }
        return;
    }
    final_printf("[KairoPad][NativeKeyboard] ready; native HID input active.\n");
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
    status->keyboard_reads = __atomic_load_n(&g_keyboard_read_count, __ATOMIC_ACQUIRE);
    status->keyboard_read_errors = __atomic_load_n(&g_keyboard_read_error_count, __ATOMIC_ACQUIRE);
    status->keyboard_raw_modifiers = __atomic_load_n(&g_keyboard_raw_modifiers, __ATOMIC_ACQUIRE);
    status->keyboard_last_read_rc = __atomic_load_n(&g_keyboard_last_read_rc, __ATOMIC_ACQUIRE);
    status->mouse_records = __atomic_load_n(&g_mouse_record_count, __ATOMIC_ACQUIRE);
    status->mouse_read_errors = __atomic_load_n(&g_mouse_read_error_count, __ATOMIC_ACQUIRE);
    status->mouse_last_read_rc = __atomic_load_n(&g_mouse_last_read_rc, __ATOMIC_ACQUIRE);
    status->keyboard_stale = (uint8_t)__atomic_load_n(&g_keyboard_stale, __ATOMIC_ACQUIRE);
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
    g_status.keyboard_sysmodule_rc = -1;
    g_status.keyboard_module_rc = -1;
    g_status.keyboard_init_rc = -1;
    g_status.keyboard_handle = -1;
    g_status.keyboard_thread_rc = -1;
    g_user_id = -1;
    kp_clear_keys();
    kp_mouse_clear_state();
    __atomic_store_n(&g_keyboard_connected, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_keyboard_raw_modifiers, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_keyboard_read_sequence, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_keyboard_read_count, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_keyboard_read_error_count, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_keyboard_last_read_rc, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_keyboard_stale, 0u, __ATOMIC_RELEASE);
    g_keyboard_last_seen_sequence = 0u;
    g_keyboard_stale_polls = 0u;
    __atomic_store_n(&g_mouse_record_count, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mouse_read_error_count, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_mouse_last_read_rc, 0, __ATOMIC_RELEASE);

    rc = kp_get_initial_user(&g_user_id);
    g_status.user_service_rc = rc;
    g_status.user_id = g_user_id;
    if (rc != 0 || g_user_id < 0) {
        kp_copy_status(status);
        return rc != 0 ? rc : -1;
    }

    g_initialized = 1;
    kp_init_mouse();
    kp_init_keyboard();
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

    /* If no successful native keyboard state has arrived for 25 mapper polls
     * (~250 ms), clear held keys so a disconnected/frozen reader cannot stick
     * movement. Mouse forwarding remains independent. */
    if (g_status.keyboard_open != 0u) {
        sequence = __atomic_load_n(&g_keyboard_read_sequence, __ATOMIC_ACQUIRE);
        if (sequence != g_keyboard_last_seen_sequence) {
            g_keyboard_last_seen_sequence = sequence;
            g_keyboard_stale_polls = 0u;
            __atomic_store_n(&g_keyboard_stale, 0u, __ATOMIC_RELEASE);
        } else if (g_keyboard_stale_polls < KP_PS4_KEYBOARD_STALE_POLLS) {
            ++g_keyboard_stale_polls;
            if (g_keyboard_stale_polls >= KP_PS4_KEYBOARD_STALE_POLLS) {
                kp_clear_keys();
                __atomic_store_n(&g_keyboard_connected, 0u, __ATOMIC_RELEASE);
                __atomic_store_n(&g_keyboard_stale, 1u, __ATOMIC_RELEASE);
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
    __atomic_store_n(&g_keyboard_thread_stop, 1, __ATOMIC_RELEASE);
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

    if (g_keyboard_thread_created) {
        rc = scePthreadJoin(g_keyboard_thread, NULL);
        if (rc == 0) g_keyboard_thread_created = 0;
        else join_failed = 1;
    }

    if (join_failed)
        return -1;

    if (g_keyboard_handle >= 0 && g_keyboard_close != NULL) {
        rc = g_keyboard_close(g_keyboard_handle);
        final_printf("[KairoPad][NativeKeyboard] sceKeyboardClose rc=0x%08x\n",
                     (unsigned int)rc);
    }
    g_keyboard_handle = -1;
    g_keyboard_read_state = NULL;
    g_keyboard_close = NULL;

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
    __atomic_store_n(&g_keyboard_stale, 0u, __ATOMIC_RELEASE);
    return 0;
}
