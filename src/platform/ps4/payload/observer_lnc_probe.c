/*
 * KairoPad Safe LNC Observer Probe.
 *
 * Read-only LNC ABI/runtime check for PS4 FW 14.00. This program is built with
 * the custom Safe CRT/RTLD, not the ps4-payload-sdk startup chain.
 *
 * It loads SystemService, UserService, and LncUtil directly, initializes
 * UserService/LncUtil, then samples only:
 *   - sceSystemServiceGetAppIdOfBigApp()
 *   - sceLncUtilGetAppTitleId(app_id, guarded_title_buffer)
 *   - sceLncUtilGetAppId(title_id)
 *   - optional Dlsym-only presence check for sceLncUtilIsAppLaunched
 *
 * It does not launch, suspend, resume, focus, kill, or otherwise change app
 * state. IsAppSuspended and LncUtilTerminate are deliberately not called. The
 * optional IsAppLaunched candidate is resolved but not invoked because its
 * native PS4 FW 14.00 ABI is not independently established. Output guards
 * protect the no-size GetAppTitleId buffer.
 */
#include "xcp_log.h"

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KP_PROBE_SECONDS       180u
#define KP_PROBE_INTERVAL_US   1000000u
#define KP_APP_ID_NONE         0xFFFFFFFFu
#define KP_BIG_APP_ID_MASK     0xFF000000u
#define KP_BIG_APP_ID_TAG      0x60000000u
#define KP_USER_ALREADY_INITIALIZED 0x80960003u
#define KP_USER_PRIORITY        0x2BCu
#define KP_GUARD_WORDS          4u
#define KP_GUARD_VALUE          0xC0DEC0DEu
#define KP_OUTPUT_SENTINEL      0xA5A5A5A5u
#define KP_TITLE_CAPACITY       64u

#define KP_LOG_PREFIX "[KairoPad][SAFE-LNC-PROBE]"

typedef int32_t (*KpUserServiceInitializeFn)(void *params);
typedef int32_t (*KpUserServiceTerminateFn)(void);
typedef int32_t (*KpLncInitializeFn)(void);
typedef int32_t (*KpGetBigAppIdFn)(void);
typedef int32_t (*KpGetAppTitleIdFn)(uint32_t app_id, char *title_id);
typedef int32_t (*KpGetAppIdFn)(const char *title_id);

typedef struct KpGuardedTitle {
    uint32_t before[KP_GUARD_WORDS];
    char value[KP_TITLE_CAPACITY];
    uint32_t after[KP_GUARD_WORDS];
} KpGuardedTitle;

static int g_user_service_owned;

static int32_t kp_load_module(const char *path, const char *label)
{
    int32_t handle;

    handle = (int32_t)sceKernelLoadStartModule(path, 0, NULL, 0, NULL, NULL);
    printf(KP_LOG_PREFIX " load %s handle=0x%08x (%d) path=%s\n",
           label, (unsigned int)handle, (int)handle, path);
    return handle;
}

static int32_t kp_resolve(int32_t module, const char *name, void **address)
{
    int32_t rc;

    if (module <= 0 || name == NULL || address == NULL)
        return -1;

    *address = NULL;
    rc = (int32_t)sceKernelDlsym(module, name, address);
    printf(KP_LOG_PREFIX " dlsym %s rc=0x%08x address=%p\n",
           name, (unsigned int)rc, *address);
    if (rc != 0 || *address == NULL)
        return rc != 0 ? rc : -1;
    return 0;
}

static int32_t kp_load_optional_lnc_module(void)
{
    int32_t handle;

    handle = kp_load_module(
        "/system/common/lib/libSceLncUtil.sprx", "LncUtil (optional path)");
    if (handle > 0)
        return handle;

    handle = (int32_t)sceKernelLoadStartModule(
        "libSceLncUtil.sprx", 0, NULL, 0, NULL, NULL);
    printf(KP_LOG_PREFIX " load LncUtil (optional module-name fallback) handle=0x%08x (%d)\n",
           (unsigned int)handle, (int)handle);
    return handle;
}

static int32_t kp_resolve_either(int32_t first, int32_t second,
                                 const char *name, void **address)
{
    if (kp_resolve(first, name, address) == 0)
        return 0;
    return kp_resolve(second, name, address);
}

static int kp_is_big_app_id(uint32_t app_id)
{
    return (app_id & KP_BIG_APP_ID_MASK) == KP_BIG_APP_ID_TAG;
}

