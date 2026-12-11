/*
 * KairoPad ObserverProbe v6: guarded SystemService lifecycle sampling.
 *
 * The v5 probe is intentionally kept unchanged. This separate source adds
 * two calls whose ABIs were derived from the user's FW 14.00
 * libSceSystemService.sprx upload (SHA256:
 * 8da1f5400e229ba5e58949c5be47d92387b45daacadb61c0b179ca40eaefa166):
 *
 * - sceSystemServiceGetAppFocusedAppStatus: one output pointer; the wrapper
 *   copies exactly three 32-bit words (12 bytes) to it.
 * - sceSystemServiceIsAppSuspended: first argument is the app ID in EDI;
 *   second argument is an output pointer in RSI. The helper performs a
 *   one-byte store through that pointer. Use uint8_t*, not int32_t*.
 *
 * The Dlsym addresses observed on the console map to these entry points using
 * a common module load bias of 0x80c5bc000, cross-checked against the
 * GetAppStatus and GetAppFocusedAppStatus wrappers. The three status words
 * returned by GetAppFocusedAppStatus remain opaque and are logged verbatim.
 *
 * GetStatus remains Dlsym-only because the earlier guessed ABI corrupted its
 * guard. No LncUtil, KairoPad IPC, or Virtual DS4 operation is used here.
 */
#include "xcp_log.h"

#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KP_PROBE_SECONDS       180u
#define KP_PROBE_INTERVAL_US   1000000u
#define KP_STATUS_WORDS        3u
#define KP_GUARD_WORDS         2u
#define KP_GUARD_VALUE         0xC0DEC0DEu
#define KP_STATUS_SENTINEL     0xA5A5A5A5u
#define KP_BOOL_SENTINEL       0xA5u
#define KP_NO_CALL_RC          0xFFFFFFFFu

#define KP_APP_ID_MASK         0xFF000000u
#define KP_BIG_APP_ID_PREFIX   0x60000000u

typedef int32_t (*KpGetBigAppIdFn)(void);
typedef int32_t (*KpGetAppStatusFn)(void *status_out);
typedef int32_t (*KpGetMiniAppIdFn)(void);
typedef int32_t (*KpGetFocusedAppStatusFn)(void *status_out);
typedef int32_t (*KpIsAppSuspendedFn)(int32_t app_id,
                                      uint8_t *suspended_out);

typedef struct KpStatusGuarded {
    uint32_t before[KP_GUARD_WORDS];
    uint32_t words[KP_STATUS_WORDS];
    uint32_t after[KP_GUARD_WORDS];
} KpStatusGuarded;

typedef struct KpBoolGuarded {
    uint32_t before[KP_GUARD_WORDS];
    uint8_t value;
    uint8_t padding[3];
    uint32_t after[KP_GUARD_WORDS];
} KpBoolGuarded;

_Static_assert(offsetof(KpStatusGuarded, words) == 8u,
               "focused/app status output must start after 8-byte guard");
_Static_assert(offsetof(KpStatusGuarded, after) == 20u,
               "focused/app status output must occupy exactly 12 bytes");
_Static_assert(offsetof(KpBoolGuarded, value) == 8u,
               "suspended output must start after 8-byte guard");
_Static_assert(offsetof(KpBoolGuarded, after) == 12u,
               "suspended output must occupy exactly one byte plus 3 sentinels");

