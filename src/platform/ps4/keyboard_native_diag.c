/* Isolated native USB keyboard diagnostic; deliberately no IME/mouse/IPC. */
#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>
#include <orbis/_types/keyboard.h>
#include "kairopad/user_select.h"
#include "kairopad/platform/ps4/log.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KP_PUBLIC __attribute__((visibility("default")))
#define KP_HIDDEN __attribute__((visibility("hidden")))
#define KP_USER_ALREADY_INITIALIZED 0x80960003u
#define KP_POLL_US 10000u
#define KP_MAX_KEYS 32u

KP_PUBLIC const char *g_pluginName = "KairoPad Native KeyboardDiag";
KP_PUBLIC const char *g_pluginDesc = "Isolated libSceKeyboard USB keyboard diagnostics";
KP_PUBLIC const char *g_pluginAuth = "D3vilAsuma";
KP_PUBLIC uint32_t g_pluginVersion = 0x00000101u;

_Static_assert(sizeof(OrbisKeyboardData) == 96u, "unexpected OrbisKeyboardData size");
_Static_assert(offsetof(OrbisKeyboardData, unk1) == 16u, "unexpected keyboard unk1 offset");
_Static_assert(offsetof(OrbisKeyboardData, nkeys) == 20u, "unexpected keyboard nkeys offset");
_Static_assert(offsetof(OrbisKeyboardData, locks) == 24u, "unexpected keyboard locks offset");
_Static_assert(offsetof(OrbisKeyboardData, mods) == 28u, "unexpected keyboard mods offset");
_Static_assert(offsetof(OrbisKeyboardData, keycodes) == 32u, "unexpected keyboard keycodes offset");

typedef int32_t (*KpUserInitFn)(void *);
typedef int32_t (*KpUserInitialFn)(int32_t *);
typedef int32_t (*KpUserForegroundFn)(int32_t *);
typedef int32_t (*KpUserLoginListFn)(void *);
typedef int32_t (*KpKeyboardInitFn)(void);
typedef int32_t (*KpKeyboardOpenFn)(int32_t, int32_t, int32_t, const void *);
typedef int32_t (*KpKeyboardReadStateFn)(int32_t, OrbisKeyboardData *);
typedef int32_t (*KpKeyboardCloseFn)(int32_t);

typedef struct KpUserLoginList { int32_t user_id[KP_USER_LOGIN_LIST_COUNT]; } KpUserLoginList;

static volatile uint32_t g_stop_requested;
static int g_plugin_started;
static int g_worker_created;
static OrbisPthread g_worker;
static int32_t g_user_module = -1;
static int32_t g_keyboard_module = -1;
static int32_t g_keyboard_handle = -1;
static int32_t g_user_id = -1;
static KpKeyboardReadStateFn g_keyboard_read_state;
static KpKeyboardCloseFn g_keyboard_close;

static int32_t kp_resolve(int32_t module, const char *name, void **address)
{
    int32_t rc;
    if (module < 0 || name == NULL || address == NULL) return -1;
    *address = NULL;
    rc = sceKernelDlsym(module, name, address);
    if (rc != 0 || *address == NULL) return rc != 0 ? rc : -1;
    return 0;
}

