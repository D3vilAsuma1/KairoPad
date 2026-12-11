#include "kairopad/lifecycle.h"

#include <string.h>

void kp_lifecycle_init(KpLifecycle *lifecycle)
{
    if (lifecycle == NULL)
        return;

    memset(lifecycle, 0, sizeof(*lifecycle));
    lifecycle->phase = KP_LIFECYCLE_WAITING_FOR_GAME;
}

int kp_lifecycle_is_big_app_id(uint32_t app_id)
{
    return (app_id & KP_LIFECYCLE_BIG_APP_ID_MASK) ==
           KP_LIFECYCLE_BIG_APP_ID_TAG;
}

KpSystemFocusState kp_lifecycle_classify_system_focus(
    const KpSystemFocusObservation *observation)
{
    if (observation == NULL || !observation->big_app_query_ok ||
        !observation->focus_query_ok)
        return KP_SYSTEM_FOCUS_UNKNOWN;

    if (observation->big_app_id == KP_LIFECYCLE_NO_APP_ID) {
        return observation->focused_app_id == KP_LIFECYCLE_SYSTEM_UI_APP_ID
            ? KP_NO_BIG_APP : KP_SYSTEM_FOCUS_UNKNOWN;
    }

    if (!kp_lifecycle_is_big_app_id(observation->big_app_id))
        return KP_SYSTEM_FOCUS_UNKNOWN;

    if (observation->focused_app_id == observation->big_app_id)
        return KP_GAME_FOCUSED;

    if (observation->focused_app_id == KP_LIFECYCLE_SYSTEM_UI_APP_ID)
        return KP_SYSTEM_UI_FOCUSED;

    return KP_SYSTEM_FOCUS_UNKNOWN;
}

KpTrackedAppStatus kp_lifecycle_classify_tracked_focus(
    uint32_t tracked_app_id,
    const KpSystemFocusObservation *observation)
{
    KpSystemFocusState focus_state;

    if (!kp_lifecycle_is_big_app_id(tracked_app_id) || observation == NULL)
        return KP_TRACKED_APP_UNKNOWN;

    focus_state = kp_lifecycle_classify_system_focus(observation);
    switch (focus_state) {
    case KP_GAME_FOCUSED:
        return observation->big_app_id == tracked_app_id
            ? KP_TRACKED_APP_RUNNING : KP_TRACKED_APP_UNKNOWN;

    case KP_SYSTEM_UI_FOCUSED:
        return observation->big_app_id == tracked_app_id
            ? KP_TRACKED_APP_SYSTEM_UI_FOCUSED : KP_TRACKED_APP_UNKNOWN;

    case KP_NO_BIG_APP:
        /* v7 observed 0xFFFFFFFF only in HOME with no game and after the
         * tracked game was fully closed. A live background game retained its
         * Big-App ID. The lifecycle still requires three consecutive samples
         * before stopping, and any API error/unknown value breaks that run. */
        return KP_TRACKED_APP_CLOSED;

    case KP_SYSTEM_FOCUS_UNKNOWN:
    default:
        return KP_TRACKED_APP_UNKNOWN;
    }
}

static void kp_lifecycle_clear_close_count(KpLifecycle *lifecycle)
{
    lifecycle->close_confirmations = 0u;
}

KpLifecycleAction kp_lifecycle_update(KpLifecycle *lifecycle,
                                      KpTrackedAppStatus status,
                                      uint32_t app_id)
{
    if (lifecycle == NULL)
        return KP_LIFECYCLE_ACTION_NONE;

    if (lifecycle->phase == KP_LIFECYCLE_WAITING_FOR_GAME) {
        if ((status == KP_TRACKED_APP_RUNNING ||
             status == KP_TRACKED_APP_SYSTEM_UI_FOCUSED) &&
            kp_lifecycle_is_big_app_id(app_id)) {
            lifecycle->tracked_app_id = app_id;
            lifecycle->close_confirmations = 0u;
            lifecycle->phase = KP_LIFECYCLE_GAME_ACTIVE;
            return KP_LIFECYCLE_ACTION_START_SESSION;
        }
        return KP_LIFECYCLE_ACTION_NONE;
    }

    if (lifecycle->phase != KP_LIFECYCLE_GAME_ACTIVE)
        return KP_LIFECYCLE_ACTION_NONE;

    /* A status for another app cannot prove that our tracked app has closed. */
    if (app_id != lifecycle->tracked_app_id ||
        !kp_lifecycle_is_big_app_id(app_id)) {
        kp_lifecycle_clear_close_count(lifecycle);
        return KP_LIFECYCLE_ACTION_NONE;
    }

    switch (status) {
    case KP_TRACKED_APP_RUNNING:
    case KP_TRACKED_APP_SYSTEM_UI_FOCUSED:
    case KP_TRACKED_APP_SUSPENDED:
        kp_lifecycle_clear_close_count(lifecycle);
        return KP_LIFECYCLE_ACTION_NONE;

    case KP_TRACKED_APP_CLOSED:
        if (lifecycle->close_confirmations < KP_LIFECYCLE_CLOSE_CONFIRMATIONS)
            ++lifecycle->close_confirmations;

        if (lifecycle->close_confirmations >=
            KP_LIFECYCLE_CLOSE_CONFIRMATIONS) {
            lifecycle->phase = KP_LIFECYCLE_STOPPING;
            return KP_LIFECYCLE_ACTION_STOP_SESSION;
        }
        return KP_LIFECYCLE_ACTION_NONE;

    case KP_TRACKED_APP_UNKNOWN:
    default:
        /* An error or unclassified state must never cause an automatic stop. */
        kp_lifecycle_clear_close_count(lifecycle);
        return KP_LIFECYCLE_ACTION_NONE;
    }
}

int32_t kp_lifecycle_mark_stopped(KpLifecycle *lifecycle)
{
    if (lifecycle == NULL || lifecycle->phase != KP_LIFECYCLE_STOPPING)
        return -1;

    lifecycle->phase = KP_LIFECYCLE_STOPPED;
    return 0;
}