static int32_t kp_probe_load_system_service(void)
{
    int32_t rc;

#ifdef KP_SAFE_OBSERVER
    /* Safe mode deliberately avoids the Sysmodule internal loader. */
    rc = (int32_t)sceKernelLoadStartModule(
        "/system/common/lib/libSceSystemService.sprx",
        0, NULL, 0, NULL, NULL);
    printf("[KairoPad][SAFE-OBSERVER] direct SystemService load handle=0x%08x (%d)\n",
           (unsigned int)rc, (int)rc);
    return rc;
#else
    rc = (int32_t)sceSysmoduleLoadModuleInternal(
        ORBIS_SYSMODULE_INTERNAL_SYSTEM_SERVICE);
    printf("[KairoPad][OBSERVER-PROBE] LoadModuleInternal(SystemService)=0x%08x\n",
           (unsigned int)rc);

    rc = (int32_t)sceKernelLoadStartModule(
        "/system/common/lib/libSceSystemService.sprx",
        0, NULL, 0, NULL, NULL);
    printf("[KairoPad][OBSERVER-PROBE] load SystemService handle=0x%08x (%d)\n",
           (unsigned int)rc, (int)rc);
    if (rc > 0)
        return rc;

    rc = (int32_t)sceKernelLoadStartModule(
        "libSceSystemService.sprx", 0, NULL, 0, NULL, NULL);
    printf("[KairoPad][OBSERVER-PROBE] load SystemService fallback handle=0x%08x (%d)\n",
           (unsigned int)rc, (int)rc);
    return rc;
#endif
}

static int32_t kp_probe_resolve(int32_t module, const char *name,
                                void **address)
{
    int32_t rc;

    if (module <= 0 || name == NULL || address == NULL)
        return -1;

    *address = NULL;
    rc = (int32_t)sceKernelDlsym(module, name, address);
    printf("[KairoPad][OBSERVER-PROBE] dlsym %s rc=0x%08x address=%p\n",
           name, (unsigned int)rc, *address);
    if (rc != 0 || *address == NULL)
        return rc != 0 ? rc : -1;

    return 0;
}

static void kp_probe_check_optional_symbol(int32_t module, const char *name)
{
    void *address = NULL;
    int32_t rc;

    rc = (int32_t)sceKernelDlsym(module, name, &address);
    printf("[KairoPad][OBSERVER-PROBE] optional-dlsym symbol=%s rc=0x%08x address=%p\n",
           name, (unsigned int)rc, address);
}

static void kp_status_guard_init(KpStatusGuarded *guarded)
{
    size_t i;

    for (i = 0u; i < KP_GUARD_WORDS; ++i) {
        guarded->before[i] = KP_GUARD_VALUE;
        guarded->after[i] = KP_GUARD_VALUE;
    }
    for (i = 0u; i < KP_STATUS_WORDS; ++i)
        guarded->words[i] = KP_STATUS_SENTINEL;
}

static int kp_status_guards_ok(const KpStatusGuarded *guarded)
{
    size_t i;

    for (i = 0u; i < KP_GUARD_WORDS; ++i) {
        if (guarded->before[i] != KP_GUARD_VALUE ||
            guarded->after[i] != KP_GUARD_VALUE)
            return 0;
    }

    return 1;
}

static void kp_bool_guard_init(KpBoolGuarded *guarded)
{
    size_t i;

    for (i = 0u; i < KP_GUARD_WORDS; ++i) {
        guarded->before[i] = KP_GUARD_VALUE;
        guarded->after[i] = KP_GUARD_VALUE;
    }
    guarded->value = KP_BOOL_SENTINEL;
    for (i = 0u; i < sizeof(guarded->padding); ++i)
        guarded->padding[i] = KP_BOOL_SENTINEL;
}

static int kp_bool_guards_ok(const KpBoolGuarded *guarded)
{
    size_t i;

    for (i = 0u; i < KP_GUARD_WORDS; ++i) {
        if (guarded->before[i] != KP_GUARD_VALUE ||
            guarded->after[i] != KP_GUARD_VALUE)
            return 0;
    }
    for (i = 0u; i < sizeof(guarded->padding); ++i) {
        if (guarded->padding[i] != KP_BOOL_SENTINEL)
            return 0;
    }

    return 1;
}

static int kp_is_valid_big_app_id(int32_t app_id)
{
    return (((uint32_t)app_id & KP_APP_ID_MASK) == KP_BIG_APP_ID_PREFIX);
}

