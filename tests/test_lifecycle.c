#include "kairopad/lifecycle.h"

#include <assert.h>
#include <stdio.h>

#define TEST_APP_ID 0x6000110Cu
#define OTHER_APP_ID 0x6000220Du

static void test_manual_start_requires_present_game(void)
{
    KpLifecycle lifecycle;

    kp_lifecycle_init(&lifecycle);
    assert(lifecycle.phase == KP_LIFECYCLE_WAITING_FOR_GAME);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_UNKNOWN, 0u) ==
           KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED, 0u) ==
           KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_SUSPENDED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle,
                               KP_TRACKED_APP_SYSTEM_UI_FOCUSED,
                               TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_START_SESSION);
    assert(lifecycle.phase == KP_LIFECYCLE_GAME_ACTIVE);
    assert(lifecycle.tracked_app_id == TEST_APP_ID);

    kp_lifecycle_init(&lifecycle);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_RUNNING,
                               TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_START_SESSION);
    assert(lifecycle.phase == KP_LIFECYCLE_GAME_ACTIVE);
    assert(lifecycle.tracked_app_id == TEST_APP_ID);
}

static void test_big_app_id_validation(void)
{
    assert(kp_lifecycle_is_big_app_id(TEST_APP_ID));
    assert(kp_lifecycle_is_big_app_id(0x60FFFFFFu));
    assert(!kp_lifecycle_is_big_app_id(0x5FFFFFFFu));
    assert(!kp_lifecycle_is_big_app_id(0x70000001u));
    assert(!kp_lifecycle_is_big_app_id(0xFFFFFFFFu));
}

static void test_suspend_and_unknown_do_not_stop(void)
{
    KpLifecycle lifecycle;
    unsigned int i;

    kp_lifecycle_init(&lifecycle);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_RUNNING,
                               TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_START_SESSION);

    for (i = 0; i < 20u; ++i) {
        assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_SUSPENDED,
                                   TEST_APP_ID) ==
               KP_LIFECYCLE_ACTION_NONE);
        assert(kp_lifecycle_update(&lifecycle,
                                   KP_TRACKED_APP_SYSTEM_UI_FOCUSED,
                                   TEST_APP_ID) ==
               KP_LIFECYCLE_ACTION_NONE);
    }

    for (i = 0; i < 20u; ++i) {
        assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_UNKNOWN,
                                   TEST_APP_ID) ==
               KP_LIFECYCLE_ACTION_NONE);
    }

    assert(lifecycle.phase == KP_LIFECYCLE_GAME_ACTIVE);
    assert(lifecycle.close_confirmations == 0u);
}

static void test_close_requires_three_consecutive_confirmations(void)
{
    KpLifecycle lifecycle;

    kp_lifecycle_init(&lifecycle);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_RUNNING,
                               TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_START_SESSION);

    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(lifecycle.phase == KP_LIFECYCLE_GAME_ACTIVE);

    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_STOP_SESSION);
    assert(lifecycle.phase == KP_LIFECYCLE_STOPPING);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_mark_stopped(&lifecycle) == 0);
    assert(lifecycle.phase == KP_LIFECYCLE_STOPPED);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_RUNNING,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
}

static void test_unknown_breaks_close_confirmation_run(void)
{
    KpLifecycle lifecycle;

    kp_lifecycle_init(&lifecycle);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_RUNNING,
                               TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_START_SESSION);

    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_UNKNOWN,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(lifecycle.close_confirmations == 0u);

    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_STOP_SESSION);
}

static void test_system_ui_focus_breaks_close_confirmation_run(void)
{
    KpLifecycle lifecycle;

    kp_lifecycle_init(&lifecycle);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_RUNNING,
                               TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_START_SESSION);

    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(lifecycle.close_confirmations == 1u);

    assert(kp_lifecycle_update(&lifecycle,
                               KP_TRACKED_APP_SYSTEM_UI_FOCUSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(lifecycle.close_confirmations == 0u);

    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(lifecycle.phase == KP_LIFECYCLE_GAME_ACTIVE);

    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_STOP_SESSION);
}

