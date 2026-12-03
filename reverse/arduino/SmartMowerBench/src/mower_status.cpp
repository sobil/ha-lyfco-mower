#include "mower_status.h"

namespace mower_fw {

namespace {

void write_digits(char* out, unsigned value, int width) {
    for (int i = width - 1; i >= 0; --i) {
        out[i] = static_cast<char>('0' + (value % 10));
        value /= 10;
    }
}

bool all_digits(const char* body, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        if (body[i] < '0' || body[i] > '9') {
            return false;
        }
    }
    return true;
}

} // namespace

void encode_status_body(const MowerTelemetry& telemetry, char out[29]) {
    write_digits(out, telemetry.runtime_hours, 6);
    write_digits(out + 6, telemetry.charge_hours, 4);
    write_digits(out + 10, telemetry.voltage_centivolts, 4);
    for (size_t i = 0; i < MowerTelemetry::kAlarmCount; ++i) {
        out[14 + i] = telemetry.alarms[i] ? '1' : '0';
    }
    out[28] = '\0';
}

void encode_config_body(const MowerConfig& config, char out[12]) {
    write_digits(out, config.mower_address, 2);
    write_digits(out + 2, config.language_code, 2);
    out[4] = static_cast<char>('0' + (config.range_level % 10));
    out[5] = config.ultrasonic_sensor ? '1' : '0';
    out[6] = config.rain_sensor ? '1' : '0';
    out[7] = config.touch_sensor ? '1' : '0';
    out[8] = config.pressure_sensor ? '1' : '0';
    out[9] = config.compass ? '1' : '0';
    out[10] = config.audible_alarm ? '1' : '0';
    out[11] = '\0';
}

bool decode_config_body(const char* body, size_t length, MowerConfig& out) {
    if (length != 11 || !all_digits(body, 5)) {
        return false;
    }
    for (size_t i = 5; i < 11; ++i) {
        if (body[i] != '0' && body[i] != '1') {
            return false;
        }
    }
    const uint8_t range_level = static_cast<uint8_t>(body[4] - '0');
    if (range_level > 4) {
        return false;
    }

    out.mower_address = static_cast<uint8_t>((body[0] - '0') * 10 + (body[1] - '0'));
    out.language_code = static_cast<uint8_t>((body[2] - '0') * 10 + (body[3] - '0'));
    out.range_level = range_level;
    out.ultrasonic_sensor = body[5] == '1';
    out.rain_sensor = body[6] == '1';
    out.touch_sensor = body[7] == '1';
    out.pressure_sensor = body[8] == '1';
    out.compass = body[9] == '1';
    out.audible_alarm = body[10] == '1';
    return true;
}

void encode_area_body(const MowerArea& area, char out[4]) {
    out[0] = static_cast<char>('0' + (area.number % 10));
    out[1] = area.located ? '1' : '0';
    out[2] = area.enabled ? '1' : '0';
    out[3] = '\0';
}

void encode_schedule_body(const MowerSchedule& schedule, char out[25]) {
    out[0] = static_cast<char>('0' + (schedule.day % 10));
    out[1] = schedule.edge_mowing ? '1' : '0';
    write_digits(out + 2, schedule.start_hour, 2);
    write_digits(out + 4, schedule.start_minute, 2);
    for (size_t i = 0; i < 6; ++i) {
        write_digits(out + 6 + i * 3, schedule.area_minutes[i], 3);
    }
    out[24] = '\0';
}

bool decode_schedule_body(const char* body, size_t length, MowerSchedule& out) {
    if (length != 24 || !all_digits(body, length)) {
        return false;
    }
    const uint8_t day = static_cast<uint8_t>(body[0] - '0');
    const uint8_t hour = static_cast<uint8_t>((body[2] - '0') * 10 + (body[3] - '0'));
    const uint8_t minute = static_cast<uint8_t>((body[4] - '0') * 10 + (body[5] - '0'));
    if (day > 6 || hour > 23 || minute > 59) {
        return false;
    }

    uint16_t area_minutes[6];
    for (size_t i = 0; i < 6; ++i) {
        const size_t index = 6 + i * 3;
        const uint16_t value = static_cast<uint16_t>(
            (body[index] - '0') * 100 + (body[index + 1] - '0') * 10 +
            (body[index + 2] - '0')
        );
        if (value > 250) {
            return false;
        }
        area_minutes[i] = value;
    }

    out.day = day;
    out.edge_mowing = body[1] == '1';
    out.start_hour = hour;
    out.start_minute = minute;
    for (size_t i = 0; i < 6; ++i) {
        out.area_minutes[i] = area_minutes[i];
    }
    return true;
}

bool decode_clock_body(const char* body, size_t length, MowerClock& out) {
    if (length != 15 || !all_digits(body, length)) {
        return false;
    }
    const uint16_t year = static_cast<uint16_t>(
        (body[0] - '0') * 1000 + (body[1] - '0') * 100 +
        (body[2] - '0') * 10 + (body[3] - '0')
    );
    const uint8_t month = static_cast<uint8_t>((body[4] - '0') * 10 + (body[5] - '0'));
    const uint8_t day = static_cast<uint8_t>((body[6] - '0') * 10 + (body[7] - '0'));
    const uint8_t weekday = static_cast<uint8_t>(body[8] - '0');
    const uint8_t hour = static_cast<uint8_t>((body[9] - '0') * 10 + (body[10] - '0'));
    const uint8_t minute = static_cast<uint8_t>((body[11] - '0') * 10 + (body[12] - '0'));
    const uint8_t second = static_cast<uint8_t>((body[13] - '0') * 10 + (body[14] - '0'));
    if (month < 1 || month > 12 || day < 1 || day > 31 ||
        weekday < 1 || weekday > 7 || hour > 23 || minute > 59 || second > 59) {
        return false;
    }

    out.year = year;
    out.month = month;
    out.day = day;
    out.weekday = weekday;
    out.hour = hour;
    out.minute = minute;
    out.second = second;
    return true;
}

} // namespace mower_fw
