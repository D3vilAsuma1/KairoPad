#include "kairopad/user_select.h"

#include <assert.h>
#include <stdio.h>

static void test_single_logged_in_user_auto_accepts(void)
{
    const int32_t ids[4] = { (int32_t)0x1C05BD89u, -1, -1, -1 };
    int32_t selected = -1;
    int auto_accept = 0;

    assert(kp_user_selection_resolve(-1, -1, ids, &selected, &auto_accept) ==
           KP_USER_SELECTION_SELECTED);
    assert(selected == (int32_t)0x1C05BD89u);
    assert(auto_accept == 1);
}

static void test_foreground_user_wins_and_is_auto_accepted_even_with_multiple_users(void)
{
    const int32_t ids[4] = {
        (int32_t)0x1C05BD89u, (int32_t)0x23456789u, -1, -1
    };
    int32_t selected = -1;
    int auto_accept = 1;

    assert(kp_user_selection_resolve((int32_t)0x23456789u, -1, ids,
                                     &selected, &auto_accept) ==
           KP_USER_SELECTION_SELECTED);
    assert(selected == (int32_t)0x23456789u);
    assert(auto_accept == 1);
}

static void test_initial_user_is_fallback_for_multiple_users(void)
{
    const int32_t ids[4] = {
        (int32_t)0x1C05BD89u, (int32_t)0x23456789u, -1, -1
    };
    int32_t selected = -1;
    int auto_accept = 1;

    assert(kp_user_selection_resolve(-1, (int32_t)0x1C05BD89u, ids,
                                     &selected, &auto_accept) ==
           KP_USER_SELECTION_SELECTED);
    assert(selected == (int32_t)0x1C05BD89u);
    assert(auto_accept == 0);
}

static void test_ambiguous_multiple_users_without_foreground_or_initial(void)
{
    const int32_t ids[4] = {
        (int32_t)0x1C05BD89u, (int32_t)0x23456789u, -1, -1
    };
    int32_t selected = 123;
    int auto_accept = 1;

    assert(kp_user_selection_resolve(-1, -1, ids, &selected, &auto_accept) ==
           KP_USER_SELECTION_AMBIGUOUS);
    assert(selected == -1);
    assert(auto_accept == 0);
}

static void test_system_and_empty_slots_are_ignored(void)
{
    const int32_t ids[4] = { 0xFF, -1, (int32_t)0x1C05BD89u, -1 };
    int32_t selected = -1;
    int auto_accept = 0;

    assert(kp_user_selection_resolve(0xFF, 0xFF, ids, &selected,
                                     &auto_accept) ==
           KP_USER_SELECTION_SELECTED);
    assert(selected == (int32_t)0x1C05BD89u);
    assert(auto_accept == 1);
}

static void test_no_logged_in_users(void)
{
    const int32_t ids[4] = { -1, -1, 0xFF, -1 };
    int32_t selected = 123;
    int auto_accept = 1;

    assert(kp_user_selection_resolve(-1, -1, ids, &selected, &auto_accept) ==
           KP_USER_SELECTION_NONE);
    assert(selected == -1);
    assert(auto_accept == 0);
}


static void test_picker_filter_allows_navigation_and_confirm_only(void)
{
    const KpOutputState input = {
        .buttons = KP_BTN_CROSS | KP_BTN_CIRCLE | KP_BTN_SQUARE |
                   KP_BTN_OPTIONS | KP_BTN_DPAD_LEFT | KP_BTN_DPAD_UP,
        .lx = -12000,
        .ly = 16000,
        .rx = 21000,
        .ry = -23000,
        .l2 = 255,
        .r2 = 200
    };
    const uint32_t allowed = KP_BTN_CROSS | KP_BTN_CIRCLE |
                             KP_BTN_DPAD_LEFT | KP_BTN_DPAD_UP;
    KpOutputState filtered;

    kp_user_selection_filter_state(&input, &filtered);
    assert(filtered.buttons == allowed);
    assert(filtered.lx == input.lx);
    assert(filtered.ly == input.ly);
    assert(filtered.rx == 0);
    assert(filtered.ry == 0);
    assert(filtered.l2 == 0);
    assert(filtered.r2 == 0);
}

int main(void)
{
    test_single_logged_in_user_auto_accepts();
    test_foreground_user_wins_and_is_auto_accepted_even_with_multiple_users();
    test_initial_user_is_fallback_for_multiple_users();
    test_ambiguous_multiple_users_without_foreground_or_initial();
    test_system_and_empty_slots_are_ignored();
    test_no_logged_in_users();
    test_picker_filter_allows_navigation_and_confirm_only();
    puts("User selection tests passed");
    return 0;
}
