/*
 * KairoPad Virtual DS4 output.
 *
 * This is the KairoPad adaptation of the user's previously tested D3vilPS4
 * direct-virtual-DS4 implementation. The MBus/klog DeviceId discovery flow,
 * AddDevice ABI, 120-byte OrbisPadData layout, and 250 Hz InsertData cadence
 * are retained. The input type and logical button translation are KairoPad's.
 * No kernel hooks, credential elevation, or kernel patches are used.
 */
#include "kairopad/platform/ps4/payload/virtual_ds4.h"

#include "xcp_klog_watch.h"
#include "xcp_log.h"

#include <orbis/libkernel.h>
#include <orbis/_types/pad.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "kairopad/mapper.h"
#include "kairopad/user_select.h"

/* Sony VDA ABI as validated by the old D3vilPS4 payload on the target PS4. */
typedef struct KpVdaAddParam {
    int32_t size;
    int32_t user_id;
    int32_t pad[6];
} KpVdaAddParam;

_Static_assert(sizeof(KpVdaAddParam) == 32,
               "VDA AddDevice parameter must be 32 bytes");
_Static_assert(sizeof(OrbisPadData) == 120, "OrbisPadData layout mismatch");
_Static_assert(offsetof(OrbisPadData, leftStick) == 4,
               "OrbisPadData left stick offset mismatch");
_Static_assert(offsetof(OrbisPadData, touch) == 52,
               "OrbisPadData touch offset mismatch");

#define KP_VDA_DEVICE_TYPE_DIRECT 1
#define KP_VDA_USER_SELECT       1
#define KP_VDA_PROBE_MS          1000
#define KP_VDA_WAIT_MS           5000
#define KP_VDA_OWNER_WAIT_MS     2500
#define KP_VDA_AUTO_CROSS_FRAMES 18u
#define KP_USER_ALREADY_INITIALIZED 0x80960003u
#define KP_VDA_SAMPLE_US         4000u
#define KP_VDA_MOTION_OFFSET     12u
#define KP_VDA_MOTION_FLOATS     10u

#define KP_ORBIS_BTN_SHARE       0x00000001u
#define KP_ORBIS_BTN_L3          0x00000002u
#define KP_ORBIS_BTN_R3          0x00000004u
#define KP_ORBIS_BTN_OPTIONS     0x00000008u
#define KP_ORBIS_BTN_UP          0x00000010u
#define KP_ORBIS_BTN_RIGHT       0x00000020u
#define KP_ORBIS_BTN_DOWN        0x00000040u
#define KP_ORBIS_BTN_LEFT        0x00000080u
#define KP_ORBIS_BTN_L2          0x00000100u
#define KP_ORBIS_BTN_R2          0x00000200u
#define KP_ORBIS_BTN_L1          0x00000400u
#define KP_ORBIS_BTN_R1          0x00000800u
#define KP_ORBIS_BTN_TRIANGLE    0x00001000u
#define KP_ORBIS_BTN_CIRCLE      0x00002000u
#define KP_ORBIS_BTN_CROSS       0x00004000u
#define KP_ORBIS_BTN_SQUARE      0x00008000u
#define KP_ORBIS_BTN_TOUCHPAD    0x00100000u

typedef int32_t (*KpPadInitFn)(void);
typedef int32_t (*KpPadPrivilegeFn)(int32_t);
typedef int32_t (*KpVdaAddFn)(void *, int32_t);
typedef int32_t (*KpVdaInsertFn)(int32_t, const void *);
typedef int32_t (*KpVdaDeleteFn)(int32_t);
typedef int32_t (*KpUserServiceInitializeFn)(void *);
typedef int32_t (*KpUserServiceGetUserFn)(int32_t *);
typedef int32_t (*KpUserServiceGetLoginListFn)(void *);
typedef int32_t (*KpUserServiceTerminateFn)(void);

typedef struct KpUserServiceLoginUserIdList {
    int32_t user_id[KP_USER_LOGIN_LIST_COUNT];
} KpUserServiceLoginUserIdList;

