#include "kairopad/game_detector.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    KpGameDetector detector;
    KpDetectedGame game;

    kp_game_detector_init(&detector);
    assert(kp_game_detector_update(&detector, KP_GAME_APP_ID_NONE, NULL,
                                   &game) == KP_GAME_DETECTOR_NO_GAME);
    assert(game.running == 0u);

    assert(kp_game_detector_update(&detector, 0x6000190cu, "CUSA02624",
                                   &game) == KP_GAME_DETECTOR_CHANGED);
    assert(game.running == 1u);
    assert(game.app_id == 0x6000190cu);
    assert(strcmp(game.title_id, "CUSA02624") == 0);

    assert(kp_game_detector_update(&detector, 0x6000190cu, "CUSA02624",
                                   &game) == KP_GAME_DETECTOR_UNCHANGED);
    assert(kp_game_detector_update(&detector, 0x6000190cu, "CUSA99999",
                                   &game) == KP_GAME_DETECTOR_CHANGED);
    assert(kp_game_detector_update(&detector, 0x6000190cu, "../bad",
                                   &game) == KP_GAME_DETECTOR_ERROR);

    puts("Game detector tests passed");
    return 0;
}