static void kp_probe_one_sample_v6(uint32_t sample,
                                   KpGetBigAppIdFn get_big_app_id,
                                   KpGetAppStatusFn get_app_status,
                                   KpGetMiniAppIdFn get_mini_app_id,
                                   KpGetFocusedAppStatusFn get_focused_status,
                                   KpIsAppSuspendedFn is_app_suspended)
{
    KpStatusGuarded app_status_guarded;
    KpStatusGuarded focus_status_guarded;
    KpBoolGuarded suspended_guarded;
    int32_t big_app_id;
    int32_t app_status_rc;
    int32_t focus_status_rc = (int32_t)KP_NO_CALL_RC;
    int32_t suspended_rc = (int32_t)KP_NO_CALL_RC;
    int32_t mini_app_id = (int32_t)KP_NO_CALL_RC;
    int app_guards_ok;
    int focus_call = 0;
    int focus_guards_ok;
    int focus_value_valid;
    int suspended_call = 0;
    int suspended_guards_ok;
    int suspended_output_check;

    big_app_id = get_big_app_id();

    kp_status_guard_init(&app_status_guarded);
    app_status_rc = get_app_status((void *)app_status_guarded.words);
    app_guards_ok = kp_status_guards_ok(&app_status_guarded);

    kp_status_guard_init(&focus_status_guarded);
    if (get_focused_status != NULL) {
        focus_status_rc = get_focused_status(
            (void *)focus_status_guarded.words);
        focus_call = 1;
    }
    focus_guards_ok = kp_status_guards_ok(&focus_status_guarded);
    focus_value_valid = focus_call && focus_status_rc == 0 &&
                        focus_guards_ok;

    if (get_mini_app_id != NULL)
        mini_app_id = get_mini_app_id();

    kp_bool_guard_init(&suspended_guarded);
    if (is_app_suspended != NULL && kp_is_valid_big_app_id(big_app_id)) {
        suspended_rc = is_app_suspended(big_app_id,
                                        &suspended_guarded.value);
        suspended_call = 1;
    }
    suspended_guards_ok = kp_bool_guards_ok(&suspended_guarded);
    suspended_output_check = suspended_call && suspended_rc == 0 &&
                            suspended_guards_ok &&
                            suspended_guarded.value <= 1u;

    printf("[KairoPad][OBSERVER-PROBE] sample=0x%08x big=%08x mini=%08x app_rc=%08x app=[%08x,%08x,%08x] app_guard=%c\n",
           (unsigned int)sample,
           (unsigned int)big_app_id,
           (unsigned int)mini_app_id,
           (unsigned int)app_status_rc,
           (unsigned int)app_status_guarded.words[0],
           (unsigned int)app_status_guarded.words[1],
           (unsigned int)app_status_guarded.words[2],
           app_guards_ok ? 'Y' : 'N');

    printf("[KairoPad][OBSERVER-PROBE] sample=0x%08x focus_call=%c focus_rc=%08x focus=[%08x,%08x,%08x] focus_guard=%c focus_valid=%c suspend_call=%c suspend_rc=%08x suspend=%02x suspend_guard=%c suspend_output_check=%c\n",
           (unsigned int)sample,
           focus_call ? 'Y' : 'N',
           (unsigned int)focus_status_rc,
           (unsigned int)focus_status_guarded.words[0],
           (unsigned int)focus_status_guarded.words[1],
           (unsigned int)focus_status_guarded.words[2],
           focus_guards_ok ? 'Y' : 'N',
           focus_value_valid ? 'Y' : 'N',
           suspended_call ? 'Y' : 'N',
           (unsigned int)suspended_rc,
           (unsigned int)suspended_guarded.value,
           suspended_guards_ok ? 'Y' : 'N',
           suspended_output_check ? 'Y' : 'N');
}