_Static_assert(sizeof(KpUserServiceLoginUserIdList) == 16,
               "UserService login list must contain four 32-bit user IDs");

static int32_t g_mbus_module = -1;
static int32_t g_pad_module = -1;
static int32_t g_user_service_module = -1;
static int32_t g_vpad_handle = -1;
static int g_vpad_active;
static int g_user_service_owned;
static int g_klog_watch_open;
static int g_user_selection_pending;
static int g_user_assignment_confirmed;
static int g_auto_user_accept;
static int32_t g_target_user_id = -1;
static uint32_t g_vpad_owner_user_id = 0xFFFFFFFFu;
static uint64_t g_vpad_device_id;
static xcp_klog_watch g_klog_watch;
static KpUserServiceTerminateFn g_user_service_terminate;
static uint64_t g_vpad_timestamp;
static uint8_t g_vpad_count;

static void kp_build_pad_sample(const KpOutputState *state,
                                OrbisPadData *out);

static KpPadInitFn g_pad_init;
static KpPadPrivilegeFn g_pad_set_privilege;
static KpVdaAddFn g_vda_add;
static KpVdaInsertFn g_vda_insert;
static KpVdaDeleteFn g_vda_delete;

static int32_t kp_payload_load_module(const char *name)
{
    char path[160];
    int32_t handle;

    if (name == NULL || name[0] == '\0')
        return -1;

    (void)snprintf(path, sizeof(path), "/system/common/lib/%s", name);
    handle = (int32_t)sceKernelLoadStartModule(path, 0, NULL, 0, NULL, NULL);
    if (handle > 0)
        return handle;

    return (int32_t)sceKernelLoadStartModule(name, 0, NULL, 0, NULL, NULL);
}

static int32_t kp_payload_resolve(int32_t module, const char *name,
                                 void **address)
{
    int32_t rc;

    if (module <= 0 || name == NULL || address == NULL)
        return -1;

    *address = NULL;
    rc = (int32_t)sceKernelDlsym(module, name, address);
    if (rc != 0 || *address == NULL) {
        printf("[KairoPad][VPAD] dlsym %s failed: 0x%08x\n",
               name, (unsigned int)rc);
        return rc != 0 ? rc : -1;
    }
    return 0;
}

static int kp_payload_user_service_detect(int32_t *selected_user,
                                          int *auto_accept)
{
    KpUserServiceInitializeFn initialize = NULL;
    KpUserServiceGetUserFn get_foreground = NULL;
    KpUserServiceGetUserFn get_initial = NULL;
    KpUserServiceGetLoginListFn get_login_list = NULL;
    KpUserServiceLoginUserIdList login_list;
    void *address = NULL;
    uint32_t priority = 0x2BCu;
    int32_t init_rc;
    int32_t foreground_user = -1;
    int32_t initial_user = -1;
    int32_t foreground_rc = -1;
    int32_t initial_rc = -1;
    int32_t login_rc = -1;
    KpUserSelectionResult selection;
    uint32_t i;

    if (selected_user == NULL || auto_accept == NULL)
        return -1;

    *selected_user = -1;
    *auto_accept = 0;
    memset(&login_list, 0xFF, sizeof(login_list));

    g_user_service_module = kp_payload_load_module("libSceUserService.sprx");
    if (g_user_service_module <= 0) {
        printf("[KairoPad][USER] UserService module unavailable: 0x%08x; account picker remains keyboard-controllable.\n",
               (unsigned int)g_user_service_module);
        return -1;
    }

#define KP_USER_RESOLVE(fn, symbol) do { \
        address = NULL; \
        if (kp_payload_resolve(g_user_service_module, (symbol), &address) != 0) { \
            printf("[KairoPad][USER] dlsym %s unavailable; automatic selection disabled.\n", \
                   (symbol)); \
            return -1; \
        } \
        (fn) = (__typeof__(fn))address; \
    } while (0)

    KP_USER_RESOLVE(initialize, "sceUserServiceInitialize");
    KP_USER_RESOLVE(get_login_list, "sceUserServiceGetLoginUserIdList");

    address = NULL;
    if (kp_payload_resolve(g_user_service_module,
                           "sceUserServiceGetForegroundUser", &address) == 0)
        get_foreground = (KpUserServiceGetUserFn)address;

    address = NULL;
    if (kp_payload_resolve(g_user_service_module,
                           "sceUserServiceGetInitialUser", &address) == 0)
        get_initial = (KpUserServiceGetUserFn)address;

    address = NULL;
    if (kp_payload_resolve(g_user_service_module,
                           "sceUserServiceTerminate", &address) == 0)
        g_user_service_terminate = (KpUserServiceTerminateFn)address;