static int32_t kp_load_sprx(const char *filename)
{
    char path[260];
    const char *sandbox;
    int32_t start_result = 0;
    int32_t handle;
    if (filename == NULL || filename[0] == '\0') return -1;

    sandbox = sceKernelGetFsSandboxRandomWord();
    if (sandbox != NULL && sandbox[0] != '\0') {
        (void)snprintf(path, sizeof(path), "/%s/common/lib/%s", sandbox, filename);
        handle = (int32_t)sceKernelLoadStartModule(path, 0, NULL, 0, NULL,
                                                   (void *)&start_result);
        final_printf("[KairoPad][NativeKeyboard] load %s -> 0x%08x\n", path,
                     (unsigned int)handle);
        if (handle >= 0) return handle;
        (void)snprintf(path, sizeof(path), "/%s/priv/lib/%s", sandbox, filename);
        handle = (int32_t)sceKernelLoadStartModule(path, 0, NULL, 0, NULL,
                                                   (void *)&start_result);
        final_printf("[KairoPad][NativeKeyboard] load %s -> 0x%08x\n", path,
                     (unsigned int)handle);
        if (handle >= 0) return handle;
    }

    (void)snprintf(path, sizeof(path), "/system/common/lib/%s", filename);
    handle = (int32_t)sceKernelLoadStartModule(path, 0, NULL, 0, NULL,
                                               (void *)&start_result);
    final_printf("[KairoPad][NativeKeyboard] load %s -> 0x%08x\n", path,
                 (unsigned int)handle);
    return handle;
}

/* Resolve only a verified foreground/initial/sole logged-in user. */
static int32_t kp_resolve_input_user(int32_t *user_id)
{
    KpUserInitFn initialize = NULL;
    KpUserInitialFn get_initial = NULL;
    KpUserForegroundFn get_foreground = NULL;
    KpUserLoginListFn get_login_list = NULL;
    KpUserLoginList list;
    void *address = NULL;
    uint32_t priority = 0x2BCu;
    int32_t init_rc, foreground_user = -1, initial_user = -1;
    int32_t foreground_rc = -1, initial_rc = -1, login_rc = -1;
    int auto_accept = 0;

    if (user_id == NULL) return -1;
    *user_id = -1;
    memset(&list, 0xFF, sizeof(list));
    (void)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_USER_SERVICE);
    g_user_module = kp_load_sprx("libSceUserService.sprx");
    if (g_user_module < 0) return g_user_module;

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

    init_rc = initialize(&priority);
    final_printf("[KairoPad][NativeKeyboard][USER] Initialize rc=0x%08x\n",
                 (unsigned int)init_rc);
    if (init_rc != 0 && (uint32_t)init_rc != KP_USER_ALREADY_INITIALIZED)
        return init_rc;

    if (get_foreground != NULL) foreground_rc = get_foreground(&foreground_user);
    if (get_initial != NULL) initial_rc = get_initial(&initial_user);
    if (get_login_list != NULL) login_rc = get_login_list(&list);

    final_printf("[KairoPad][NativeKeyboard][USER] foreground rc=0x%08x user=0x%08x; "
                 "initial rc=0x%08x user=0x%08x; login_list rc=0x%08x\n",
                 (unsigned int)foreground_rc, (unsigned int)foreground_user,
                 (unsigned int)initial_rc, (unsigned int)initial_user,
                 (unsigned int)login_rc);

    if (login_rc == 0) {
        KpUserSelectionResult result = kp_user_selection_resolve(
            foreground_rc == 0 ? foreground_user : -1,
            initial_rc == 0 ? initial_user : -1,
            list.user_id, user_id, &auto_accept);
        if (result == KP_USER_SELECTION_SELECTED) {
            final_printf("[KairoPad][NativeKeyboard][USER] selected=0x%08x\n",
                         (unsigned int)*user_id);
            return 0;
        }
        final_printf("[KairoPad][NativeKeyboard][USER] no unambiguous user; result=%d\n",
                     (int)result);
        return -1;
    }

    if (foreground_rc == 0 && kp_user_id_is_human(foreground_user)) {
        *user_id = foreground_user;
        return 0;
    }
    if (initial_rc == 0 && kp_user_id_is_human(initial_user)) {
        *user_id = initial_user;
        return 0;
    }
    return -1;
}

static int kp_key_in_list(const uint16_t *keys, uint32_t count, uint16_t key)
{
    uint32_t i;
    for (i = 0; i < count; ++i)
        if (keys[i] == key) return 1;
    return 0;
}

