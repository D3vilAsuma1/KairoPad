/*
 * KairoPad ObserverProbe v5: conservative SystemService lifecycle sampling.
 *
 * Target observations retained from the console:
 * - sceSystemServiceGetAppIdOfBigApp resolves and returns a title ID while a
 *   Big App is in front; it returned 0xffffffff when no Big App was reported.
 * - sceSystemServiceGetAppStatus resolves and has previously returned three
 *   32-bit words with intact adjacent guards. Their meanings remain opaque.
 * - sceSystemServiceGetAppIdOfMiniApp is declared parameterless in OpenOrbis;
 *   v4 resolved and called it, but it returned 0xffffffff in the supplied run.
 *
 * IMPORTANT v4 finding:
 * - Calling sceSystemServiceGetStatus with a guessed one-pointer ABI and a
 *   32-byte buffer produced a successful return code but changed bytes beyond
 *   the hypothesized 9-byte layout and corrupted the outer guard. This probe
 *   therefore resolves GetStatus only; it DOES NOT call it.
 * - Unknown lifecycle APIs (IsAppSuspended, GetAppFocusedAppStatus,
 *   GetLocalProcessStatusList, GetAppType, and CPU-mode query) remain
 *   Dlsym-only. No LncUtil, IPC, or Virtual DS4 is used.
 */
#include "xcp_log.h"

#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KP_PROBE_SECONDS       180u
#define KP_PROBE_INTERVAL_US   1000000u
#define KP_STATUS_WORDS        3u
#define KP_GUARD_WORDS         2u
#define KP_GUARD_VALUE         0xC0DEC0DEu
#define KP_STATUS_SENTINEL     0xA5A5A5A5u

typedef int32_t (*KpGetBigAppIdFn)(void);
typedef int32_t (*KpGetAppStatusFn)(void *status_out);
typedef int32_t (*KpGetMiniAppIdFn)(void);

typedef struct KpStatusGuarded {
    uint32_t before[KP_GUARD_WORDS];
    uint32_t words[KP_STATUS_WORDS];
    uint32_t after[KP_GUARD_WORDS];
} KpStatusGuarded;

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
    for (i = 0; i < KP_GUARD_WORDS; ++i) {
        guarded->before[i] = KP_GUARD_VALUE;
        guarded->after[i] = KP_GUARD_VALUE;
    }
    for (i = 0; i < KP_STATUS_WORDS; ++i)
        guarded->words[i] = KP_STATUS_SENTINEL;
}

static int kp_status_guards_ok(const KpStatusGuarded *guarded)
{
    size_t i;
    for (i = 0; i < KP_GUARD_WORDS; ++i) {
        if (guarded->before[i] != KP_GUARD_VALUE ||
            guarded->after[i] != KP_GUARD_VALUE)
            return 0;
    }
    return 1;
}

static void kp_probe_one_sample(uint32_t sample,
                                KpGetBigAppIdFn get_big_app_id,
                                KpGetAppStatusFn get_app_status,
                                KpGetMiniAppIdFn get_mini_app_id)
{
    KpStatusGuarded app_status_guarded;
    int32_t big_app_rc;
    int32_t app_status_rc;
    int32_t mini_app_id = (int32_t)0xFFFFFFFFu;
    int app_guards_ok;

    big_app_rc = get_big_app_id();

    kp_status_guard_init(&app_status_guarded);
    app_status_rc = get_app_status((void *)app_status_guarded.words);
    /* Check immediately, before making any other SystemService calls. */
    app_guards_ok = kp_status_guards_ok(&app_status_guarded);

    if (get_mini_app_id != NULL)
        mini_app_id = get_mini_app_id();

    printf("[KairoPad][OBSERVER-PROBE] sample=0x%08x big=%08x mini=%08x app_rc=%08x app=[%08x,%08x,%08x] app_guard=%c getstatus_call=SKIPPED\n",
           (unsigned int)sample,
           (unsigned int)big_app_rc,
           (unsigned int)mini_app_id,
           (unsigned int)app_status_rc,
           (unsigned int)app_status_guarded.words[0],
           (unsigned int)app_status_guarded.words[1],
           (unsigned int)app_status_guarded.words[2],
           app_guards_ok ? 'Y' : 'N');
}

int main(int argc, char **argv, char **envp)
{
    int32_t module;
    int32_t log_rc;
    void *address = NULL;
    KpGetBigAppIdFn get_big_app_id = NULL;
    KpGetAppStatusFn get_app_status = NULL;
    KpGetMiniAppIdFn get_mini_app_id = NULL;
    uint32_t sample;
    size_t optional_index;
    static const char *const optional_symbols[] = {
        "sceSystemServiceGetStatus",
        "sceSystemServiceIsAppSuspended",
        "sceSystemServiceIsShellUiFgAndGameBgCpuMode",
        "sceSystemServiceGetAppFocusedAppStatus",
        "sceSystemServiceGetLocalProcessStatusList",
        "sceSystemServiceGetAppType",
        "sceSystemServiceGetAppIdOfMiniApp"
    };

    (void)argc;
    (void)argv;
    (void)envp;

    log_rc = xcp_log_open();
    printf("[KairoPad][OBSERVER-PROBE] Starting v5. log_open_rc=%d. Conservative read-only SystemService sampling for %u seconds; GetStatus is Dlsym-only (NOT CALLED) due v4 guard corruption; no LncUtil, IPC, or Virtual DS4.\n",
           (int)log_rc, (unsigned int)KP_PROBE_SECONDS);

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

    printf("[KairoPad][OBSERVER-PROBE] Active v5 calls: GetAppIdOfBigApp, GetAppStatus (3-word guarded buffer), and parameterless GetAppIdOfMiniApp when resolved. GetStatus/IsAppSuspended/GetAppFocusedAppStatus/GetLocalProcessStatusList/GetAppType/CPU-mode query are NOT CALLED.\n");
    printf("[KairoPad][OBSERVER-PROBE] Begin sampling. Use HOME idle -> launch game -> Quick Menu overlay -> return to game -> HOME screen while keeping game suspended -> resume game -> close game.\n");

    for (sample = 0u; sample <= KP_PROBE_SECONDS; ++sample) {
        kp_probe_one_sample(sample, get_big_app_id, get_app_status,
                            get_mini_app_id);
        if (sample < KP_PROBE_SECONDS)
            sceKernelUsleep(KP_PROBE_INTERVAL_US);
    }

    printf("[KairoPad][OBSERVER-PROBE] Sampling complete. No unknown lifecycle API was invoked; no app state was changed.\n");
    xcp_log_close();
    return 0;
}