#undef KP_USER_RESOLVE

    init_rc = initialize(&priority);
    printf("[KairoPad][USER] sceUserServiceInitialize(priority=0x%08x)=0x%08x\n",
           (unsigned int)priority, (unsigned int)init_rc);
    if (init_rc == 0) {
        g_user_service_owned = 1;
    } else if ((uint32_t)init_rc != KP_USER_ALREADY_INITIALIZED) {
        printf("[KairoPad][USER] UserService initialization unavailable; no user will be guessed.\n");
        return init_rc;
    } else {
        printf("[KairoPad][USER] UserService was already initialized; continuing read-only queries.\n");
    }

    if (get_foreground != NULL)
        foreground_rc = get_foreground(&foreground_user);
    if (get_initial != NULL)
        initial_rc = get_initial(&initial_user);
    login_rc = get_login_list(&login_list);

    printf("[KairoPad][USER] GetForegroundUser rc=0x%08x user=0x%08x\n",
           (unsigned int)foreground_rc, (unsigned int)foreground_user);
    printf("[KairoPad][USER] GetInitialUser rc=0x%08x user=0x%08x\n",
           (unsigned int)initial_rc, (unsigned int)initial_user);
    if (login_rc != 0) {
        printf("[KairoPad][USER] GetLoginUserIdList failed: 0x%08x; automatic selection disabled.\n",
               (unsigned int)login_rc);
        return login_rc;
    }

    printf("[KairoPad][USER] Logged-in user IDs:");
    for (i = 0; i < KP_USER_LOGIN_LIST_COUNT; ++i)
        printf(" %08x", (unsigned int)login_list.user_id[i]);
    printf("\n");

    selection = kp_user_selection_resolve(
        foreground_rc == 0 ? foreground_user : -1,
        initial_rc == 0 ? initial_user : -1,
        login_list.user_id, selected_user, auto_accept);

    if (selection == KP_USER_SELECTION_SELECTED) {
        printf("[KairoPad][USER] Selected current user candidate=0x%08x auto_accept=%s\n",
               (unsigned int)*selected_user,
               *auto_accept ? "Y" : "N");
    } else if (selection == KP_USER_SELECTION_AMBIGUOUS) {
        printf("[KairoPad][USER] Multiple accounts are signed in and no foreground/initial match is available; leaving account choice to keyboard input.\n");
    } else {
        printf("[KairoPad][USER] No signed-in human account found; login remains a console-owned action.\n");
    }

    return (int)selection;
}

static void kp_payload_vpad_note_owner(uint32_t owner_user_id)
{
    if (!kp_user_id_is_human((int32_t)owner_user_id)) {
        printf("[KairoPad][USER] Owner event did not identify a human user: 0x%08x; account selection remains pending.\n",
               (unsigned int)owner_user_id);
        return;
    }

    g_vpad_owner_user_id = owner_user_id;
    g_user_assignment_confirmed = 1;
    g_user_selection_pending = 0;

    if (g_target_user_id >= 0 &&
        owner_user_id != (uint32_t)g_target_user_id) {
        printf("[KairoPad][USER] Console assigned DeviceId=0x%llx to user 0x%08x (foreground hint was 0x%08x); using the console-confirmed owner.\n",
               (unsigned long long)g_vpad_device_id,
               (unsigned int)owner_user_id,
               (unsigned int)g_target_user_id);
    } else {
        printf("[KairoPad][USER] Virtual controller assigned to user 0x%08x.\n",
               (unsigned int)owner_user_id);
    }

    if (g_klog_watch_open) {
        xcp_klog_watch_close(&g_klog_watch);
        g_klog_watch_open = 0;
    }
}

