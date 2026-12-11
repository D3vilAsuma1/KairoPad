#ifndef KAIROPAD_LIFECYCLE_H
#define KAIROPAD_LIFECYCLE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Raw, guarded facts from SystemService. The first focused-status word is
 * treated as the focused app ID only because that behavior was observed on
 * the target PS4 FW 14.00 in the v6/v7 probes. The remaining two words stay
 * opaque. */
typedef struct KpSystemFocusObservation {
    uint32_t big_app_id;
    uint32_t focused_app_id;
    uint8_t big_app_query_ok;
    uint8_t focus_query_ok;
    uint8_t reserved[2];
} KpSystemFocusObservation;

typedef enum KpSystemFocusState {
    KP_SYSTEM_FOCUS_UNKNOWN = 0,
    KP_NO_BIG_APP,
    KP_GAME_FOCUSED,
    KP_SYSTEM_UI_FOCUSED
} KpSystemFocusState;

/* The HOME/Quick Menu focus ID observed on PS4 FW 14.00. */
#define KP_LIFECYCLE_SYSTEM_UI_APP_ID 0x60000201u
#define KP_LIFECYCLE_NO_APP_ID        0xFFFFFFFFu

/* Classify only the three combinations confirmed by the FW 14.00 probe.
 * Unexpected values and failed queries remain UNKNOWN. */
KpSystemFocusState kp_lifecycle_classify_system_focus(
    const KpSystemFocusObservation *observation);

/* State of the exact app instance selected when KairoPad starts a session. */
typedef enum KpTrackedAppStatus {
    KP_TRACKED_APP_UNKNOWN = 0,
    KP_TRACKED_APP_RUNNING,
    KP_TRACKED_APP_SYSTEM_UI_FOCUSED,
    KP_TRACKED_APP_SUSPENDED,
    KP_TRACKED_APP_CLOSED
} KpTrackedAppStatus;

typedef enum KpLifecyclePhase {
    KP_LIFECYCLE_WAITING_FOR_GAME = 0,
    KP_LIFECYCLE_GAME_ACTIVE,
    KP_LIFECYCLE_STOPPING,
    KP_LIFECYCLE_STOPPED
} KpLifecyclePhase;

typedef enum KpLifecycleAction {
    KP_LIFECYCLE_ACTION_NONE = 0,
    /* Start the per-game virtual-pad/IPC session for app_id. */
    KP_LIFECYCLE_ACTION_START_SESSION,
    /* Send neutral, remove virtual pad, close IPC, then terminate payload. */
    KP_LIFECYCLE_ACTION_STOP_SESSION
} KpLifecycleAction;

/* Classify the tracked runtime Big-App ID using only the SystemService
 * facts validated by Safe Observer v6/v7. A no-Big-App sentinel paired with
 * System UI focus is positive close evidence for an already tracked session;
 * an API error or a different Big-App ID remains UNKNOWN. */
KpTrackedAppStatus kp_lifecycle_classify_tracked_focus(
    uint32_t tracked_app_id,
    const KpSystemFocusObservation *observation);

/* Three consecutive positive CLOSED observations are required to stop. */
#define KP_LIFECYCLE_CLOSE_CONFIRMATIONS 3u

/* PS4 Big App IDs use the 0x60xxxxxx range. */
#define KP_LIFECYCLE_BIG_APP_ID_MASK  0xFF000000u
#define KP_LIFECYCLE_BIG_APP_ID_TAG   0x60000000u

typedef struct KpLifecycle {
    KpLifecyclePhase phase;
    uint32_t tracked_app_id;
    uint8_t close_confirmations;
    uint8_t reserved[3];
} KpLifecycle;

/* Initialize a manually-started payload's lifecycle in WAITING_FOR_GAME. */
void kp_lifecycle_init(KpLifecycle *lifecycle);

/* Returns nonzero only for an app ID in the PS4 Big App ID range. */
int kp_lifecycle_is_big_app_id(uint32_t app_id);

/*
 * Feed the status of the tracked app instance.
 *
 * In WAITING_FOR_GAME, RUNNING or SYSTEM_UI_FOCUSED starts a session for the
 * present Big App. When System UI has focus, the orchestrator starts with
 * input blocked and neutral output. SUSPENDED, CLOSED and UNKNOWN leave the
 * manually-started payload waiting.
 *
 * In GAME_ACTIVE, RUNNING, SYSTEM_UI_FOCUSED and SUSPENDED keep the session
 * alive. SYSTEM_UI_FOCUSED and all non-running/error states must keep output
 * neutral. UNKNOWN never counts as evidence of termination and breaks the
 * close-confirmation run. CLOSED is counted only for the tracked instance.
 * After KP_LIFECYCLE_CLOSE_CONFIRMATIONS consecutive CLOSED observations,
 * STOP is returned exactly once and the phase becomes STOPPING.
 */
KpLifecycleAction kp_lifecycle_update(KpLifecycle *lifecycle,
                                      KpTrackedAppStatus status,
                                      uint32_t app_id);

/* Call only after neutral output, device removal, and transport shutdown. */
int32_t kp_lifecycle_mark_stopped(KpLifecycle *lifecycle);

#ifdef __cplusplus
}
#endif

#endif
