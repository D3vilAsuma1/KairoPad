# KairoPad GoldHEN Plugin and IPC Bridge

## Components

KairoPad uses two separate PS4 components:

- `KairoPad_InputDiag.prx`: GoldHEN plugin. It reads native `libSceKeyboard` / `libSceMouse` input, maps
  snapshots at 100 Hz, and sends KPAD-v1 UDP datagrams to localhost port 3233.
- `KairoPad_VirtualDS4_Safe.elf`: manually started system payload. It receives
  the datagrams and writes Virtual DS4 reports at 250 Hz.

The PRX and system payload are intentionally separate. The mouse is converted to DS4 right-stick input; it is not passed to games as native Raw Input. Do not add the ELF to
`plugins.ini`.

## Build the GoldHEN plugin

```bash
make ps4-kairopad-plugin \
  PS4_TOOLCHAIN="$HOME/ps4dev/OpenOrbis/PS4Toolchain" \
  GOLDHEN_SDK="$HOME/ps4dev/GoldHEN_Plugins_SDK" \
  PS4_CC="clang" PS4_LD="ld.lld"
```

Output:

```text
build/ps4/KairoPad_InputDiag.prx
```

Copy it to `/data/GoldHEN/plugins/KairoPad_InputDiag.prx`. Add one global
entry under the `[default]` section of GoldHEN `plugins.ini`:

```ini
[default]
/data/GoldHEN/plugins/KairoPad_InputDiag.prx
```

Do not put the line under an individual CUSA section if the bridge should be
available to all games. Restart the affected game (or reload GoldHEN plugins)
after changing the PRX or `plugins.ini`.

## Load notification

After input-backend initialization, the plugin displays a PS4 notification in
English:

```text
KairoPad loaded successfully!
Keyboard and mouse bridge is ready.
```

If the UDP socket cannot be opened, the notification reports that warning
instead. The notification confirms plugin initialization; it does not claim
that the manually started Virtual DS4 payload is running.

## IPC protocol

- Transport: UDP over IPv4 loopback (`127.0.0.1`).
- Destination: port `3233` (`KP_IPC_PORT`).
- Version: KPAD protocol version 1.
- Datagram size: 32 bytes.
- Sender rate: one mapped input snapshot per successful 100 Hz input poll.
- The packet carries a monotonic non-zero sequence, button/stick/trigger state,
  and CRC-32. Mouse right-stick deltas are per-snapshot impulses.

The plugin log reports the first successful send immediately and then every
250 packets:

```text
[KairoPad][IPC] UDP TX packets=1 destination=127.0.0.1:3233
```

The payload log reports receive progress every 250 accepted packets:

```text
[KairoPad][IPC] RX packets=250 ...
```

A successful UDP `sendto()` only proves that the local socket accepted the
datagram; end-to-end delivery is confirmed by the payload's `RX packets`
line. The PRX may be started before or after the system payload because the
payload drains stale startup backlog and then accepts fresh sequence numbers.