static int32_t kp_payload_vpad_send_auto_cross(void)
{
    KpOutputState select_state;
    KpOutputState neutral_state;
    OrbisPadData sample;
    uint32_t i;
    int32_t rc = 0;

    memset(&select_state, 0, sizeof(select_state));
    memset(&neutral_state, 0, sizeof(neutral_state));
    select_state.buttons = KP_BTN_CROSS;

    /* Let Login Manager finish presenting the assignment prompt after the
     * first neutral report. This is a normal controller Cross, not an MBus
     * binding shortcut or a login bypass. */
    kp_build_pad_sample(&neutral_state, &sample);
    rc = g_vda_insert(g_vpad_handle, &sample);
    if (rc != 0)
        return rc;
    sceKernelUsleep(150000u);

    for (i = 0; i < KP_VDA_AUTO_CROSS_FRAMES; ++i) {
        kp_build_pad_sample(&select_state, &sample);
        rc = g_vda_insert(g_vpad_handle, &sample);
        if (rc != 0)
            break;
        sceKernelUsleep(KP_VDA_SAMPLE_US);
    }

    kp_build_pad_sample(&neutral_state, &sample);
    {
        int32_t release_rc = g_vda_insert(g_vpad_handle, &sample);
        if (rc == 0)
            rc = release_rc;
    }
    return rc;
}

static uint8_t kp_axis_to_ds4(int16_t value)
{
    int32_t axis = value;

    if (axis < -32767)
        axis = -32767;
    if (axis > 32767)
        axis = 32767;

    /* Round to the nearest 8-bit DS4 step instead of truncating small values.
     * Without rounding, low-amplitude mouse aim can collapse to the neutral
     * center value (128) even after applying the profile sensitivity. */
    if (axis < 0)
        return (uint8_t)(128 - (((-axis * 128) + 16383) / 32767));
    return (uint8_t)(128 + (((axis * 127) + 16383) / 32767));
}

/* Translate KairoPad's logical button bits to the OrbisPadData DS4 mask. */
static uint32_t kp_buttons_to_orbis(const KpOutputState *state)
{
    uint32_t in = state != NULL ? state->buttons : 0u;
    uint32_t out = 0u;

    if ((in & KP_BTN_L3) != 0u)          out |= KP_ORBIS_BTN_L3;
    if ((in & KP_BTN_R3) != 0u)          out |= KP_ORBIS_BTN_R3;
    if ((in & KP_BTN_OPTIONS) != 0u)     out |= KP_ORBIS_BTN_OPTIONS;
    if ((in & KP_BTN_DPAD_UP) != 0u)     out |= KP_ORBIS_BTN_UP;
    if ((in & KP_BTN_DPAD_RIGHT) != 0u)  out |= KP_ORBIS_BTN_RIGHT;
    if ((in & KP_BTN_DPAD_DOWN) != 0u)   out |= KP_ORBIS_BTN_DOWN;
    if ((in & KP_BTN_DPAD_LEFT) != 0u)   out |= KP_ORBIS_BTN_LEFT;
    if (state != NULL && state->l2 != 0u) out |= KP_ORBIS_BTN_L2;
    if (state != NULL && state->r2 != 0u) out |= KP_ORBIS_BTN_R2;
    if ((in & KP_BTN_L1) != 0u)          out |= KP_ORBIS_BTN_L1;
    if ((in & KP_BTN_R1) != 0u)          out |= KP_ORBIS_BTN_R1;
    if ((in & KP_BTN_TRIANGLE) != 0u)   out |= KP_ORBIS_BTN_TRIANGLE;
    if ((in & KP_BTN_CIRCLE) != 0u)     out |= KP_ORBIS_BTN_CIRCLE;
    if ((in & KP_BTN_CROSS) != 0u)      out |= KP_ORBIS_BTN_CROSS;
    if ((in & KP_BTN_SQUARE) != 0u)     out |= KP_ORBIS_BTN_SQUARE;
    if ((in & KP_BTN_TOUCHPAD) != 0u)  out |= KP_ORBIS_BTN_TOUCHPAD;

    return out;
}

