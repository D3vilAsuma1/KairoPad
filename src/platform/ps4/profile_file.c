#include "kairopad/platform/ps4/profile_file.h"

#include "kairopad/profile_json.h"
#include "kairopad/profiles.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef KP_PS4_PROFILE_DIRECTORY
#define KP_PS4_PROFILE_DIRECTORY "/data/KairoPad/profiles"
#endif

/*
 * This callback is used synchronously during plugin_load only. A fixed static
 * buffer avoids placing a 16 KiB JSON document on the GoldHEN plugin stack.
 */
static char g_profile_json_buffer[KP_PROFILE_JSON_MAX_BYTES + 1u];

static int load_and_decode(void *context,
                           const char *path,
                           const KpDetectedGame *expected_game,
                           KpLoadedProfile *out)
{
    size_t used = 0u;
    int fd;

    (void)context;
    if (path == NULL || out == NULL)
        return -1;

    fd = open(path, O_RDONLY);
    if (fd < 0)
        return -1;

    /* Read at most MAX_BYTES + 1 so oversize files are detected reliably. */
    while (used < sizeof(g_profile_json_buffer)) {
        ssize_t amount = read(fd, g_profile_json_buffer + used,
                              sizeof(g_profile_json_buffer) - used);
        if (amount < 0) {
            (void)close(fd);
            return -1;
        }
        if (amount == 0)
            break;
        used += (size_t)amount;
    }

    (void)close(fd);
    if (used == 0u || used > KP_PROFILE_JSON_MAX_BYTES)
        return -1;

    g_profile_json_buffer[used] = '\0';
    return kp_profile_json_decode(g_profile_json_buffer, used,
                                  expected_game, out) == KP_PROFILE_JSON_OK
               ? 0
               : -1;
}

static void profile_log(void *context, const char *message,
                        const char *detail)
{
    (void)context;
    if (message == NULL)
        return;

    if (detail != NULL && detail[0] != '\0')
        printf("[KairoPad][PROFILE] %s: %s\n", message, detail);
    else
        printf("[KairoPad][PROFILE] %s\n", message);
}

int kp_ps4_profile_load_default(KpLoadedProfile *out)
{
    KpProfileLoader loader;
    KpDetectedGame no_game;

    if (out == NULL)
        return -1;

    memset(&no_game, 0, sizeof(no_game));
    no_game.app_id = KP_GAME_APP_ID_NONE;
    no_game.running = 0u;

    if (kp_profile_loader_init(&loader, KP_PS4_PROFILE_DIRECTORY,
                               load_and_decode, NULL, NULL,
                               profile_log, NULL) != 0)
        return -1;

    return kp_profile_loader_load(&loader, &no_game, out) == KP_PROFILE_LOAD_OK
               ? 0
               : -1;
}
