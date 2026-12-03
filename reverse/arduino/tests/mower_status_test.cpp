#include "mower_status.h"

#include <cassert>
#include <cstring>

using namespace mower_fw;

int main() {
    // W status, matching protocol.py's parse_status digit widths exactly.
    {
        MowerTelemetry telemetry;
        telemetry.runtime_hours = 123456;
        telemetry.charge_hours = 789;
        telemetry.voltage_centivolts = 2640; // 26.40 V
        telemetry.alarms[2] = true; // low_battery
        telemetry.alarms[13] = true; // unknown_alarm_14

        char body[29];
        encode_status_body(telemetry, body);
        assert(std::strcmp(body, "1234560789264000100000000001") == 0);
        assert(std::strlen(body) == 28);
    }

    // F configuration round trip.
    {
        MowerConfig config;
        config.mower_address = 7;
        config.language_code = 1;
        config.range_level = 3;
        config.rain_sensor = true;
        config.compass = true;

        char body[12];
        encode_config_body(config, body);
        assert(std::strcmp(body, "07013010010") == 0);
        assert(std::strlen(body) == 11);

        MowerConfig decoded;
        assert(decode_config_body(body, 11, decoded));
        assert(decoded.mower_address == 7);
        assert(decoded.language_code == 1);
        assert(decoded.range_level == 3);
        assert(decoded.ultrasonic_sensor == false);
        assert(decoded.rain_sensor == true);
        assert(decoded.touch_sensor == false);
        assert(decoded.pressure_sensor == false);
        assert(decoded.compass == true);
        assert(decoded.audible_alarm == false);
    }

    // range_level above 4 is rejected, matching parse_configuration.
    {
        MowerConfig decoded;
        assert(!decode_config_body("0001500000", 10, decoded)); // wrong length
        assert(!decode_config_body("00015000000", 11, decoded)); // range_level=5
    }

    // R working area.
    {
        MowerArea area;
        area.number = 4;
        area.located = true;
        area.enabled = false;
        char body[4];
        encode_area_body(area, body);
        assert(std::strcmp(body, "410") == 0);
    }

    // S schedule round trip.
    {
        MowerSchedule schedule;
        schedule.day = 2;
        schedule.edge_mowing = true;
        schedule.start_hour = 6;
        schedule.start_minute = 30;
        schedule.area_minutes[0] = 20;
        schedule.area_minutes[5] = 250;

        char body[25];
        encode_schedule_body(schedule, body);
        assert(std::strcmp(body, "210630020000000000000250") == 0);

        MowerSchedule decoded;
        assert(decode_schedule_body(body, 24, decoded));
        assert(decoded.day == 2);
        assert(decoded.edge_mowing == true);
        assert(decoded.start_hour == 6);
        assert(decoded.start_minute == 30);
        assert(decoded.area_minutes[0] == 20);
        assert(decoded.area_minutes[5] == 250);
    }

    // Schedule values out of range are rejected.
    {
        MowerSchedule decoded;
        assert(!decode_schedule_body("910630020000000000000250", 24, decoded)); // bad day
        assert(!decode_schedule_body("219930020000000000000250", 24, decoded)); // bad hour
    }

    // T clock set.
    {
        MowerClock clock;
        assert(decode_clock_body("202603157143000", 15, clock));
        assert(clock.year == 2026);
        assert(clock.month == 3);
        assert(clock.day == 15);
        assert(clock.weekday == 7);
        assert(clock.hour == 14);
        assert(clock.minute == 30);
        assert(clock.second == 0);
    }
    {
        MowerClock clock;
        assert(!decode_clock_body("202613157143000", 15, clock)); // month 13
    }

    return 0;
}