static void kp_build_pad_sample(const KpOutputState *state, OrbisPadData *out)
{
    float *motion;

    if (out == NULL)
        return;

    memset(out, 0, sizeof(*out));
    motion = (float *)(void *)((uint8_t *)out + KP_VDA_MOTION_OFFSET);
    memset(motion, 0, KP_VDA_MOTION_FLOATS * sizeof(float));
    motion[3] = 1.0f; /* identity quaternion */

    out->leftStick.x = 128u;
    out->leftStick.y = 128u;
    out->rightStick.x = 128u;
    out->rightStick.y = 128u;

    if (state != NULL) {
        out->buttons = kp_buttons_to_orbis(state);
        out->leftStick.x = kp_axis_to_ds4(state->lx);
        out->leftStick.y = kp_axis_to_ds4(state->ly);
        out->rightStick.x = kp_axis_to_ds4(state->rx);
        out->rightStick.y = kp_axis_to_ds4(state->ry);
        out->analogButtons.l2 = state->l2;
        out->analogButtons.r2 = state->r2;
    }

    out->connected = 1u;
    g_vpad_timestamp += KP_VDA_SAMPLE_US;
    ++g_vpad_count;
    out->timestamp = g_vpad_timestamp;
    out->count = g_vpad_count;
}

int kp_payload_vpad_is_active(void)
{
    /* Also report pending init resources so the session failure path can
     * release a UserService instance or retained klog socket even when VDA
     * creation failed before the pad became active. */
    return g_vpad_active || g_user_service_owned || g_klog_watch_open;
}

int kp_payload_vpad_user_selection_pending(void)
{
    return g_vpad_active && g_user_selection_pending;
}

int kp_payload_vpad_poll_user_owner(void)
{
    uint32_t owner_user_id = 0xFFFFFFFFu;
    int rc;

    if (!g_klog_watch_open || !g_user_selection_pending ||
        g_vpad_device_id == 0u)
        return 0;

    /* timeout=0 pumps one non-blocking GoldHEN klog chunk. Main calls this at
     * the app-poll cadence, not on every 250 Hz InsertData tick. */
    rc = xcp_klog_watch_wait_for_owner(&g_klog_watch, g_vpad_device_id,
                                       &owner_user_id, 0);
    if (rc == 1) {
        kp_payload_vpad_note_owner(owner_user_id);
        return g_user_assignment_confirmed ? 1 : 0;
    }
    return 0;
}

void kp_payload_vpad_filter_user_selection(const KpOutputState *input,
                                           KpOutputState *filtered)
{
    kp_user_selection_filter_state(input, filtered);
}

int32_t kp_payload_vpad_init(void)
{
    int32_t rc;
    KpVdaAddParam param;
    uint64_t device_id;
    void *address = NULL;

    if (g_vpad_active)
        return 0;

    printf("[KairoPad][VPAD] Loading MBus before Pad. No credential elevation or kernel patch will be used.\n");
    g_mbus_module = kp_payload_load_module("libSceMbus.sprx");
    if (g_mbus_module <= 0) {
        printf("[KairoPad][VPAD] libSceMbus load failed: 0x%08x\n",
               (unsigned int)g_mbus_module);
        return g_mbus_module != 0 ? g_mbus_module : -1;
    }

    g_pad_module = kp_payload_load_module("libScePad.sprx");
    if (g_pad_module <= 0) {
        printf("[KairoPad][VPAD] libScePad load failed: 0x%08x\n",
               (unsigned int)g_pad_module);
        return g_pad_module != 0 ? g_pad_module : -1;
    }

#define KP_VPAD_RESOLVE(fn, symbol) do { \
        address = NULL; \
        rc = kp_payload_resolve(g_pad_module, (symbol), &address); \
        if (rc != 0) return rc; \
        (fn) = (__typeof__(fn))address; \
    } while (0)

    KP_VPAD_RESOLVE(g_pad_init, "scePadInit");
    KP_VPAD_RESOLVE(g_pad_set_privilege, "scePadSetProcessPrivilege");
    KP_VPAD_RESOLVE(g_vda_add, "scePadVirtualDeviceAddDevice");
    KP_VPAD_RESOLVE(g_vda_insert, "scePadVirtualDeviceInsertData");
    KP_VPAD_RESOLVE(g_vda_delete, "scePadVirtualDeviceDeleteDevice");
