#include "kairopad/update_checker.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static int fetch_release(void *context, KpRemoteRelease *out)
{
    (void)context;
    memset(out, 0, sizeof(*out));
    strcpy(out->version, "1.3.0-beta.2");
    strcpy(out->release_url,
           "https://github.com/OWNER/REPO/releases/tag/v1.3.0-beta.2");
    strcpy(out->asset_sha256,
           "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    out->prerelease = 1u;
    return 0;
}

int main(void)
{
    KpSemVer a, b;
    KpUpdateChecker checker = {fetch_release, NULL};
    KpRemoteRelease release;

    assert(kp_semver_parse("1.3.0-beta.1", &a));
    assert(kp_semver_parse("1.3.0-beta.2", &b));
    assert(kp_semver_compare(&b, &a) > 0);
    assert(kp_semver_parse("1.3.0-rc.1", &b));
    assert(kp_semver_compare(&b, &a) > 0);
    assert(kp_semver_parse("1.3.0", &b));
    assert(kp_semver_compare(&b, &a) > 0);
    assert(!kp_semver_parse("1.03.0-beta.1", &b));
    assert(!kp_semver_parse("1.3", &b));
    assert(!kp_semver_parse("1.3.0-beta", &b));

    assert(kp_update_checker_check("1.3.0-beta.1", &checker,
                                   &release) == KP_UPDATE_AVAILABLE);
    assert(strcmp(release.version, "1.3.0-beta.2") == 0);

    puts("Update checker tests passed");
    return 0;
}
