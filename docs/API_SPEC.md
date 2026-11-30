# Local mower API specification

This document specifies the reverse-engineered local API used by the Lyfco
mower integration. It describes the observed protocol only; it is not an
official Miotlink or EGRobot specification.

## 1. Scope

The API has two transports:

| Transport | Port | Purpose |
| --- | ---: | --- |
| UDP | `64536` | AP discovery and Wi-Fi provisioning |
| TCP | `9600` | Normal LAN status and control |

The implementation supports the tested `M10_1.5.4` device family. It is not
proof of compatibility with every Miotlink or EGRobot product.

## 2. Security and safety

- Communication is local; no cloud or mower account is required after pairing.
- `SearchAck` contains Wi-Fi credentials in clear text. Clients must extract
  only model, firmware, MAC, and addresses, and must not log or retain the full
  response.
- Movement and blade commands change physical equipment. Run them outdoors,
  keep the mower in sight, and keep the physical stop control available.
- The protocol provides no alarm acknowledgement or alarm-reset command.
- TCP has a single active session. A client must not leave a persistent
  connection open when another application or integration needs it.

## 3. Transport framing

### 3.1 VSP frame

Both UDP provisioning and TCP LAN data use Miotlink VSP frames.

```text
offset 0  : "0h"
offset 2  : 16-bit big-endian frame length
offset 8  : XOR key and body flag
offset 20 : UTF-8/Latin-1 message body
```

At least offsets `8` through the end are XOR-encoded with byte `0x30`.

```text
0h <length> ... <key/control bytes> ... <XOR-encoded body>
```

The implementation uses `0x65` at offset `8` and `1` at offset `15` when
constructing frames. The 20-byte header is not part of the message body.

### 3.2 Inner UART frame

TCP operation bodies contain ASCII UART commands:

```text
##LLMARKBODYCRC\r\n
```

Fields:

| Field | Description |
| --- | --- |
| `##` | Frame marker |
| `LL` | Two-digit declared inner length |
| `MARK` | One-character operation mark |
| `BODY` | Optional operation-specific body |
| `CRC` | Four hexadecimal characters |
| `\r\n` | Frame terminator |

The declared length is `len(mark) + len(body) + 6`. The CRC is the 16-bit
two's complement of the sum of the ASCII bytes before the CRC.

Before the inner frame is sent over TCP, it is wrapped as:

```text
CodeName=GetUartData&Chn=0&Len=<inner_length>&UserBinaryData=<inner_frame>
```

## 4. UDP discovery API

### `DISCOVER`

Request:

```text
destination: 192.168.4.1:64536
payload: CodeName=Search&port=<client_udp_port>
```

For normal LAN discovery, use the mower's reserved LAN IP in place of
`192.168.4.1`.

Response prefix:

```text
CodeName=SearchAck
```

Safe fields:

| Field | Type | Meaning |
| --- | --- | --- |
| `ByName` | string | Protocol/model identifier, for example `M10` |
| `DevName` | string | Device identifier, for example `M10_1.5.4` |
| `Mac` | MAC string | Device MAC address |
| `Mip` | string | Internal `portbacktickIP` representation |

Credential and network fields such as `StaId`, `StaPd`, `ApId`, and `ApPd`
must not be returned by an integration API or persisted.

The tested firmware may declare 256 VSP bytes while sending 255 bytes. The
decoder tolerates a one-byte-short response but rejects larger truncation.

## 5. Wi-Fi provisioning API

### `SET_WIFI`

Precondition: the mower is in AP/pairing mode and exposes
`MLinkAp_*` or `MiotLinkAp_*`.

AP address:

```text
192.168.4.1:64536
```

Request prefix:

```text
CodeName=SetWifi
```

Required selection fields:

| Field | Type | Description |
| --- | --- | --- |
| `Mac` | MAC string | Mower AP MAC/BSSID |
| `ApId` | string | Mower AP SSID |
| `StaId` | string | Target 2.4 GHz Wi-Fi SSID |
| `StaPd` | string | Target Wi-Fi password; may be empty |
| `Mode` | integer | `2` for station/connect mode |
| `port` | integer | Local UDP response port |