static int kp_keyboard_state_changed(const OrbisKeyboardData *a,
                                     const OrbisKeyboardData *b)
{
    if (a == NULL || b == NULL)
        return 1;
    return a->nkeys != b->nkeys || a->locks != b->locks || a->mods != b->mods ||
           memcmp(a->keycodes, b->keycodes, sizeof(a->keycodes)) != 0;
}

/* Bounded diagnostic: show the SDK-parsed fields and all 32 key slots. */
static void kp_log_keyboard_snapshot(uint32_t sample,
                                     const OrbisKeyboardData *data,
                                     int raw_bytes)
{
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t i;

    final_printf("[KairoPad][NativeKeyboard][RAW] sample=%u rc=0 "
                 "timestamp=%u unk1=%d nkeys=%d locks=0x%08x mods=0x%08x keys=",
                 (unsigned int)sample, (unsigned int)data->timestamp,
                 data->unk1, data->nkeys, (unsigned int)data->locks,
                 (unsigned int)data->mods);
    for (i = 0; i < KP_MAX_KEYS; ++i)
        final_printf("%s%04x", i == 0u ? "" : ",",
                     (unsigned int)data->keycodes[i]);
    final_printf("\n");

    /* Print the exact 96-byte buffer only for the first two reads and when
     * meaningful keyboard fields change. This keeps Klog volume bounded. */
    if (raw_bytes) {
        for (i = 0; i < (uint32_t)sizeof(*data); i += 16u) {
            final_printf("[KairoPad][NativeKeyboard][RAWBYTES] sample=%u off=%02x ",
                         (unsigned int)sample, (unsigned int)i);
            {
                uint32_t j;
                for (j = 0; j < 16u; ++j)
                    final_printf("%02x%s", (unsigned int)bytes[i + j],
                                 j == 15u ? "" : " ");
            }
            final_printf("\n");
        }
    }
}

