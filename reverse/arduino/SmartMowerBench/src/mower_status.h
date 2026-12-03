#pragma once

// Wire bodies confirmed against custom_components/lyfco_mower/protocol.py
// (parse_status, parse_configuration, parse_area, parse_schedule, and the
// app's clock-set body), which has been validated against a real mower.
// All fields are ASCII decimal digits with fixed widths; no body is a
// binary struct.

#include <stddef.h>
#include <stdint.h>

namespace mower_fw {

// W status, 28 digits: 6 runtime hours, 4 charge hours, 4 centivolts,
// 14 alarm flags (ALARM_KEYS order in const.py).
struct MowerTelemetry {
    static constexpr size_t kAlarmCount = 14;

    uint32_t runtime_hours = 0;
    uint16_t charge_hours = 0;
    uint16_t voltage_centivolts = 0;
    bool alarms[kAlarmCount] = {};
};

void encode_status_body(const MowerTelemetry& telemetry, char out[29]);

// F configuration, 11 digits: address(2) language(2) range(1) then six
// 0/1 sensor flags.
struct MowerConfig {
    uint8_t mower_address = 0;
    uint8_t language_code = 0;
    uint8_t range_level = 0; // 0-4
    bool ultrasonic_sensor = false;
    bool rain_sensor = false;
    bool touch_sensor = false;
    bool pressure_sensor = false;
    bool compass = false;
    bool audible_alarm = false;
};

void encode_config_body(const MowerConfig& config, char out[12]);
bool decode_config_body(const char* body, size_t length, MowerConfig& out);

// R working area, 3 digits: number('1'-'6') located(0/1) enabled(0/1).
struct MowerArea {
    uint8_t number = 0;
    bool located = false;
    bool enabled = false;
};

void encode_area_body(const MowerArea& area, char out[4]);

// S weekly schedule, 24 digits: day(0-6) edge(0/1) hour(2) minute(2)
// then six 3-digit per-area minute counts (0-250, steps of 10).
struct MowerSchedule {
    uint8_t day = 0;
    bool edge_mowing = false;
    uint8_t start_hour = 0;
    uint8_t start_minute = 0;
    uint16_t area_minutes[6] = {};
};

void encode_schedule_body(const MowerSchedule& schedule, char out[25]);
bool decode_schedule_body(const char* body, size_t length, MowerSchedule& out);

// T clock set, 15 digits: YYYYMMDD, ISO-ish weekday(1-7), HHMMSS.
struct MowerClock {
    uint16_t year = 0;
    uint8_t month = 0;
    uint8_t day = 0;
    uint8_t weekday = 0;
    uint8_t hour = 0;
    uint8_t minute = 0;
    uint8_t second = 0;
};

bool decode_clock_body(const char* body, size_t length, MowerClock& out);

} // namespace mower_fw