static void test_running_again_cancels_pending_close(void)
{
    KpLifecycle lifecycle;

    kp_lifecycle_init(&lifecycle);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_RUNNING,
                               TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_START_SESSION);

    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_RUNNING,
                               TEST_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(lifecycle.close_confirmations == 0u);
    assert(lifecycle.phase == KP_LIFECYCLE_GAME_ACTIVE);
}

static void test_mismatched_app_id_is_not_close_evidence(void)
{
    KpLifecycle lifecycle;

    kp_lifecycle_init(&lifecycle);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_RUNNING,
                               TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_START_SESSION);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_CLOSED,
                               OTHER_APP_ID) == KP_LIFECYCLE_ACTION_NONE);
    assert(lifecycle.phase == KP_LIFECYCLE_GAME_ACTIVE);
    assert(lifecycle.close_confirmations == 0u);
}

static KpSystemFocusObservation make_game_focus_observation(uint32_t app_id)
{
    KpSystemFocusObservation observation = {0};

    observation.big_app_id = app_id;
    observation.focused_app_id = app_id;
    observation.big_app_query_ok = 1u;
    observation.focus_query_ok = 1u;
    return observation;
}

static void test_system_focus_classifier(void)
{
    KpSystemFocusObservation observation = {0};

    observation.big_app_id = KP_LIFECYCLE_NO_APP_ID;
    observation.focused_app_id = KP_LIFECYCLE_SYSTEM_UI_APP_ID;
    observation.big_app_query_ok = 1u;
    observation.focus_query_ok = 1u;
    assert(kp_lifecycle_classify_system_focus(&observation) == KP_NO_BIG_APP);

    observation = make_game_focus_observation(TEST_APP_ID);
    assert(kp_lifecycle_classify_system_focus(&observation) ==
           KP_GAME_FOCUSED);

    observation.focused_app_id = KP_LIFECYCLE_SYSTEM_UI_APP_ID;
    assert(kp_lifecycle_classify_system_focus(&observation) ==
           KP_SYSTEM_UI_FOCUSED);

    observation.big_app_query_ok = 0u;
    assert(kp_lifecycle_classify_system_focus(&observation) ==
           KP_SYSTEM_FOCUS_UNKNOWN);

    observation = make_game_focus_observation(TEST_APP_ID);
    observation.focus_query_ok = 0u;
    assert(kp_lifecycle_classify_system_focus(&observation) ==
           KP_SYSTEM_FOCUS_UNKNOWN);

    observation = make_game_focus_observation(TEST_APP_ID);
    observation.focused_app_id = 0x70000001u;
    assert(kp_lifecycle_classify_system_focus(&observation) ==
           KP_SYSTEM_FOCUS_UNKNOWN);

    observation.big_app_id = KP_LIFECYCLE_NO_APP_ID;
    observation.focused_app_id = TEST_APP_ID;
    assert(kp_lifecycle_classify_system_focus(&observation) ==
           KP_SYSTEM_FOCUS_UNKNOWN);

    assert(kp_lifecycle_classify_system_focus(NULL) ==
           KP_SYSTEM_FOCUS_UNKNOWN);
}

