/*
 * KairoPad Safe Observer v7: transition-only Big-App/focused-status probe.
 *
 * v5 and v6 remain separate and unchanged. v7 keeps the known guarded
 * GetAppStatus query as a raw comparison, adds the already-tested
 * GetAppFocusedAppStatus query, and removes the semantically ambiguous
 * IsAppSuspended query entirely.
 *
 * No meaning is assigned to the three returned status words. In particular,
 * focus_word0_eq_big only reports an exact raw equality comparison between
 * word zero of the focused-status tuple and GetAppIdOfBigApp; it is not a
 * claim that undocumented status fields have been decoded.
 *
 * The probe logs an initial observation and then only when one of the raw
 * observations changes. It does not use LncUtil, KairoPad IPC, Virtual DS4,
 * kernel patches, privilege changes, or process-context changes.
 */
#include "xcp_log.h"

#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define KP_PROBE_SECONDS       180u
#define KP_PROBE_INTERVAL_US   1000000u
#define KP_STATUS_WORDS        3u
#define KP_GUARD_WORDS         2u
#define KP_GUARD_VALUE         0xC0DEC0DEu
#define KP_STATUS_SENTINEL     0xA5A5A5A5u
#define KP_NO_CALL_RC          0xFFFFFFFFu

#define KP_CHANGE_BIG_ID       0x01u
#define KP_CHANGE_APP_STATUS   0x02u
#define KP_CHANGE_FOCUS_STATUS 0x04u

typedef int32_t (*KpGetBigAppIdFn)(void);
typedef int32_t (*KpGetAppStatusFn)(void *status_out);
typedef int32_t (*KpGetFocusedAppStatusFn)(void *status_out);

typedef struct KpStatusGuarded {
    uint32_t before[KP_GUARD_WORDS];
    uint32_t words[KP_STATUS_WORDS];
    uint32_t after[KP_GUARD_WORDS];
} KpStatusGuarded;

typedef struct KpObservation {
    int32_t big_app_id;
    int32_t app_status_rc;
    uint32_t app_status_words[KP_STATUS_WORDS];
    int app_status_guard_ok;
    int32_t focus_status_rc;
    uint32_t focus_status_words[KP_STATUS_WORDS];
    int focus_call;
    int focus_guard_ok;
    int focus_valid;
} KpObservation;

_Static_assert(offsetof(KpStatusGuarded, words) == 8u,
               "status output must start after 8-byte guard");
_Static_assert(offsetof(KpStatusGuarded, after) == 20u,
               "status output must occupy exactly 12 bytes");

