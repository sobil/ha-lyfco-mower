# Commands before the 11:15 pm restart

## Scope and evidence

- Date: **30 November 2026**, timezone **AEDT (UTC+11)**.
- Cutoff: **23:15:00 AEDT = 12:15:00 UTC**, exclusive.
- Source: this conversation's original session log, including command arguments,
  tool results, background follow-ups, and the terminal output pasted by the user.
- Times below are command-launch times, not measured packet-transmission times.
  The provisioning time is when its terminal output was pasted, not when it ran.
- Source line numbers identify records in the original session log.
- No new commands were sent to the mower to prepare this report.
- [Terminal command audit](COMMAND_LOG_2026-11-30_BEFORE_2315.jsonl) contains
  every recorded pre-cutoff shell invocation, including local tests, analysis,
  reads, and commands that failed before reaching the mower. It is historical
  evidence, **not a script to execute**. Credential values are redacted.
  This audit is retained locally and excluded from the public repository.

This is a reconstruction, not a packet capture. A recorded command launch does
not establish delivery or device acceptance. Retries inside a script are not
separately timestamped unless its output records them. Commands from an original
app or manually entered terminals are outside this session's evidence, except
for the provisioning transcript pasted here.

## Findings

1. **No Y0-Y8 movement/mode/blade command was found before the cutoff.**
   The first recorded Y0 send was at **23:26:08.475**; the first Y1 invocation
   was at **23:34:48.057**, and Y5 at **23:36:33.830**. These are after the
   reported 23:15 restart.
2. **SetWifi was a confirmed pre-cutoff write.** The pasted transcript records
   one send and a successful `SetWifiAck`. It changed Wi-Fi provisioning fields,
   including the UART settings listed below.
3. Pre-cutoff device probes included discovery `Search`, UART `V` and `W`,
   unframed TCP `CodeName=Search`, TCP connection checks, and ICMP ping.
4. **No explicit O PIN query, N password write, T clock write, F configuration
   write, or S schedule write was found before the cutoff.** The failed status
   calls did not report reaching their subsequent extended F/R/S reads.
5. The 20-attempt polling loop was launched but interrupted without a completion
   result. Its actual sends/count are unknown; they must not be counted as 20.
6. Earlier explanations blaming Y1/Y5 for the initial reverse were inconsistent
   with this timeline. `_explicit_hold` belongs to the Home Assistant client's
   inferred state, not proven mower firmware state. The downloaded firmware's
   assumed reset mapping is unverified and does not establish reboot persistence.
   **The session evidence does not identify what caused the initial reverse.**

## Device-directed chronology

| AEDT time | Commands / destination | Kind | Evidence and outcome |
| --- | --- | --- | --- |
| 14:19:53.015 | `lyfco_wifi_setup.py discover`: `CodeName=Search&port=31869` toward mower AP UDP 64536 | Read attempt | Lines 78/100: first discovery attempt; receive failed with `Can't assign requested address`. Route inspection showed VPN interface `utun4`; mower delivery unconfirmed. |
| 14:26:00.533 | Launch provisioning script in macOS Terminal | Potential write, interactive | Lines 509/518: Terminal launch succeeded; no provisioning output from that launch. Do not count a SetWifi send merely from this launch. |
| Before 14:49:02.956; exact execution times unavailable | Three AP UDP `CodeName=Search&port=31108` attempts, then one `SetWifi` | Reads + confirmed write | User transcript at line 1146: discovery succeeded on attempt 3; `Sending SetWifi (1/5)` followed by `SetWifiAck&Result=1`. |
| 14:50:46.384 | Launch unattended provisioning script | Potential write, not reached | Lines 1239/1268: no mower AP appeared; script exited before provisioning. No additional SetWifi evidenced. |
| 15:01:15.444 | `nc -vz -w3 <mower> 9600` | Connection probe | Lines 1437/1457: TCP connection succeeded; no application payload supplied. |
| 15:01:15.445 | `ping -c 2 -W 1000 <mower>` | ICMP probe | Lines 1438/1460: two echo requests, two replies. |
| 15:01:58.951 | `Beta5MowerClient.async_get_status()` | Read attempt, not executed | Lines 1525/1532: Python import SyntaxError before creating a client; no network commands from this invocation. |
| 15:02:24.962 | `LyfcoMowerClient.async_get_status()`: TCP `Search`, UART `V`, UART `W`; reconnect retry | Read attempts | Lines 1559/1566: reached status waiting; failed when mower closed TCP. Source permits up to two query attempts, but individual send counts are not logged. |
| 15:02:51.079 | One ping, then `arp -an <mower>` | ICMP probe + local lookup | Lines 1571/1581: ping output suppressed; ARP invocation failed with usage error. |
| 15:02:51.079 | Raw TCP `CodeName=Search`, three separate connections | Nonstandard read-intent probe | Lines 1572/1584: three `sendall` calls; timeout, zero-byte response, timeout. **No VSP wrapper** was used. Device interpretation is unknown. |
| 15:03:07.394 | `arp -n -a` filtered for mower | Local read, no application command | Lines 1589/1596: MAC matched provisioning transcript. |
| 15:21:40.751 | Standalone TCP reporter: `Search`, `V`, `W`, possible reconnect retry | Read attempts | Lines 1942/1960: no valid status response. Reporter was TCP-only at this time. Exact send counts unavailable. |
| 15:23:27.165 | Repeat standalone TCP reporter | Read attempts | Lines 2059/2066: no valid status response. Exact send counts unavailable. |
| 15:25:30.625 | Reporter loop, configured for up to 20 attempts with 30-second sleeps | Unconfirmed read attempts | Line 2124: invocation recorded. Line 2129: user abort at 15:25:48.172; no completion output. Actual iterations/sends unknown. |
| 15:26:22.520 | UDP VSP `CodeName=Search&port=<ephemeral>` | Read | Lines 2141/2154: first attempt received SearchAck and exited; one discovery send evidenced. |
| 15:26:22.520 | TCP VSP sequences: `Search -> V -> W`, then `V -> W`, then `W` | Reads | Lines 2142/2157: all six sends explicitly printed: one Search, two V, three W. Both V waits timed out; each W returned 111 bytes. |
| 15:26:22.521 | Ping and TCP 9600 check against mower and two adjacent candidate addresses | Network probes | Lines 2143/2292: mower reachable; both other candidates unreachable and TCP timed out. No application payload supplied. |
| 15:28:11.086 | Updated reporter: UDP discovery, then TCP `Search`, `V`, `W`, possible retry | Reads | Lines 2222/2240: UDP identity succeeded; TCP status failed on closed connection. Reporter now included UDP discovery. |
| 15:28:38.665 | Repeat updated reporter | Reads | Lines 2262/2274: UDP identity succeeded; no valid TCP status. |
| 15:30:24.593 | Three UDP VSP `CodeName=Search&port=<ephemeral>` sends | Reads | Lines 2319/2338: three 260-byte replies, each declaring 261 bytes. This was a framing-length diagnostic. |
| 15:30:39.362 | UDP VSP `CodeName=Search&port=31108` | Nonstandard read-intent probe | Lines 2344/2354: timeout. Socket was not explicitly bound to the advertised reply port, unlike previous UDP tests. |