static void test_tracked_focus_classifier(void)
{
    KpSystemFocusObservation observation =
        make_game_focus_observation(TEST_APP_ID);

    assert(kp_lifecycle_classify_tracked_focus(TEST_APP_ID, &observation) ==
           KP_TRACKED_APP_RUNNING);

    /* HOME and Quick Menu share the same validated System UI focus ID. */
    observation.focused_app_id = KP_LIFECYCLE_SYSTEM_UI_APP_ID;
    assert(kp_lifecycle_classify_tracked_focus(TEST_APP_ID, &observation) ==
           KP_TRACKED_APP_SYSTEM_UI_FOCUSED);

    /* A fully closed game was observed as no Big App + System UI focus. */
    observation.big_app_id = KP_LIFECYCLE_NO_APP_ID;
    assert(kp_lifecycle_classify_tracked_focus(TEST_APP_ID, &observation) ==
           KP_TRACKED_APP_CLOSED);

    /* A different Big App is not proof that the tracked app closed. */
    observation = make_game_focus_observation(OTHER_APP_ID);
    assert(kp_lifecycle_classify_tracked_focus(TEST_APP_ID, &observation) ==
           KP_TRACKED_APP_UNKNOWN);

    /* Failed queries and unexpected focus IDs remain UNKNOWN. */
    observation = make_game_focus_observation(TEST_APP_ID);
    observation.big_app_query_ok = 0u;
    assert(kp_lifecycle_classify_tracked_focus(TEST_APP_ID, &observation) ==
           KP_TRACKED_APP_UNKNOWN);

    observation = make_game_focus_observation(TEST_APP_ID);
    observation.focus_query_ok = 0u;
    assert(kp_lifecycle_classify_tracked_focus(TEST_APP_ID, &observation) ==
           KP_TRACKED_APP_UNKNOWN);

    observation = make_game_focus_observation(TEST_APP_ID);
    observation.focused_app_id = 0x70000001u;
    assert(kp_lifecycle_classify_tracked_focus(TEST_APP_ID, &observation) ==
           KP_TRACKED_APP_UNKNOWN);

    assert(kp_lifecycle_classify_tracked_focus(TEST_APP_ID, NULL) ==
           KP_TRACKED_APP_UNKNOWN);
    assert(kp_lifecycle_classify_tracked_focus(0xFFFFFFFFu, &observation) ==
           KP_TRACKED_APP_UNKNOWN);
}

static void test_no_big_app_requires_three_close_samples(void)
{
    KpLifecycle lifecycle;
    KpSystemFocusObservation observation = {0};
    KpTrackedAppStatus status;

    kp_lifecycle_init(&lifecycle);
    assert(kp_lifecycle_update(&lifecycle, KP_TRACKED_APP_RUNNING,
                               TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_START_SESSION);

    observation.big_app_id = KP_LIFECYCLE_NO_APP_ID;
    observation.focused_app_id = KP_LIFECYCLE_SYSTEM_UI_APP_ID;
    observation.big_app_query_ok = 1u;
    observation.focus_query_ok = 1u;
    status = kp_lifecycle_classify_tracked_focus(TEST_APP_ID, &observation);

    assert(status == KP_TRACKED_APP_CLOSED);
    assert(kp_lifecycle_update(&lifecycle, status, TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle, status, TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_NONE);
    assert(kp_lifecycle_update(&lifecycle, status, TEST_APP_ID) ==
           KP_LIFECYCLE_ACTION_STOP_SESSION);
}

static void test_mark_stopped_requires_stopping_phase(void)
{
    KpLifecycle lifecycle;

    kp_lifecycle_init(&lifecycle);
    assert(kp_lifecycle_mark_stopped(&lifecycle) == -1);
    assert(lifecycle.phase == KP_LIFECYCLE_WAITING_FOR_GAME);
}

int main(void)
{
    test_manual_start_requires_present_game();
    test_big_app_id_validation();
    test_suspend_and_unknown_do_not_stop();
    test_close_requires_three_consecutive_confirmations();
    test_unknown_breaks_close_confirmation_run();
    test_system_ui_focus_breaks_close_confirmation_run();
    test_running_again_cancels_pending_close();
    test_mismatched_app_id_is_not_close_evidence();
    test_system_focus_classifier();
    test_tracked_focus_classifier();
    test_no_big_app_requires_three_close_samples();
    test_mark_stopped_requires_stopping_phase();
    puts("KairoPad lifecycle tests: all tests passed");
    return 0;
}