#undef KP_VPAD_RESOLVE

    (void)kp_payload_user_service_detect(&g_target_user_id,
                                         &g_auto_user_accept);

    rc = g_pad_init();
    printf("[KairoPad][VPAD] scePadInit()=0x%08x\n", (unsigned int)rc);
    if (rc != 0)
        return rc;

    rc = g_pad_set_privilege(1);
    printf("[KairoPad][VPAD] scePadSetProcessPrivilege(1)=0x%08x\n",
           (unsigned int)rc);
    if (rc != 0)
        printf("[KairoPad][VPAD] privilege request did not succeed; direct AddDevice is still attempted once.\n");

    if (xcp_klog_watch_open(&g_klog_watch) != 0) {
        printf("[KairoPad][VPAD] Klog unavailable. Not calling AddDevice without a way to learn its handle.\n");
        return -1;
    }

    g_klog_watch_open = 1;
    xcp_klog_watch_drain(&g_klog_watch);
    if (!xcp_klog_watch_probe(&g_klog_watch, KP_VDA_PROBE_MS))
        printf("[KairoPad][VPAD] Klog marker was not echoed; AddDevice event may be missed.\n");

    memset(&param, 0, sizeof(param));
    param.size = (int32_t)sizeof(param);
    /* Keep the VDA device unbound. PS4 Login Manager owns the assignment UI;
     * the detected user is used only to confirm that UI with ordinary Cross. */
    param.user_id = KP_VDA_USER_SELECT;

    xcp_klog_watch_mark(XCP_TAG "marker add direct");
    printf("[KairoPad][VPAD] Calling AddDevice(type=%d, size=%d, user=%d).\n",
           KP_VDA_DEVICE_TYPE_DIRECT, (int)param.size, (int)param.user_id);
    rc = g_vda_add(&param, KP_VDA_DEVICE_TYPE_DIRECT);
    printf("[KairoPad][VPAD] scePadVirtualDeviceAddDevice()=0x%08x\n",
           (unsigned int)rc);

    device_id = xcp_klog_watch_wait_for_add(&g_klog_watch, NULL, KP_VDA_WAIT_MS);
    if (device_id == 0u) {
        xcp_klog_watch_close(&g_klog_watch);
        g_klog_watch_open = 0;
        printf("[KairoPad][VPAD] No matching virtual-pad DeviceAdded event. Not retrying because AddDevice may have left an orphan.\n");
        return -1;
    }

    g_vpad_handle = (int32_t)(device_id & 0xFFFFFFFFu);
    if (g_vpad_handle <= 0) {
        printf("[KairoPad][VPAD] Invalid DeviceId/handle: 0x%llx\n",
               (unsigned long long)device_id);
        g_vpad_handle = -1;
        return -1;
    }

    printf("[KairoPad][VPAD] Adopted DeviceId=0x%llx handle=0x%08x\n",
           (unsigned long long)device_id, (unsigned int)g_vpad_handle);
    g_vpad_timestamp = 0u;
    g_vpad_count = 0u;
    g_vpad_device_id = device_id;
    g_vpad_owner_user_id = 0xFFFFFFFFu;
    g_user_assignment_confirmed = 0;
    g_user_selection_pending = 1;
    g_vpad_active = 1;

    {
        OrbisPadData neutral;
        kp_build_pad_sample(NULL, &neutral);
        rc = g_vda_insert(g_vpad_handle, &neutral);
        printf("[KairoPad][VPAD] Initial neutral InsertData=0x%08x\n",
               (unsigned int)rc);
        if (rc != 0) {
            kp_payload_vpad_shutdown();
            return rc;
        }
    }

    {
        uint32_t owner_user_id = 0xFFFFFFFFu;
        int owner_rc = xcp_klog_watch_wait_for_owner(
            &g_klog_watch, device_id, &owner_user_id, 250);

        if (owner_rc == 1)
            kp_payload_vpad_note_owner(owner_user_id);

        if (g_user_selection_pending && g_auto_user_accept &&
            g_target_user_id >= 0) {
            printf("[KairoPad][USER] Current foreground account 0x%08x verified; sending one Cross pulse to accept the standard PS4 controller-assignment prompt.\n",
                   (unsigned int)g_target_user_id);
            rc = kp_payload_vpad_send_auto_cross();
            printf("[KairoPad][USER] Automatic account-picker Cross result=0x%08x\n",
                   (unsigned int)rc);
            owner_user_id = 0xFFFFFFFFu;
            owner_rc = xcp_klog_watch_wait_for_owner(
                &g_klog_watch, device_id, &owner_user_id,
                KP_VDA_OWNER_WAIT_MS);
            if (owner_rc == 1)
                kp_payload_vpad_note_owner(owner_user_id);
        }

        if (g_user_selection_pending) {
            printf("[KairoPad][USER] Account assignment is still pending. Restricted keyboard controls are enabled: W/A/S/D move, Space confirms, C/Ctrl backs out.\n");
        }
    }

    printf("[KairoPad][VPAD] Direct virtual DS4 created. User assignment=%s.\n",
           g_user_assignment_confirmed ? "confirmed" : "pending");
    return 0;
}