static void *kp_keyboard_worker(void *arg)
{
    uint16_t previous[KP_MAX_KEYS];
    uint32_t previous_count = 0u, loops = 0u;
    uint32_t successful_reads = 0u, read_errors = 0u;
    int32_t last_read_rc = 0;
    int have_previous_report = 0;
    OrbisKeyboardData data;
    OrbisKeyboardData previous_report;
    (void)arg;
    memset(previous, 0, sizeof(previous));
    memset(&previous_report, 0, sizeof(previous_report));
    final_printf("[KairoPad][NativeKeyboard] polling started (100 Hz).\n");

    while (__atomic_load_n(&g_stop_requested, __ATOMIC_ACQUIRE) == 0u) {
        int32_t rc, count;
        uint16_t current[KP_MAX_KEYS];
        uint32_t current_count = 0u;
        uint32_t i;
        memset(&data, 0, sizeof(data));
        memset(current, 0, sizeof(current));
        rc = g_keyboard_read_state(g_keyboard_handle, &data);
        last_read_rc = rc;
        if (rc == 0) {
            int changed;
            ++successful_reads;
            count = data.nkeys;
            if (count < 0) count = 0;
            if (count > (int32_t)KP_MAX_KEYS) count = (int32_t)KP_MAX_KEYS;

            changed = !have_previous_report ||
                      kp_keyboard_state_changed(&data, &previous_report);
            if (successful_reads <= 2u || changed)
                kp_log_keyboard_snapshot(successful_reads, &data,
                                         successful_reads <= 2u || have_previous_report);

            /* HID usage 0 is reserved, not a real key. Do not report the
             * driver's empty-slot value as a DOWN event. */
            for (i = 0; i < (uint32_t)count; ++i) {
                uint16_t key = data.keycodes[i];
                if (key == 0u)
                    continue;
                current[current_count++] = key;
                if (!kp_key_in_list(previous, previous_count, key))
                    final_printf("[KairoPad][NativeKeyboard][KEY] DOWN usage=0x%02x (%u)\n",
                                 (unsigned int)key, (unsigned int)key);
            }
            for (i = 0; i < previous_count; ++i) {
                uint16_t key = previous[i];
                if (!kp_key_in_list(current, current_count, key))
                    final_printf("[KairoPad][NativeKeyboard][KEY] UP usage=0x%02x (%u)\n",
                                 (unsigned int)key, (unsigned int)key);
            }
            previous_count = current_count;
            for (i = 0; i < previous_count; ++i) previous[i] = current[i];
            previous_report = data;
            have_previous_report = 1;
        } else {
            ++read_errors;
            if (read_errors <= 5u || (read_errors % 100u) == 0u)
                final_printf("[KairoPad][NativeKeyboard] sceKeyboardReadState rc=0x%08x errors=%u\n",
                             (unsigned int)rc, (unsigned int)read_errors);
        }
        ++loops;
        if ((loops % 100u) == 0u) {
            final_printf("[KairoPad][NativeKeyboard][HEALTH] reads=%u errors=%u "
                         "last_rc=0x%08x nkeys=%d unk1=%d mods=0x%08x "
                         "locks=0x%08x timestamp=%u k0=%04x k1=%04x k2=%04x k3=%04x "
                         "k4=%04x k5=%04x k6=%04x k7=%04x\n",
                         (unsigned int)successful_reads, (unsigned int)read_errors,
                         (unsigned int)last_read_rc, data.nkeys, data.unk1,
                         (unsigned int)data.mods, (unsigned int)data.locks,
                         (unsigned int)data.timestamp,
                         (unsigned int)data.keycodes[0], (unsigned int)data.keycodes[1],
                         (unsigned int)data.keycodes[2], (unsigned int)data.keycodes[3],
                         (unsigned int)data.keycodes[4], (unsigned int)data.keycodes[5],
                         (unsigned int)data.keycodes[6], (unsigned int)data.keycodes[7]);
        }
        sceKernelUsleep(KP_POLL_US);
    }
    final_printf("[KairoPad][NativeKeyboard] polling stopped; reads=%u errors=%u\n",
                 (unsigned int)successful_reads, (unsigned int)read_errors);
    return NULL;
}

static int32_t kp_native_keyboard_stop(void)
{
    int32_t rc;
    __atomic_store_n(&g_stop_requested, 1u, __ATOMIC_RELEASE);
    if (g_worker_created) {
        rc = scePthreadJoin(g_worker, NULL);
        final_printf("[KairoPad][NativeKeyboard] worker join rc=0x%08x\n",
                     (unsigned int)rc);
        if (rc != 0) return rc;
        g_worker_created = 0;
    }
    if (g_keyboard_handle >= 0 && g_keyboard_close != NULL) {
        rc = g_keyboard_close(g_keyboard_handle);
        final_printf("[KairoPad][NativeKeyboard] sceKeyboardClose rc=0x%08x\n",
                     (unsigned int)rc);
        g_keyboard_handle = -1;
    }
    g_keyboard_read_state = NULL;
    g_keyboard_close = NULL;
    g_keyboard_module = -1;
    g_plugin_started = 0;
    final_printf("[KairoPad][NativeKeyboard] shutdown complete.\n");
    return 0;
}

