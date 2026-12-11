#ifndef KAIROPAD_UPDATE_CHECKER_H
#define KAIROPAD_UPDATE_CHECKER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KP_VERSION_TEXT_CAP 32u
#define KP_RELEASE_URL_CAP 256u
#define KP_SHA256_HEX_CAP 65u

typedef struct KpSemVer {
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
    uint32_t prerelease_number;
    uint8_t prerelease_stage; /* 1=alpha, 2=beta, 3=rc, 4=stable */
} KpSemVer;

typedef struct KpRemoteRelease {
    char version[KP_VERSION_TEXT_CAP];
    char release_url[KP_RELEASE_URL_CAP];
    char asset_sha256[KP_SHA256_HEX_CAP];
    uint8_t prerelease;
} KpRemoteRelease;

typedef enum KpUpdateResult {
    KP_UPDATE_ERROR = -1,
    KP_UPDATE_CURRENT = 0,
    KP_UPDATE_AVAILABLE = 1
} KpUpdateResult;

/* Supports numeric SemVer core + alpha.N, beta.N, rc.N or stable release. */
int kp_semver_parse(const char *text, KpSemVer *out);
int kp_semver_compare(const KpSemVer *a, const KpSemVer *b);

/*
 * Network adapter contract: fetch_release() must use HTTPS with certificate
 * validation, allowlisted GitHub hosts/repository, response-size/time limits,
 * and signature verification for the version manifest. It returns parsed
 * release metadata only after those checks pass. No binary is installed here.
 */
typedef int (*KpFetchReleaseFn)(void *context, KpRemoteRelease *out);

typedef struct KpUpdateChecker {
    KpFetchReleaseFn fetch_release;
    void *context;
} KpUpdateChecker;

KpUpdateResult kp_update_checker_check(const char *current_version,
                                      KpUpdateChecker *checker,
                                      KpRemoteRelease *remote_release);

#ifdef __cplusplus
}
#endif
#endif