static void kp_guarded_title_init(KpGuardedTitle *guarded)
{
    size_t i;

    memset(guarded, 0xA5, sizeof(*guarded));
    for (i = 0u; i < KP_GUARD_WORDS; ++i) {
        guarded->before[i] = KP_GUARD_VALUE;
        guarded->after[i] = KP_GUARD_VALUE;
    }
}

static int kp_guarded_title_guards_ok(const KpGuardedTitle *guarded)
{
    size_t i;

    for (i = 0u; i < KP_GUARD_WORDS; ++i) {
        if (guarded->before[i] != KP_GUARD_VALUE ||
            guarded->after[i] != KP_GUARD_VALUE)
            return 0;
    }
    return 1;
}

static int kp_title_is_valid(const char *title, size_t capacity)
{
    size_t i;

    if (title == NULL || capacity == 0u)
        return 0;

    for (i = 0u; i < capacity; ++i) {
        unsigned char ch = (unsigned char)title[i];
        if (ch == '\0')
            return i > 0u;
        if (!((ch >= (unsigned char)'A' && ch <= (unsigned char)'Z') ||
              (ch >= (unsigned char)'0' && ch <= (unsigned char)'9') ||
              ch == (unsigned char)'_'))
            return 0;
    }
    return 0;
}

static void kp_shutdown(KpUserServiceTerminateFn user_terminate)
{
    /* Do not call LncUtilTerminate until its shared/global ownership semantics
     * are established. UserService is terminated only when this probe owned
     * the successful initialization. */
    if (g_user_service_owned && user_terminate != NULL) {
        int32_t rc = user_terminate();
        printf(KP_LOG_PREFIX " UserService terminate rc=0x%08x\n",
               (unsigned int)rc);
    }
    g_user_service_owned = 0;
}