int main(int argc, char **argv, char **envp)
{
    int32_t module;
    int32_t log_rc;
    void *address = NULL;
    KpGetBigAppIdFn get_big_app_id = NULL;
    KpGetAppStatusFn get_app_status = NULL;
    KpGetMiniAppIdFn get_mini_app_id = NULL;
    KpGetFocusedAppStatusFn get_focused_status = NULL;
    KpIsAppSuspendedFn is_app_suspended = NULL;
    uint32_t sample;
    size_t optional_index;
    static const char *const optional_symbols[] = {
        "sceSystemServiceGetStatus",
        "sceSystemServiceGetLocalProcessStatusList",
        "sceSystemServiceGetAppType",
        "sceSystemServiceIsShellUiFgAndGameBgCpuMode"
    };

    (void)argc;
    (void)argv;
    (void)envp;

    log_rc = xcp_log_open();
    printf("[KairoPad][OBSERVER-PROBE] Starting v6. log_open_rc=%d. Guarded FW 14.00 ABI probes for GetAppFocusedAppStatus (12-byte output) and IsAppSuspended (app ID + one-byte output); no LncUtil, KairoPad IPC, or Virtual DS4.\n",
           (int)log_rc);

    module = kp_probe_load_system_service();
    if (module <= 0) {
        printf("[KairoPad][OBSERVER-PROBE] ERROR: SystemService module unavailable; stopping.\n");
        xcp_log_close();
        return 1;
    }

    if (kp_probe_resolve(module, "sceSystemServiceGetAppIdOfBigApp",
                         &address) != 0) {
        printf("[KairoPad][OBSERVER-PROBE] ERROR: GetAppIdOfBigApp unavailable; stopping.\n");
        xcp_log_close();
        return 1;
    }
    get_big_app_id = (KpGetBigAppIdFn)address;

    address = NULL;
    if (kp_probe_resolve(module, "sceSystemServiceGetAppStatus",
                         &address) != 0) {
        printf("[KairoPad][OBSERVER-PROBE] ERROR: GetAppStatus unavailable; stopping.\n");
        xcp_log_close();
        return 1;
    }
    get_app_status = (KpGetAppStatusFn)address;

    address = NULL;
    if (kp_probe_resolve(module, "sceSystemServiceGetAppFocusedAppStatus",
                         &address) == 0) {
        get_focused_status = (KpGetFocusedAppStatusFn)address;
    } else {
        printf("[KairoPad][OBSERVER-PROBE] WARNING: GetAppFocusedAppStatus unavailable; guarded call disabled.\n");
    }

    address = NULL;
    if (kp_probe_resolve(module, "sceSystemServiceIsAppSuspended",
                         &address) == 0) {
        is_app_suspended = (KpIsAppSuspendedFn)address;
    } else {
        printf("[KairoPad][OBSERVER-PROBE] WARNING: IsAppSuspended unavailable; guarded call disabled.\n");
    }

    printf("[KairoPad][OBSERVER-PROBE] --- Additional lifecycle/status symbols (Dlsym only; none called here) ---\n");
    for (optional_index = 0u;
         optional_index < sizeof(optional_symbols) / sizeof(optional_symbols[0]);
         ++optional_index) {
        kp_probe_check_optional_symbol(module, optional_symbols[optional_index]);
    }

    address = NULL;
    if (kp_probe_resolve(module, "sceSystemServiceGetAppIdOfMiniApp",
                         &address) == 0) {
        get_mini_app_id = (KpGetMiniAppIdFn)address;
    }

    printf("[KairoPad][OBSERVER-PROBE] Active v6 calls: GetAppIdOfBigApp, GetAppStatus (3-word guard), GetAppFocusedAppStatus (3-word guard), GetAppIdOfMiniApp when resolved, and IsAppSuspended only for a valid 0x60000000-family Big App ID (one-byte guard). GetStatus/LocalProcessStatusList/GetAppType/CPU-mode query are NOT CALLED.\n");
    printf("[KairoPad][OBSERVER-PROBE] Begin sampling. Use HOME idle -> launch game -> HOME with game suspended -> return to game -> Quick Menu -> close Quick Menu -> close game.\n");

    for (sample = 0u; sample <= KP_PROBE_SECONDS; ++sample) {
        kp_probe_one_sample_v6(sample, get_big_app_id, get_app_status,
                               get_mini_app_id, get_focused_status,
                               is_app_suspended);
        if (sample < KP_PROBE_SECONDS)
            sceKernelUsleep(KP_PROBE_INTERVAL_US);
    }

    printf("[KairoPad][OBSERVER-PROBE] Sampling complete. Unknown lifecycle APIs were not called; no app state was intentionally changed.\n");
    xcp_log_close();
    return 0;
}