The implementation adds the values from `SearchAck`, then replaces the Wi-Fi
selection fields above. The target SSID and password must not contain `&`, `=`,
or line breaks. Password characters must be representable as Latin-1.

Expected acknowledgement:

```text
CodeName=SetWifiAck&Result=1&Mac=<mower_mac>
```

`Result=1` means the settings were accepted. The mower AP may disappear before
the acknowledgement arrives. After acceptance, wait 30–60 seconds and reserve
the assigned LAN address in the router.

## 6. TCP LAN API

### Connection

```text
host: configured mower LAN IP or hostname
port: 9600
```

Open one TCP connection, send `CodeName=Search`, then send inner UART queries.
The implementation reconnects once after a connection failure and holds a
heartbeat while the session is active.

Normal polling interval: 30 seconds.

### Read operations

| Mark | Input | Read result |
| --- | --- | --- |
| `V` | none | Firmware identifier |
| `W` | none | Runtime, charge time, voltage, and alarm flags |
| `R` | none | Six working-area records |
| `S` | day `0`–`6` | One weekday schedule |
| `F` | none | Complete mower configuration |
| `O` | none | PIN status, unreliable on tested firmware |

Day numbering uses `0` for Sunday and `6` for Saturday.

### Firmware operations

The tested and documented LAN API exposes one firmware read mechanism:

| Operation | Mechanism | Result |
| --- | --- | --- |
| Read firmware | Inner mark `V` | Firmware/build identifier |
| Read firmware identity | UDP `SearchAck` field `DevName` | Device identifier such as `M10_1.5.4` |

The repository integration has no implemented firmware download or upload
operation. No OTA mark, binary transfer envelope, firmware checksum, image
size, image hash, signing format, bootloader command, or firmware
progress/status parser is implemented here.

Do not infer `V` to mean an OTA feature: it reports firmware information and
does not download or upload a package. Firmware transfer must remain marked
`unknown`/`unsupported` until an observed wire exchange and explicit response
format have been verified.

### 10.0 APK-derived command ground truth

The decompiled EGRobot APK `6.1.1` centralizes UART action generation in
`MlccBuilder.buildMlccAction(actionName, bodyMap)`. It confirms:

| APK action | Inner UART command |
| --- | --- |
| Remote auto | `Y5` |
| Remote manual | `Y6` |
| Return home | `Y7` |
| Stop/power off | `Y0` |
| Manual left/right | `Y3` / `Y4` |
| Manual forward/reverse | `Y1` / `Y2` |
| Toggle knife/blade | `Y8` |
| Read/write configuration | `F` / `F<body>` |
| Set clock | `T<body>` |
| Working areas | `R` / `R<body>` |
| Weekday schedule | `S` / `S<body>` |
| Password request/write | `O` / `O<body>` and `N<body>` |
| Alarm/status query | `W` |
| Firmware/device version | `V` |

The APK wraps every inner command as
`CodeName=GetUartData&Chn=0&Len=<length>&UserBinaryData=<frame>`.
It confirms TCP `9600`, AP UDP `64536`, and M10 device identity
`M10_1.5.4`, but does not introduce a verified OTA upload/download mark.

### 10.1 Firmware updater executable evidence

A static analysis of `MowerUpdateV1.1(1) 2018.exe` found a real firmware-update
implementation. The executable is a 32-bit Microsoft MFC GUI PE32, built in
2017. It was not executed.

File facts:

| Item | Value |
| --- | --- |
| Size | `1,652,736` bytes |
| SHA-256 | `fbb5dfa2ca7938bcf1b6129a6e4f91a9a4f95c9cb040762a8389180b9cfa56cc` |
| SHA-1 | `f810e15d5ad3a22e47833f25633bb2412c679cd7` |
| Authenticode/signature directory | Absent |
| Source path embedded in PDB | `E:\Work\Software\MowerUpdate\MowerUpdate2\Release\MowerUpdate.pdb` |

Static evidence:

- Imports `WS2_32.dll` and constructs sockets with `socket`, `connect`, `send`,
  `recv`, `select`, `bind`, `sendto`, and `recvfrom`.