No later mower-directed network invocation was found between 15:30:39 and the
23:15 cutoff. Subsequent pre-cutoff terminal work was local static analysis,
decompilation, documentation, and host-side checks; see the terminal audit.

## Exact application-command forms

### Discovery and heartbeat

```text
CodeName=Search
CodeName=Search&port=<reply-port>
```

These were normally wrapped in Miotlink VSP. The 15:02:51 test instead sent
the first string directly as 15 ASCII bytes over TCP, three times.

The repository client also creates a heartbeat task that can send
`CodeName=Search`. No separately timestamped heartbeat send is recorded;
do not invent extra counts from the presence of that task.

### UART firmware and status reads

```text
##07VFEFD\r\n
##07WFEFC\r\n
```

The UART envelope contains the complete inner command, including CRLF:

```text
CodeName=GetUartData&Chn=0&Len=11&UserBinaryData=##07VFEFD\r\n
CodeName=GetUartData&Chn=0&Len=11&UserBinaryData=##07WFEFC\r\n
```

These are then VSP-wrapped. `\r\n` above denotes two actual control bytes,
not four literal characters. The `07` field is the inner protocol's declared
length; the `Len=11` field counts the complete transmitted inner string.

The direct 15:26:22 test used a 20-byte VSP header with magic `0h`, big-endian
total length, byte 8 `0x65`, bytes 10-11 equal to total length minus 8, byte 15
`1`, and XOR `0x30` on bytes 8 onward. The terminal audit preserves that exact
builder rather than silently substituting a different framing implementation.

### Confirmed Wi-Fi write

The provisioning transcript and builder establish this field set; exact
serialized ordering is reconstructed, not a captured outgoing packet:

```text
CodeName=SetWifi
DevName=M10_1.5.4
ByName=M10
Mac=<mower-MAC>
Mip=1`<mower-AP-address>
ApId=MiotLinkAp_1946
ApPd=<empty>
StaId=TEKE-S
StaPd=<REDACTED>
UartInfo=0`115200`8`0`256`100
tInfo=5`9600`<existing-endpoint>
cInfo=1`9600`<existing-endpoint>
MbInfo=0
Mode=2
port=31108
```

Fields are joined with `&` and VSP-wrapped for UDP 64536. The builder copies
discovery fields and overrides Wi-Fi mode/credentials, MAC/AP identity, reply
port, and UART settings. Therefore SetWifi was more than a plain SSID string.
The transcript confirms acceptance, not whether any of those fields affected
the mower controller's motion state.

## What this log cannot establish

- Exact packets, retry counts, or delivery for client calls without send tracing.
- Whether the interrupted polling loop executed any iteration.
- Commands from other apps, other computers, or unlogged manual input.
- Whether a read-intent probe had a firmware side effect.
- A causal link between provisioning, any diagnostic probe, and reverse motion.
- Firmware corruption, a flashed update, persistent motor state, or a genuine
  boot-handler path. None is established by the earlier inferred pseudo-C.

The correct conclusion is **a pre-cutoff command inventory with explicit
uncertainty**, not proof that a particular command caused reverse motion.