static int32_t kp_probe_load_system_service(void)
{
#ifdef KP_SAFE_OBSERVER
    int32_t rc;

    /* Safe mode deliberately avoids the Sysmodule internal loader. */
    rc = (int32_t)sceKernelLoadStartModule(
        "/system/common/lib/libSceSystemService.sprx",
        0, NULL, 0, NULL, NULL);
    printf("[KairoPad][SAFE-OBSERVER-v7] direct SystemService load handle=0x%08x (%d)\n",
           (unsigned int)rc, (int)rc);
    return rc;
#else
    return -1;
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
    printf("[KairoPad][SAFE-OBSERVER-v7] dlsym %s rc=0x%08x address=%p\n",
           name, (unsigned int)rc, *address);
    if (rc != 0 || *address == NULL)
        return rc != 0 ? rc : -1;

    return 0;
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

static void kp_copy_words(uint32_t destination[KP_STATUS_WORDS],
                          const uint32_t source[KP_STATUS_WORDS])
{
    destination[0] = source[0];
    destination[1] = source[1];
    destination[2] = source[2];
}

static void kp_observe(KpObservation *observation,
                       KpGetBigAppIdFn get_big_app_id,
                       KpGetAppStatusFn get_app_status,
                       KpGetFocusedAppStatusFn get_focused_status)
{
    KpStatusGuarded app_status;
    KpStatusGuarded focus_status;

    observation->big_app_id = get_big_app_id();

    kp_status_guard_init(&app_status);
    observation->app_status_rc = get_app_status((void *)app_status.words);
    /* Check immediately, before the next SystemService call. */
    observation->app_status_guard_ok = kp_status_guards_ok(&app_status);
    kp_copy_words(observation->app_status_words, app_status.words);

    kp_status_guard_init(&focus_status);
    observation->focus_call = 1;
    observation->focus_status_rc = get_focused_status(
        (void *)focus_status.words);
    observation->focus_guard_ok = kp_status_guards_ok(&focus_status);
    observation->focus_valid = observation->focus_call &&
                               observation->focus_status_rc == 0 &&
                               observation->focus_guard_ok;
    kp_copy_words(observation->focus_status_words, focus_status.words);
}

static void kp_observation_copy(KpObservation *destination,
                               const KpObservation *source)
{
    destination->big_app_id = source->big_app_id;
    destination->app_status_rc = source->app_status_rc;
    destination->app_status_words[0] = source->app_status_words[0];
    destination->app_status_words[1] = source->app_status_words[1];
    destination->app_status_words[2] = source->app_status_words[2];
    destination->app_status_guard_ok = source->app_status_guard_ok;
    destination->focus_status_rc = source->focus_status_rc;
    destination->focus_status_words[0] = source->focus_status_words[0];
    destination->focus_status_words[1] = source->focus_status_words[1];
    destination->focus_status_words[2] = source->focus_status_words[2];
    destination->focus_call = source->focus_call;
    destination->focus_guard_ok = source->focus_guard_ok;
    destination->focus_valid = source->focus_valid;
}

static int kp_words_changed(const uint32_t *left, const uint32_t *right)
{
    size_t i;

    for (i = 0u; i < KP_STATUS_WORDS; ++i) {
        if (left[i] != right[i])
            return 1;
    }

    return 0;
}

static unsigned int kp_observation_changes(const KpObservation *previous,
                                           const KpObservation *current)
{
    unsigned int changes = 0u;

    if (previous->big_app_id != current->big_app_id)
        changes |= KP_CHANGE_BIG_ID;

    if (previous->app_status_rc != current->app_status_rc ||
        previous->app_status_guard_ok != current->app_status_guard_ok ||
        kp_words_changed(previous->app_status_words,
                         current->app_status_words)) {
        changes |= KP_CHANGE_APP_STATUS;
    }

    if (previous->focus_call != current->focus_call ||
        previous->focus_status_rc != current->focus_status_rc ||
        previous->focus_guard_ok != current->focus_guard_ok ||
        previous->focus_valid != current->focus_valid ||
        kp_words_changed(previous->focus_status_words,
                         current->focus_status_words)) {
        changes |= KP_CHANGE_FOCUS_STATUS;
    }

    return changes;
}

static void kp_log_observation(uint32_t sample,
                               unsigned int changes,
                               const KpObservation *observation,
                               int initial)
{
    char big_present;
    char focus_matches_big;

    big_present = (uint32_t)observation->big_app_id == KP_NO_CALL_RC ? 'N' : 'Y';
    if (!observation->focus_valid || big_present != 'Y') {
        focus_matches_big = '?';
    } else {
        focus_matches_big =
            observation->focus_status_words[0] ==
                    (uint32_t)observation->big_app_id ? 'Y' : 'N';
    }

    printf("[KairoPad][SAFE-OBSERVER-v7] event=%s sample=0x%03x big_changed=%c app_changed=%c focus_changed=%c big=%08x big_present=%c focus_call=%c focus_rc=%08x focus=[%08x,%08x,%08x] focus_guard=%c focus_valid=%c focus_word0_eq_big=%c app_rc=%08x app=[%08x,%08x,%08x] app_guard=%c\n",
           initial ? "INITIAL" : "STATE_CHANGE",
           (unsigned int)sample,
           (changes & KP_CHANGE_BIG_ID) != 0u ? 'Y' : 'N',
           (changes & KP_CHANGE_APP_STATUS) != 0u ? 'Y' : 'N',
           (changes & KP_CHANGE_FOCUS_STATUS) != 0u ? 'Y' : 'N',
           (unsigned int)observation->big_app_id,
           big_present,
           observation->focus_call ? 'Y' : 'N',
           (unsigned int)observation->focus_status_rc,
           (unsigned int)observation->focus_status_words[0],
           (unsigned int)observation->focus_status_words[1],
           (unsigned int)observation->focus_status_words[2],
           observation->focus_guard_ok ? 'Y' : 'N',
           observation->focus_valid ? 'Y' : 'N',
           focus_matches_big,
           (unsigned int)observation->app_status_rc,
           (unsigned int)observation->app_status_words[0],
           (unsigned int)observation->app_status_words[1],
           (unsigned int)observation->app_status_words[2],
           observation->app_status_guard_ok ? 'Y' : 'N');
}

int main(int argc, char **argv, char **envp)
{
    int32_t module;
    int32_t log_rc;
    void *address = NULL;
    KpGetBigAppIdFn get_big_app_id = NULL;
    KpGetAppStatusFn get_app_status = NULL;
    KpGetFocusedAppStatusFn get_focused_status = NULL;
    KpObservation previous;
    KpObservation current;
    uint32_t sample;
    int have_previous = 0;

    (void)argc;
    (void)argv;
    (void)envp;

    log_rc = xcp_log_open();
    printf("[KairoPad][SAFE-OBSERVER-v7] Starting v7. log_open_rc=%d. Sampling Big-App ID, guarded GetAppStatus comparison and guarded GetAppFocusedAppStatus for %u seconds; transition-only logging. IsAppSuspended is not resolved or called; no LncUtil, IPC, or Virtual DS4.\n",
           (int)log_rc, (unsigned int)KP_PROBE_SECONDS);

    module = kp_probe_load_system_service();
    if (module <= 0) {
        printf("[KairoPad][SAFE-OBSERVER-v7] ERROR: SystemService module unavailable; stopping.\n");
        xcp_log_close();
        return 1;
    }

    if (kp_probe_resolve(module, "sceSystemServiceGetAppIdOfBigApp",
                         &address) != 0) {
        printf("[KairoPad][SAFE-OBSERVER-v7] ERROR: GetAppIdOfBigApp unavailable; stopping.\n");
        xcp_log_close();
        return 1;
    }
    get_big_app_id = (KpGetBigAppIdFn)address;

    address = NULL;
    if (kp_probe_resolve(module, "sceSystemServiceGetAppStatus",
                         &address) != 0) {
        printf("[KairoPad][SAFE-OBSERVER-v7] ERROR: GetAppStatus unavailable; stopping.\n");
        xcp_log_close();
        return 1;
    }
    get_app_status = (KpGetAppStatusFn)address;

    address = NULL;
    if (kp_probe_resolve(module, "sceSystemServiceGetAppFocusedAppStatus",
                         &address) != 0) {
        printf("[KairoPad][SAFE-OBSERVER-v7] ERROR: GetAppFocusedAppStatus unavailable; stopping.\n");
        xcp_log_close();
        return 1;
    }
    get_focused_status = (KpGetFocusedAppStatusFn)address;

    printf("[KairoPad][SAFE-OBSERVER-v7] Active calls only: GetAppIdOfBigApp, GetAppStatus (guarded 12-byte comparison), GetAppFocusedAppStatus (guarded 12-byte tuple). GetStatus and IsAppSuspended are not resolved or called.\n");
    printf("[KairoPad][SAFE-OBSERVER-v7] Test sequence: HOME idle -> launch game -> HOME with game suspended -> return to game -> open Quick Menu -> close Quick Menu -> close game. Keep each phase about 20 seconds and note the transition time/sample.\n");

    for (sample = 0u; sample <= KP_PROBE_SECONDS; ++sample) {
        unsigned int changes;

        kp_observe(&current, get_big_app_id, get_app_status,
                   get_focused_status);

        if (!have_previous) {
            changes = KP_CHANGE_BIG_ID | KP_CHANGE_APP_STATUS |
                      KP_CHANGE_FOCUS_STATUS;
            kp_log_observation(sample, changes, &current, 1);
            kp_observation_copy(&previous, &current);
            have_previous = 1;
        } else {
            changes = kp_observation_changes(&previous, &current);
            if (changes != 0u) {
                kp_log_observation(sample, changes, &current, 0);
                kp_observation_copy(&previous, &current);
            }
        }

        if (sample < KP_PROBE_SECONDS)
            sceKernelUsleep(KP_PROBE_INTERVAL_US);
    }

    printf("[KairoPad][SAFE-OBSERVER-v7] Sampling complete. Only raw observation changes were logged; no app state was intentionally changed.\n");
    xcp_log_close();
    return 0;
}
