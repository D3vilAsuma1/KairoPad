#ifndef KAIROPAD_GAME_DETECTOR_H
#define KAIROPAD_GAME_DETECTOR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KP_GAME_TITLE_ID_CAP 16u
#define KP_GAME_APP_ID_NONE UINT32_C(0xFFFFFFFF)

typedef struct KpDetectedGame {
    uint32_t app_id;                 /* SystemService Big App ID */
    char title_id[KP_GAME_TITLE_ID_CAP]; /* e.g. CUSA02624; optional */
    uint8_t running;
} KpDetectedGame;

typedef struct KpGameDetector {
    KpDetectedGame previous;
    uint8_t has_previous;
} KpGameDetector;

typedef enum KpGameDetectorResult {
    KP_GAME_DETECTOR_ERROR = -1,
    KP_GAME_DETECTOR_NO_GAME = 0,
    KP_GAME_DETECTOR_UNCHANGED = 1,
    KP_GAME_DETECTOR_CHANGED = 2
} KpGameDetectorResult;

void kp_game_detector_init(KpGameDetector *detector);

/*
 * Feed a validated identity from the PS4 platform adapter.
 * app_id must already have been validated by the existing SystemService
 * observer. title_id may be NULL/empty if this firmware path exposes only
 * the Big App ID. This core module deliberately makes no undocumented
 * process-name or window-title guesses.
 */
KpGameDetectorResult kp_game_detector_update(
    KpGameDetector *detector,
    uint32_t app_id,
    const char *title_id,
    KpDetectedGame *current);

#ifdef __cplusplus
}
#endif
#endif
