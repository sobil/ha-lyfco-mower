#!/bin/bash
set -u

script_dir="$(cd "$(dirname "$0")" && pwd)"
home_ssid="${TEKE_S_SSID:-TEKE-S}"

wifi_device="${WIFI_DEVICE:-}"
if [[ -z "$wifi_device" ]]; then
    wifi_device="$(
        networksetup -listallhardwareports |
        awk '
            /^Hardware Port: Wi-Fi$/ {want=1; next}
            want && /^Device:/ {print $2; exit}
        '
    )"
fi
if [[ -z "$wifi_device" ]]; then
    wifi_device="en0"
fi

scan_mower_networks() {
    swift - "$wifi_device" <<'SWIFT'
import CoreWLAN
import Foundation

guard let wifi = CWWiFiClient.shared().interface(withName: CommandLine.arguments[1]) else {
    fputs("Wi-Fi interface unavailable.\n", stderr)
    exit(1)
}
do {
    let networks = try wifi.scanForNetworks(withName: nil).sorted { $0.rssiValue > $1.rssiValue }
    var seen = Set<String>()
    for network in networks {
        guard let ssid = network.ssid,
              ssid.hasPrefix("MLinkAp_") || ssid.hasPrefix("MiotLinkAp_"),
              ssid.rangeOfCharacter(from: .controlCharacters) == nil,
              seen.insert(ssid).inserted else { continue }
        print("\(ssid)\t\(network.bssid ?? "-")")
    }
} catch {
    fputs("Wi-Fi scan failed: \(error.localizedDescription)\n", stderr)
    exit(1)
}
SWIFT
}

restore_wifi() {
    echo "Reconnecting to $home_ssid..."
    home_password="$(
        python3 - "$home_ssid" <<'PY'
import subprocess
import sys

ssid = sys.argv[1]
commands = [
    ["security", "find-generic-password", "-w", "-a", ssid, "/Library/Keychains/System.keychain"],
    ["security", "find-generic-password", "-w", "-D", "AirPort network password", "-a", ssid],
    ["security", "find-generic-password", "-w", "-a", ssid],
]
for command in commands:
    try:
        result = subprocess.run(command, capture_output=True, text=True, timeout=5)
    except (subprocess.TimeoutExpired, OSError):
        continue
    if result.returncode == 0:
        password = result.stdout.rstrip("\r\n")
        if password:
            print(password)
            break
PY
    )"
    for attempt in {1..12}; do
        if [[ -n "$home_password" ]]; then
            networksetup -setairportnetwork "$wifi_device" "$home_ssid" "$home_password" >/dev/null 2>&1 || true
        else
            networksetup -setairportnetwork "$wifi_device" "$home_ssid" >/dev/null 2>&1 || true
        fi
        sleep 5
        current="$(networksetup -getairportnetwork "$wifi_device" 2>/dev/null || true)"
        if [[ "$current" == *"$home_ssid"* ]]; then
            echo "Reconnected to $home_ssid."
            return 0
        fi
        if (( attempt == 4 || attempt == 8)); then
            networksetup -setairportpower "$wifi_device" off >/dev/null 2>&1 || true
            sleep 2
            networksetup -setairportpower "$wifi_device" on >/dev/null 2>&1 || true
        fi
    done
    echo "Could not reconnect to $home_ssid." >&2
    return 1
}
trap restore_wifi EXIT

echo "Scanning for MiotLinkAp_* or MLinkAp_*..."
mower_ssid=""
mower_bssid=""
for _ in {1..60}; do
    scan_output="$(scan_mower_networks 2>/dev/null || true)"
    if [[ -n "$scan_output" ]]; then
        mower_ssid="$(printf '%s\n' "$scan_output" | head -n 1 | cut -f 1)"
        mower_bssid="$(printf '%s\n' "$scan_output" | head -n 1 | cut -f 2)"
        break
    fi
    sleep 2
done

case "$mower_ssid" in
    MLinkAp_*|MiotLinkAp_*) ;;
    *)
        echo "No mower Wi-Fi appeared within two minutes." >&2
        exit 1
        ;;
esac
echo "Found mower Wi-Fi: $mower_ssid"

networksetup -setairportnetwork "$wifi_device" "$mower_ssid" >/dev/null 2>&1

connected=false
for _ in {1..30}; do
    address="$(ipconfig getifaddr "$wifi_device" 2>/dev/null || true)"
    route_interface="$(route -n get 192.168.4.1 2>/dev/null | awk '/interface:/ {print $2; exit}')"
    if [[ "$address" == 192.168.4.* && "$route_interface" == "$wifi_device" ]]; then
        connected=true
        break
    fi
    sleep 1
done
if [[ "$connected" != true ]]; then
    echo "Could not route to the mower at 192.168.4.1." >&2
    exit 1
fi

args=(configure --ssid "$home_ssid" --ap-ssid "$mower_ssid" --password-from-keychain --yes)
if [[ "$mower_bssid" != "-" && -n "$mower_bssid" ]]; then
    args+=(--ap-bssid "$mower_bssid")
fi

if ! python3 "$script_dir/lyfco_wifi_setup.py" "${args[@]}"; then
    echo "Provisioning failed." >&2
    exit 1
fi

echo "Waiting 30 seconds for the mower to join $home_ssid..."
sleep 30
