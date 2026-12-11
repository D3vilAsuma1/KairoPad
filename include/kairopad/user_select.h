#ifndef KAIROPAD_USER_SELECT_H
#define KAIROPAD_USER_SELECT_H

#include <stdint.h>
#include "kairopad/mapper.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KP_USER_LOGIN_LIST_COUNT 4u
#define KP_USER_SERVICE_SYSTEM_ID 0xFF

typedef enum KpUserSelectionResult {
    KP_USER_SELECTION_AMBIGUOUS = -1,
    KP_USER_SELECTION_NONE = 0,
    KP_USER_SELECTION_SELECTED = 1
} KpUserSelectionResult;

/* PS4 user IDs are positive handles. -1 means an empty slot and 0xFF is
 * the system user; neither identifies a signed-in human account. */
static inline int kp_user_id_is_human(int32_t user_id)
{
    return user_id > 0 && user_id != KP_USER_SERVICE_SYSTEM_ID;
}

static inline int kp_user_list_contains(const int32_t login_ids[KP_USER_LOGIN_LIST_COUNT],
                                        int32_t user_id)
{
    uint32_t i;

    if (login_ids == 0 || !kp_user_id_is_human(user_id))
        return 0;

    for (i = 0; i < KP_USER_LOGIN_LIST_COUNT; ++i) {
        if (login_ids[i] == user_id)
            return 1;
    }
    return 0;
}

/*
 * Pick a candidate from the users that UserService reports as logged in.
 * A verified foreground user wins, then initial/primary user, then a sole
 * logged-in user. The foreground user is authoritative even when multiple
 * accounts are signed in; the caller may auto-confirm that current user. The
 * initial-user fallback is only auto-confirmed when it is the sole account.
 *
 * Returns SELECTED, NONE, or AMBIGUOUS. A foreground match is trusted as the
 * active account even in a multi-user session. Initial-user fallback is only
 * auto-confirmed when it is the sole logged-in account.
 */
static inline KpUserSelectionResult kp_user_selection_resolve(
    int32_t foreground_user,
    int32_t initial_user,
    const int32_t login_ids[KP_USER_LOGIN_LIST_COUNT],
    int32_t *selected_user,
    int *auto_accept)
{
    int32_t sole_user = -1;
    uint32_t unique_count = 0u;
    uint32_t i;

    if (selected_user == 0 || auto_accept == 0 || login_ids == 0)
        return KP_USER_SELECTION_NONE;

    *selected_user = -1;
    *auto_accept = 0;

    for (i = 0; i < KP_USER_LOGIN_LIST_COUNT; ++i) {
        uint32_t j;
        int duplicate = 0;

        if (!kp_user_id_is_human(login_ids[i]))
            continue;
        for (j = 0; j < i; ++j) {
            if (login_ids[j] == login_ids[i]) {
                duplicate = 1;
                break;
            }
        }
        if (!duplicate) {
            sole_user = login_ids[i];
            ++unique_count;
        }
    }

    if (unique_count == 0u)
        return KP_USER_SELECTION_NONE;

    if (kp_user_list_contains(login_ids, foreground_user)) {
        *selected_user = foreground_user;
        *auto_accept = 1;
        return KP_USER_SELECTION_SELECTED;
    }

    if (kp_user_list_contains(login_ids, initial_user)) {
        *selected_user = initial_user;
        *auto_accept = (unique_count == 1u);
        return KP_USER_SELECTION_SELECTED;
    }

    if (unique_count == 1u) {
        *selected_user = sole_user;
        *auto_accept = 1;
        return KP_USER_SELECTION_SELECTED;
    }

    return KP_USER_SELECTION_AMBIGUOUS;
}


/* While the PS4 login manager owns the screen, expose only controls needed to
 * choose/confirm an account. WASD is already mapped to the left stick by the
 * active profile; mouse-look, triggers and gameplay face buttons stay neutral.
 */
static inline void kp_user_selection_filter_state(const KpOutputState *input,
                                                   KpOutputState *output)
{
    const uint32_t allowed = KP_BTN_DPAD_UP | KP_BTN_DPAD_DOWN |
                             KP_BTN_DPAD_LEFT | KP_BTN_DPAD_RIGHT |
                             KP_BTN_CROSS | KP_BTN_CIRCLE;
    KpOutputState source;

    if (output == 0)
        return;

    if (input == 0) {
        *output = (KpOutputState){0};
        return;
    }

    source = *input;
    *output = (KpOutputState){0};
    output->buttons = source.buttons & allowed;
    output->lx = source.lx;
    output->ly = source.ly;
}

#ifdef __cplusplus
}
#endif

#endif
