#include "kairopad/game_detector.h"

#include <stddef.h>
#include <string.h>

static int valid_title_id_char(char c)
{
    return (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '-';
}

static int copy_title_id(char dst[KP_GAME_TITLE_ID_CAP], const char *src)
{
    size_t i;

    dst[0] = '\0';
    if (src == NULL || src[0] == '\0')
        return 1; /* Title ID is optional; the Big App ID remains usable. */

    for (i = 0; i + 1u < KP_GAME_TITLE_ID_CAP && src[i] != '\0'; ++i) {
        if (!valid_title_id_char(src[i]))
            return 0;
        dst[i] = src[i];
    }

    if (src[i] != '\0' || i < 4u)
        return 0;

    dst[i] = '\0';
    return 1;
}

static int same_game(const KpDetectedGame *a, const KpDetectedGame *b)
{
    if (a->running != b->running)
        return 0;
    if (!a->running)
        return 1;
    if (a->app_id != b->app_id)
        return 0;
    return strcmp(a->title_id, b->title_id) == 0;
}

void kp_game_detector_init(KpGameDetector *detector)
{
    if (detector == NULL)
        return;
    memset(detector, 0, sizeof(*detector));
    detector->previous.app_id = KP_GAME_APP_ID_NONE;
}

KpGameDetectorResult kp_game_detector_update(
    KpGameDetector *detector,
    uint32_t app_id,
    const char *title_id,
    KpDetectedGame *current)
{
    KpDetectedGame next;
    KpGameDetectorResult result;

    if (detector == NULL || current == NULL)
        return KP_GAME_DETECTOR_ERROR;

    memset(&next, 0, sizeof(next));
    next.app_id = KP_GAME_APP_ID_NONE;

    if (app_id == KP_GAME_APP_ID_NONE) {
        next.running = 0u;
    } else {
        next.running = 1u;
        next.app_id = app_id;
        if (!copy_title_id(next.title_id, title_id))
            return KP_GAME_DETECTOR_ERROR;
    }

    if (!detector->has_previous || !same_game(&detector->previous, &next))
        result = KP_GAME_DETECTOR_CHANGED;
    else
        result = next.running ? KP_GAME_DETECTOR_UNCHANGED
                              : KP_GAME_DETECTOR_NO_GAME;

    detector->previous = next;
    detector->has_previous = 1u;
    *current = next;

    if (!next.running)
        return KP_GAME_DETECTOR_NO_GAME;
    return result;
}