int32_t KP_PUBLIC plugin_load(int32_t argc, const char *argv[])
{
    KpKeyboardInitFn keyboard_init = NULL;
    KpKeyboardOpenFn keyboard_open = NULL;
    void *address = NULL;
    int32_t sysmodule_rc, init_rc, rc;
    (void)argc;
    (void)argv;
    if (g_plugin_started) return 0;

    g_plugin_started = 1;
    __atomic_store_n(&g_stop_requested, 0u, __ATOMIC_RELEASE);
    final_printf("[KairoPad][NativeKeyboard] starting isolated libSceKeyboard test v1.00.\n");

    rc = kp_resolve_input_user(&g_user_id);
    if (rc != 0) {
        final_printf("[KairoPad][NativeKeyboard] cannot resolve input user: %d\n", (int)rc);
        (void)kp_native_keyboard_stop();
        return rc;
    }

    sysmodule_rc = sceSysmoduleLoadModule(ORBIS_SYSMODULE_KEYBOARD);
    final_printf("[KairoPad][NativeKeyboard] sceSysmoduleLoadModule(KEYBOARD=0x0106)="
                 "0x%08x user=0x%08x\n",
                 (unsigned int)sysmodule_rc, (unsigned int)g_user_id);
    g_keyboard_module = kp_load_sprx("libSceKeyboard.sprx");
    if (g_keyboard_module < 0) {
        rc = g_keyboard_module;
        final_printf("[KairoPad][NativeKeyboard] module load failed: %d\n", (int)rc);
        goto fail;
    }

    rc = kp_resolve(g_keyboard_module, "sceKeyboardInit", &address);
    final_printf("[KairoPad][NativeKeyboard] dlsym sceKeyboardInit rc=0x%08x\n",
                 (unsigned int)rc);
    if (rc != 0) goto fail;
    keyboard_init = (KpKeyboardInitFn)address;

    address = NULL;
    rc = kp_resolve(g_keyboard_module, "sceKeyboardOpen", &address);
    final_printf("[KairoPad][NativeKeyboard] dlsym sceKeyboardOpen rc=0x%08x\n",
                 (unsigned int)rc);
    if (rc != 0) goto fail;
    keyboard_open = (KpKeyboardOpenFn)address;

    address = NULL;
    rc = kp_resolve(g_keyboard_module, "sceKeyboardReadState", &address);
    final_printf("[KairoPad][NativeKeyboard] dlsym sceKeyboardReadState rc=0x%08x\n",
                 (unsigned int)rc);
    if (rc != 0) goto fail;
    g_keyboard_read_state = (KpKeyboardReadStateFn)address;

    address = NULL;
    rc = kp_resolve(g_keyboard_module, "sceKeyboardClose", &address);
    final_printf("[KairoPad][NativeKeyboard] dlsym sceKeyboardClose rc=0x%08x\n",
                 (unsigned int)rc);
    if (rc == 0) g_keyboard_close = (KpKeyboardCloseFn)address;

    init_rc = keyboard_init();
    final_printf("[KairoPad][NativeKeyboard] sceKeyboardInit rc=0x%08x\n",
                 (unsigned int)init_rc);
    g_keyboard_handle = keyboard_open(g_user_id, 0, 0, NULL);
    final_printf("[KairoPad][NativeKeyboard] sceKeyboardOpen handle=%d (0x%08x)\n",
                 (int)g_keyboard_handle, (unsigned int)g_keyboard_handle);
    if (g_keyboard_handle < 0) {
        rc = g_keyboard_handle;
        goto fail;
    }

    rc = scePthreadCreate(&g_worker, NULL, kp_keyboard_worker, NULL,
                          "KairoPadNativeKbd");
    final_printf("[KairoPad][NativeKeyboard] worker create rc=0x%08x\n",
                 (unsigned int)rc);
    if (rc != 0) goto fail;
    g_worker_created = 1;
    final_printf("[KairoPad][NativeKeyboard] ready; press a few harmless keys.\n");
    return 0;

fail:
    final_printf("[KairoPad][NativeKeyboard] initialization failed rc=0x%08x\n",
                 (unsigned int)rc);
    (void)kp_native_keyboard_stop();
    return rc;
}

int32_t KP_PUBLIC plugin_unload(int32_t argc, const char *argv[])
{
    (void)argc;
    (void)argv;
    final_printf("[KairoPad][NativeKeyboard] plugin_unload called.\n");
    return kp_native_keyboard_stop();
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
    final_printf("[KairoPad][NativeKeyboard] module_stop called.\n");
    return kp_native_keyboard_stop();
}
