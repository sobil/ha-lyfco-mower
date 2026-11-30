# EGRobot 6.1.1 command map

Source: `EGROBOT_6.1.1_APKPure.apk`

SHA-256:

```text
84a0dcf3f66f825dcc47bc7da16bb3ee271260af6acb40a95f0b58a54feec17
```

Package:

```text
com.box.android.smarthome.gcj.egrobot
```

## Central entry point

The APK centralizes every mower action in:

```text
com.miot.android.data.protocol.MlccBuilder.buildMlccAction(actionName, bodyMap)
```

It wraps a verified inner UART frame:

```text
CodeName=GetUartData&Chn=0&Len=<inner_length>&UserBinaryData=<inner_frame>
```

The frame builder is:

```text
com.miot.android.data.protocol.CommandBuilder.BuildNormalCommand(mark, body)
```

## Command constants

| Action API constant | Inner mark/body | Protocol meaning |
| --- | --- | --- |
| `GECAOJI_REMOTE_AUTO` | `Y5` | Start automatic mowing |
| `GECAOJI_REMOTE_MANUAL` | `Y6` | Manual mode |
| `GECAOJI_REMOTE_HOME` | `Y7` | Return to charger |
| `GECAOJI_REMOTE_POWEROFF` | `Y0` | Stop/pause |
| `GECAOJI_REMOTE_LEFT` | `Y3` | Manual left |
| `GECAOJI_REMOTE_RIGHT` | `Y4` | Manual right |
| `GECAOJI_REMOTE_UP` | `Y1` | Manual forward |
| `GECAOJI_REMOTE_DOWN` | `Y2` | Manual reverse |
| `GECAOJI_REMOTE_KNIFE` | `Y8` | Toggle cutting blade |
| `GECAOJI_CONFIGURE_REQUEST` | `F` | Read configuration |
| `GECAOJI_CONFIGURE_SAVE` | `F<body>` | Write configuration |
| `GECAOJI_TIME_SAVE` | `T<body>` | Set mower clock |
| `GECAOJI_AREA_REQUEST` | `R` | Request working areas |
| `GECAOJI_AREA_SET` / location | `R` or `R<body>` | Area/location command |
| `GECAOJI_AREA_TIME_REQUEST` | `S` + day body | Read schedule |
| `GECAOJI_AREA_TIME_SET` | `S` + day body | Write schedule |
| `GECAOJI_OLD_PASSWORD_REQUEST` | `O` | Request old/PIN password state |
| `GECAOJI_OLD_A_PASSWORD_REQUEST` | `O<body>` | Verify/resend password check |
| `GECAOJI_NEW_PASSWORD_REQUEST` | `N<body>` | Set new password |
| `GECAOJI_QUERY_ALARM` | `W` | Read status/alarm state |
| `GECAOJI_COMMAND_DEVICE_VERSION` | `V` | Read firmware/model info |

The APK also declares these command marks:

```text
W alarm/status
R working-area
S schedule
F configuration
V firmware/device version
N new password
O old password
Y remote action
T clock
```

## Undocumented-by-the-APK findings

The APK source and the repository API spec expose no additional outer action
mark beyond `Y`, `W`, `R`, `S`, `F`, `V`, `N`, `O`, and `T`.

Firmware numeric dispatch values are different: they are internal MCU control
branches, not outer UART action marks. The following are observed in firmware
pseudo-C but are **not documented API commands**:

| Firmware value | Evidence | Confidence | Possible meaning |
| --- | --- | --- | --- |
| `1` | Repeated as branch/select | medium | state selection or UI submode |
| `7` | Repeated with state changes | medium | schedule/edge or UI submode |
| `11` | Repeated with state changes | low | internal state index |
| `13` | Repeated as branch | low | internal state index |
| `14` | Repeated as branch | low | internal state index |
| `0x110` | Low-state dispatch with data targets | low | firmware internal mode/packet state |

No evidence currently proves a new outer UART command such `Z`, `A`, `P`,
`G`, or an unknown value of `Y`. The numeric values above are internal
parameters used by several firmware functions, not necessarily user-facing API
actions.

## Concrete firmware-only branch values

The strongest candidates are repeated across separate firmware dispatch
functions rather than one isolated branch:

| Value | Firmware evidence | Relative confidence |
| --- | --- | --- |
| `0xb` | Used in `FUN_080029f4`, `FUN_080034a0`, `FUN_080056fc`, `FUN_08006ea0`, `FUN_080076fc`, and `FUN_08007acc` | medium |
| `0xd` | Used in the same repeated dispatcher family | medium |
| `0xe` | Used in the same repeated dispatcher family | medium |
| `0x7` | Used in schedule, state, and area-dispatch functions | medium |
| `1` | Used throughout state branches, not unique to mower controls | low |
| `0x110` | Low-state dispatch in `FUN_08007530` with data targets | low |

These values cannot be converted directly into outer UART marks. They are
internal numeric selectors in C/Python-like pseudo-code and may represent:

- UI submode
- one of the existing Y0-Y8 operations
- weekday/area/schedule state
- edge-mow or blade state
- password/setup state

The APK remains the stronger source for the public command API.

## Inner frame construction

`BuildNormalCommand(mark, body)`:

```text
length = len(mark) + len(body) + 6
frame = "##" + two_digit_length + mark + body + crc + "\r\n"
```

Example remote command:

```text
Y1 -> ##08Y1FEC8\r\n
Y2 -> ##08Y2FEC7\r\n
Y3 -> ##08Y3FEC6\r\n
Y4 -> ##08Y4FEC5\r\n
Y5 -> ##08Y5FEC4\r\n
Y6 -> ##08Y6FEC3\r\n
Y7 -> ##08Y7FEC2\r\n
Y8 -> ##08Y8FEC1\r\n
Y0 -> ##08Y0FEC9\r\n
```

CRC is the 16-bit two's complement of the sum of the header, declared length,
mark, and body ASCII bytes.

## Miotlink VSP framing

The APK uses `com.miot.android.utils.VspContent.buildVspContent(...)`:

```text
bytes 0-1: "0h"
bytes 2-3: big-endian frame length
byte 8: 0x65
bytes 10-11: payload length
byte 15: 1
bytes 20+: UTF-8/ISO-8859-1 text
bytes 8+: XOR 0x30
```

TCP port:

```text
9600
```

UDP provisioning/AP port:

```text
64536
```

## M10 SearchAck

The APK embeds the tested M10 response:

```text
CodeName=SearchAck
DevName=M10_1.5.4
ByName=M10
Mip=2`192.168.4.1
UartInfo=0`115200`8`0`256`100
tInfo=5`9600`192.168.1.100
cInfo=1`9600`192.168.1.100
MbInfo=0
```

## Receiver and parser

The APK routes incoming TCP messages through:

```text
SocketClientManager
  -> MmwParseUartUtils.doLinkBindParse(...)
  -> DeviceIReceiver.onDeviceReceiver(...)
```

Status response handling specifically tests UART marks and the `W` alarm
response in `MowerStateQueryActivity`, while configuration and schedule UI
activities validate `F`, `R`, and `S` responses.