- Imports `CreateFileW`, `ReadFile`, `WriteFile`, `GetFileSize`, and
  `GetTempFileNameW`, consistent with selecting and reading an update file.
- Contains `CMowerUpdateDlg`, `CAsyncSocket`, and `CSocket`.
- Displays `MowerUpdate`, `Firmware update failed!`,
  `Device is being updated: %d Total: %d`, and
  `Firmware update is successful!`.
- Uses local target `192.168.4.1` and TCP port `9600`.
- Builds the known Miotlink VSP frame rather than HTTP, FTP, or a standard
  vendor SDK call.

The most specific packet constructor sets this VSP header and body:

```text
magic:             "0h"
declared length:   208 bytes
offset 8:          0x65
offset 10-11:      200
offset 15:         1
body:              CodeName=GetUartData&Chn=0&Len=138&UserBinaryData=
```

This is followed by 138 bytes of inner update payload. The constructor XORs
offset `8` through the end of the 208-byte frame with `0x30`.

The executable does not embed a clearly identifiable firmware image. It reads
an update file from disk and sends it in the transfer loop below. No firmware
M10/E1750 image or obvious `.bin`, `.hex`, `.s19`, `.elf`, `.fw`, `.img`, or
`.dat` resource was found.

The downloaded candidate `SmartMowerPlusV3.0.7.AES` is `124,928` bytes and
SHA-256 `26f2e967afe89848ff167b9f849de326756e8b49bab50d521cb3f7cd5996ebf2`.
It has no standard encrypted-container or firmware-image header and contains
no confirmed M10/E1750 identity. It must not be assumed to be an AES-256
encrypted payload or a compatible mower firmware image without the missing
container/key/format specification.

It contains strong Cortex-M/STM32 structure. File offset `0x400` has a likely
initial SRAM stack pointer `0x20000f60`, reset vector `0x08006144`, and a
coherent Cortex-M exception-vector region. If offset `0x400` maps to Flash
`0x08000000`, the remaining 123,904 bytes resemble a Flash image through
`0x0801e3ff`. This identifies the payload family as likely STM32-style
Cortex-M firmware, not the exact MCU part, and is not proof of compatibility.

The file-reading code imports `CreateFileW`, `GetFileSize`, `ReadFile`,
`SetFilePointer`, `CFile`, `CFileDialog`, and `GetOpenFileNameW`. The visible
file filter is generic (`All Files (*.*)`), and the file itself is not
identified by an embedded model/version filter.

The transfer loop:

1. Reads a firmware file.
2. Builds a 208-byte VSP frame.
3. Sends it on TCP `9600`.
4. Waits for an 84-byte receive.
5. Checks the receive against update-acknowledgement bytes.
6. Updates `Device is being updated: <count> Total: <count>`.
7. Continues until the file is consumed or reports success/failure.

The executable therefore proves the OTA/update capability exists on this
platform, but not every transfer detail is verified. The inner 138-byte
payload layout, acknowledgment bytes, block size, checksum fields, firmware
format, and abort/restart semantics still require a controlled packet capture
or emulator to document safely.

### `W` status schema

The inner W body is numeric:

```text
<runtime6><charge4><voltage4><alarm14>
```

| Segment | Width | Unit or format |
| --- | ---: | --- |
| Runtime | 6 | whole hours |
| Charge time | 4 | whole hours |
| Voltage | 4 | hundredths of a volt |
| Alarm flags | 14 | Boolean digits; `1` means active |

Example body shape:

```text
12345600752730100000000000000
```

`voltage = integer_value / 100`.

Alarm flag meanings:

| Index | Meaning |
| ---: | --- |
| 1 | Boundary wire broken |
| 2 | Charging station without power |
| 3 | Low or abnormal battery |
| 4 | Left wheel motor overload |
| 5 | Right wheel motor overload |
| 6 | Blade motor overload |
| 7 | Lift sensor |
| 8 | Pressure sensor |
| 9 | Collision sensor |
| 10 | Handle sensor |
| 11 | Excessive tilt |
| 12–14 | Unknown; reserved |

The W response does not directly contain mowing, docking, charging, blade,
rain, or battery-state-of-charge fields.

