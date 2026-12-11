# PS4 virtual-controller user selection

KairoPad creates a direct virtual DS4 with the normal PS4 Login Manager user-
assignment flow. The VDA `AddDevice` parameter remains in the known unbound /
user-select mode; KairoPad does not pass a guessed account ID into that ABI.

## User discovery

Before adding the virtual device, the payload loads `libSceUserService.sprx`
and resolves these exports:

- `sceUserServiceInitialize`
- `sceUserServiceGetForegroundUser` (optional)
- `sceUserServiceGetInitialUser` (optional)
- `sceUserServiceGetLoginUserIdList`
- `sceUserServiceTerminate` (optional; called only if this payload initialized
  UserService itself)

The payload accepts `0x80960003` from `sceUserServiceInitialize` as “already
initialized” and continues with read-only queries. A candidate is accepted
only if it is present in the current login-user list. A foreground-user match
is preferred and may be confirmed automatically even when multiple accounts
are signed in. The initial/primary user is a fallback; it is only auto-confirmed
when it is the sole signed-in human account. If neither condition is met, the
payload does not guess between accounts.

## Account-picker confirmation

After `DEVICE_ADDED`, KairoPad sends a neutral report, waits briefly for the
Login Manager, and checks whether `DEVICE_OWNER_CHANGED` has already arrived.
If a verified foreground user (or a sole signed-in user) is available, KairoPad
sends one short ordinary Cross press through `scePadVirtualDeviceInsertData`.
It then releases Cross and waits for the console's owner-change event. That
event, not the queried user candidate, is the authoritative confirmation that
the pad is assigned.

If automatic confirmation is unavailable or the event does not arrive, the
klog watcher remains open and the input path temporarily forwards only account-
picker controls: left-stick movement (W/A/S/D in the default profile), D-pad,
Cross (Space), and Circle (C / Left Ctrl). Mouse-look, triggers and gameplay
buttons remain neutral. Normal game input is enabled only after owner
assignment is confirmed and the game has focus.

If UserService reports no signed-in human account, KairoPad does not bypass the
PS4 sign-in, passcode, or account-security screens. The user must complete
console sign-in normally.

## PS4 compatibility and safety

Public PS4 homebrew references describe the direct virtual controller as
initially unbound and the Login Manager prompt as being answered by pressing a
button on the controller. The `sceMbusBindDeviceWithUserId` shortcut is not
used; the PS4 AnyController project reports that it faults on PS4. KairoPad
uses neither credential changes nor kernel patches to select an account.

The automatic Cross pulse and the UserService export availability still need
runtime confirmation on the target PS4 firmware. If the Login Manager does not
assign the expected account, KairoPad keeps the controller neutral except for
the restricted picker controls and logs the actual `DEVICE_OWNER_CHANGED`
result when available.