int32_t kp_payload_vpad_update(const KpOutputState *state)
{
    OrbisPadData sample;

    if (!g_vpad_active || g_vpad_handle < 0 || g_vda_insert == NULL ||
        state == NULL)
        return -1;

    kp_build_pad_sample(state, &sample);
    return g_vda_insert(g_vpad_handle, &sample);
}

void kp_payload_vpad_shutdown(void)
{
    OrbisPadData neutral;
    int32_t rc;

    if (g_vpad_active && g_vpad_handle >= 0) {
        kp_build_pad_sample(NULL, &neutral);
        if (g_vda_insert != NULL) {
            (void)g_vda_insert(g_vpad_handle, &neutral);
            sceKernelUsleep(KP_VDA_SAMPLE_US);
        }

        if (g_vda_delete != NULL) {
            rc = g_vda_delete(g_vpad_handle);
            printf("[KairoPad][VPAD] DeleteDevice(0x%08x)=0x%08x\n",
                   (unsigned int)g_vpad_handle, (unsigned int)rc);
        }

        g_vpad_handle = -1;
        g_vpad_active = 0;
        printf("[KairoPad][VPAD] Virtual DS4 stopped.\n");
    }

    if (g_klog_watch_open) {
        xcp_klog_watch_close(&g_klog_watch);
        g_klog_watch_open = 0;
    }
    g_user_selection_pending = 0;
    g_user_assignment_confirmed = 0;
    g_vpad_device_id = 0u;
    g_vpad_owner_user_id = 0xFFFFFFFFu;

    if (g_user_service_owned && g_user_service_terminate != NULL) {
        int32_t user_rc = g_user_service_terminate();
        printf("[KairoPad][USER] sceUserServiceTerminate()=0x%08x\n",
               (unsigned int)user_rc);
    }
    g_user_service_owned = 0;
    g_user_service_module = -1;
    g_user_service_terminate = NULL;
    g_target_user_id = -1;
    g_auto_user_accept = 0;
}