### `R` working-area schema

Each response body is:

```text
<area1><located><enabled>
```

`area` is `1`–`6`; `located` and `enabled` are Boolean digits.

### `S` schedule schema

Read body:

```text
<day><edge><startHH><startMM><area1_minutes><area2_minutes><area3_minutes><area4_minutes><area5_minutes><area6_minutes>
```

| Segment | Width | Constraints |
| --- | ---: | --- |
| Day | 1 | `0`–`6` |
| Edge mowing | 1 | `0` or `1` |
| Start hour | 2 | `0`–`23` |
| Start minute | 2 | `0`–`59` |
| Each area duration | 3 | `0`–`250`, multiples of 10 |

The complete body is 24 characters.

Write body:

```text
<day><edge><startHH><startMM><area1:03d><area2:03d><area3:03d><area4:03d><area5:03d><area6:03d>
```

After one write, a client reads the same day and requires an exact match.
The integration may retry read-back three times.

Changing only the start time preserves edge-mowing and area durations. A new
total duration is only supported through the full schedule action because a
single time range cannot redistribute it across six areas.

### `F` configuration schema

The complete 11-character body is:

```text
<mower_address2><language_code2><range_level1><ultrasonic1><rain1><touch1><pressure1><compass1><audible_alarm1>
```

`range_level` must be `0`–`4`; sensor fields are `0` or `1`.

## 7. Write operations

### Movement and control

| Operation | Inner mark/body | Effect |
| --- | --- | --- |
| Stop/pause | `Y0` | Stop |
| Forward | `Y1` | Manual forward |
| Reverse | `Y2` | Manual reverse |
| Left | `Y3` | Manual left |
| Right | `Y4` | Manual right |
| Automatic mow | `Y5` | Start automatic mowing |
| Manual mode | `Y6` | Enable manual mode |
| Return to charger | `Y7` | Return to charger |
| Toggle blade | `Y8` | Stateless blade toggle |

Complete inner frame:

```text
##08Y<0-8><CRC>\r\n
```

Verified CRC values for `Y0`–`Y8` range from `FEC9` to `FEC1`.

No readback confirms blade state. No beep/find-device command is documented.

### Clock

Mark: `T`

Body:

```text
YYYYMMDDWHHMMSS
```

| Segment | Width | Meaning |
| --- | ---: | --- |
| Date | 8 | Local `YYYYMMDD` |
| Weekday | 1 | Java Calendar weekday: `1` is Sunday |
| Time | 6 | Local `HHMMSS` |

The protocol can confirm TCP transmission but cannot read the mower clock back.

### Schedule write

Mark: `S`

Body: day, edge, start time, and six area durations. The write is transmitted
once and followed by read-back verification.

### Rain sensor write

Mark: `F`

The client reads the complete F configuration, replaces only the rain-sensor
field, writes the complete body once, then reads F back and requires a match.

## 8. Expected response behavior

| Condition | Result |
| --- | --- |
| Valid TCP/W response | Status object returned |
| EOF or connection close before a complete VSP frame | Connection error |
| Invalid VSP header or length | Protocol error |
| Invalid inner CRC or mark | Frame ignored or protocol error |
| Timeouts during a status read | One reconnect attempt, then connection error |
| Schedule or rain read-back mismatch | Write verification error |
| Unknown W alarm digits | Reserved or unknown |

## 9. Inferred fields

The integration intentionally derives state without writing it to the mower:

| Field | Basis |
| --- | --- |
| Estimated battery percent | Tested M10 voltage curve |
| Docked | Sustained charging signature or confirmed return context |
| Charging | Sustained voltage behavior while docked |
| Inferred rain | Automatic-run return with no home, low-battery, or alarm context |
| Mowing or returning | Command/voltage state inference |

These fields are heuristics and must not be represented as physical direct
readings.

## 10. Compatibility

Verified against:

```text
model: M10
firmware: M10_1.5.4
TCP: 9600
UDP AP provisioning: 192.168.4.1:64536
```

Other M10 or EGRobot-compatible mowers may share the framing and marks, but
field layouts and firmware behavior can differ. Unknown responses must be
validated without inventing meaning.