int main(int argc, char **argv, char **envp)
{
    int32_t system_module;
    int32_t user_module;
    int32_t lnc_module = -1;
    int32_t rc;
    uint32_t user_priority = KP_USER_PRIORITY;
    void *address = NULL;
    KpUserServiceInitializeFn user_initialize = NULL;
    KpUserServiceTerminateFn user_terminate = NULL;
    KpLncInitializeFn lnc_initialize = NULL;
    KpGetBigAppIdFn get_big_app_id = NULL;
    KpGetAppTitleIdFn get_app_title_id = NULL;
    KpGetAppIdFn get_app_id = NULL;
    void *is_app_launched_address = NULL;
    uint32_t sample;

    (void)argc;
    (void)argv;
    (void)envp;

    rc = xcp_log_open();
    printf(KP_LOG_PREFIX " Starting read-only LNC ABI probe. log_open_rc=%d; duration=%u seconds. No app state-changing LNC calls, no IsAppSuspended/Terminate, no IPC, no Virtual DS4.\n",
           (int)rc, (unsigned int)KP_PROBE_SECONDS);

    system_module = kp_load_module(
        "/system/common/lib/libSceSystemService.sprx", "SystemService");
    if (system_module <= 0)
        goto fail;

    user_module = kp_load_module(
        "/system/common/lib/libSceUserService.sprx", "UserService");
    if (user_module <= 0)
        goto fail;

    address = NULL;
    if (kp_resolve(system_module, "sceSystemServiceGetAppIdOfBigApp",
                   &address) != 0)
        goto fail;
    get_big_app_id = (KpGetBigAppIdFn)address;

    address = NULL;
    if (kp_resolve(user_module, "sceUserServiceInitialize", &address) != 0)
        goto fail;
    user_initialize = (KpUserServiceInitializeFn)address;

    address = NULL;
    if (kp_resolve(user_module, "sceUserServiceTerminate", &address) == 0)
        user_terminate = (KpUserServiceTerminateFn)address;

    rc = user_initialize(&user_priority);
    printf(KP_LOG_PREFIX " sceUserServiceInitialize(priority=0x%08x) rc=0x%08x\n",
           (unsigned int)user_priority, (unsigned int)rc);
    if (rc == 0)
        g_user_service_owned = 1;
    else if ((uint32_t)rc != KP_USER_ALREADY_INITIALIZED)
        goto fail;

    /* Load the optional LNC module only after UserService is initialized. */
    lnc_module = kp_load_optional_lnc_module();
    if (lnc_module <= 0) {
        printf(KP_LOG_PREFIX " LncUtil standalone module unavailable; resolving LNC exports from SystemService only.\n");
        lnc_module = -1;
    }

    address = NULL;
    if (kp_resolve_either(system_module, lnc_module,
                          "sceLncUtilInitialize", &address) != 0)
        goto fail;
    lnc_initialize = (KpLncInitializeFn)address;

    address = NULL;
    if (kp_resolve_either(system_module, lnc_module,
                          "sceLncUtilGetAppTitleId", &address) == 0)
        get_app_title_id = (KpGetAppTitleIdFn)address;

    address = NULL;
    if (kp_resolve_either(system_module, lnc_module,
                          "sceLncUtilGetAppId", &address) == 0)
        get_app_id = (KpGetAppIdFn)address;

    address = NULL;
    if (kp_resolve_either(system_module, lnc_module,
                          "sceLncUtilIsAppLaunched",
                          &is_app_launched_address) != 0)
        is_app_launched_address = NULL;

    rc = lnc_initialize();
    printf(KP_LOG_PREFIX " sceLncUtilInitialize() rc=0x%08x\n",
           (unsigned int)rc);
    if (rc != 0)
        goto fail;

    printf(KP_LOG_PREFIX " ABI assumptions under test: GetAppTitleId(uint32_t,char*), GetAppId(const char*) -> int32_t. LNC exports are resolved SystemService-first; standalone LncUtil is optional.\n");
    printf(KP_LOG_PREFIX " availability: GetAppTitleId=%s GetAppId=%s IsAppLaunched_symbol=%s (Dlsym only; not called)\n",
           get_app_title_id != NULL ? "Y" : "N",
           get_app_id != NULL ? "Y" : "N",
           is_app_launched_address != NULL ? "Y" : "N");
    printf(KP_LOG_PREFIX " Test sequence: HOME idle -> launch game -> HOME -> return to game -> Quick Menu -> close Quick Menu -> close game; about 20 seconds each.\n");

    for (sample = 0u; sample <= KP_PROBE_SECONDS; ++sample) {
        int32_t big_app_result = get_big_app_id();
        uint32_t big_app_id = (uint32_t)big_app_result;

        if (big_app_result == -1 || big_app_id == KP_APP_ID_NONE) {
            printf(KP_LOG_PREFIX " sample=0x%03x big=ffffffff state=NO_BIG_APP title_query=SKIPPED\n",
                   (unsigned int)sample);
        } else if (!kp_is_big_app_id(big_app_id)) {
            printf(KP_LOG_PREFIX " sample=0x%03x big=%08x state=INVALID_BIG_APP_ID title_query=SKIPPED\n",
                   (unsigned int)sample, (unsigned int)big_app_id);
        } else {
            KpGuardedTitle title_guarded;
            int32_t title_rc = -1;
            int title_guards_ok = 0;
            int title_valid = 0;
            int32_t app_id_result = (int32_t)KP_APP_ID_NONE;
            kp_guarded_title_init(&title_guarded);
            if (get_app_title_id != NULL) {
                title_rc = get_app_title_id(big_app_id, title_guarded.value);
                title_guards_ok = kp_guarded_title_guards_ok(&title_guarded);
                title_valid = title_guards_ok &&
                              kp_title_is_valid(title_guarded.value,
                                                sizeof(title_guarded.value));
            }

            if (title_rc == 0 && title_valid) {
                if (get_app_id != NULL)
                    app_id_result = get_app_id(title_guarded.value);
            }

            printf(KP_LOG_PREFIX " sample=0x%03x big=%08x title_rc=%08x title_guard=%c title_valid=%c title=%s app_id=%08x app_match=%c\n",
                   (unsigned int)sample,
                   (unsigned int)big_app_id,
                   (unsigned int)title_rc,
                   title_guards_ok ? 'Y' : 'N',
                   title_valid ? 'Y' : 'N',
                   title_valid ? title_guarded.value : "<invalid>",
                   (unsigned int)app_id_result,
                   get_app_id != NULL && title_valid &&
                       ((uint32_t)app_id_result == big_app_id) ? 'Y' : '?');
        }

        if (sample < KP_PROBE_SECONDS)
            sceKernelUsleep(KP_PROBE_INTERVAL_US);
    }

    printf(KP_LOG_PREFIX " Sampling complete. No application state-changing API was called.\n");
    kp_shutdown(user_terminate);
    xcp_log_close();
    return 0;

fail:
    printf(KP_LOG_PREFIX " ERROR: probe initialization or required export resolution failed; no sampling performed.\n");
    kp_shutdown(user_terminate);
    xcp_log_close();
    return 1;
}
