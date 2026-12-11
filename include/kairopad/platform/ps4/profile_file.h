#ifndef KAIROPAD_PLATFORM_PS4_PROFILE_FILE_H
#define KAIROPAD_PLATFORM_PS4_PROFILE_FILE_H

#include "kairopad/profile_loader.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Load the local default.json profile from the PS4 data directory.
 * If the file is absent, too large, malformed, or invalid, the core loader
 * selects the compiled-in Warzone preset. No remote access is performed.
 */
int kp_ps4_profile_load_default(KpLoadedProfile *out);

#ifdef __cplusplus
}
#endif

#endif
