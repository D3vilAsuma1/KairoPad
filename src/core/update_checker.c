#include "kairopad/update_checker.h"

#include <stddef.h>
#include <string.h>

static int parse_uint(const char **cursor, uint32_t *value)
{
    const char *p = *cursor;
    uint32_t result = 0u;
    size_t digits = 0u;

    if (*p < '0' || *p > '9')
        return 0;
    if (*p == '0' && p[1] >= '0' && p[1] <= '9')
        return 0; /* SemVer numeric identifiers cannot have leading zeroes. */

    while (*p >= '0' && *p <= '9') {
        uint32_t digit = (uint32_t)(*p - '0');
        if (result > (UINT32_MAX - digit) / 10u)
            return 0;
        result = result * 10u + digit;
        ++p;
        ++digits;
    }

    if (digits == 0u)
        return 0;
    *cursor = p;
    *value = result;
    return 1;
}

int kp_semver_parse(const char *text, KpSemVer *out)
{
    const char *p;
    KpSemVer parsed;

    if (text == NULL || out == NULL)
        return 0;

    memset(&parsed, 0, sizeof(parsed));
    p = text;
    if (!parse_uint(&p, &parsed.major) || *p != '.')
        return 0;
    ++p;
    if (!parse_uint(&p, &parsed.minor) || *p != '.')
        return 0;
    ++p;
    if (!parse_uint(&p, &parsed.patch))
        return 0;

    if (*p == '\0') {
        parsed.prerelease_stage = 4u; /* stable outranks every prerelease */
    } else {
        if (*p++ != '-')
            return 0;
        if (strncmp(p, "alpha.", 6u) == 0) {
            parsed.prerelease_stage = 1u;
            p += 6;
        } else if (strncmp(p, "beta.", 5u) == 0) {
            parsed.prerelease_stage = 2u;
            p += 5;
        } else if (strncmp(p, "rc.", 3u) == 0) {
            parsed.prerelease_stage = 3u;
            p += 3;
        } else {
            return 0; /* Strict project subset: alpha.N, beta.N, rc.N. */
        }
        if (!parse_uint(&p, &parsed.prerelease_number) || *p != '\0')
            return 0;
    }

    *out = parsed;
    return 1;
}

int kp_semver_compare(const KpSemVer *a, const KpSemVer *b)
{
    if (a == NULL || b == NULL)
        return 0;
    if (a->major != b->major) return a->major > b->major ? 1 : -1;
    if (a->minor != b->minor) return a->minor > b->minor ? 1 : -1;
    if (a->patch != b->patch) return a->patch > b->patch ? 1 : -1;
    if (a->prerelease_stage != b->prerelease_stage)
        return a->prerelease_stage > b->prerelease_stage ? 1 : -1;
    if (a->prerelease_number != b->prerelease_number)
        return a->prerelease_number > b->prerelease_number ? 1 : -1;
    return 0;
}

KpUpdateResult kp_update_checker_check(const char *current_version,
                                       KpUpdateChecker *checker,
                                       KpRemoteRelease *remote_release)
{
    KpSemVer current;
    KpSemVer remote;
    KpRemoteRelease candidate;

    if (current_version == NULL || checker == NULL ||
        checker->fetch_release == NULL || remote_release == NULL ||
        !kp_semver_parse(current_version, &current))
        return KP_UPDATE_ERROR;

    memset(&candidate, 0, sizeof(candidate));
    if (checker->fetch_release(checker->context, &candidate) != 0)
        return KP_UPDATE_ERROR;

    if (candidate.version[0] == '\0' || candidate.release_url[0] == '\0' ||
        !kp_semver_parse(candidate.version, &remote))
        return KP_UPDATE_ERROR;

    /* The platform adapter must reject a beta/stable channel mismatch and
     * validate the manifest signature before it returns candidate metadata. */
    if ((remote.prerelease_stage < 4u) != (candidate.prerelease != 0u))
        return KP_UPDATE_ERROR;

    *remote_release = candidate;
    return kp_semver_compare(&remote, &current) > 0
        ? KP_UPDATE_AVAILABLE : KP_UPDATE_CURRENT;
}
