#include "command_dispatch.h"

#include "mower_status.h"
#include "uart_protocol.h"

namespace mower_fw {

void CommandDispatcher::reply(char mark, const char* body, size_t body_length, EmitFrame emit) {
    char frame[kFrameCapacity];
    const size_t length = build_frame(mark, body, body_length, frame, sizeof(frame));
    if (length > 0) {
        emit(frame, length);
    }
}

void CommandDispatcher::dispatch(char mark, const char* body, size_t body_length, EmitFrame emit) {
    switch (mark) {
        case 'V': // firmware/device version read
            if (body_length == 0) {
                // "307" is the candidate V3.0.7 image's decoded version reply
                // (reverse/source-tree/src/fun_0800a630.cpp), not a confirmed
                // response from any specific installed mower.
                reply('V', "307", 3, emit);
            }
            return;

        case 'W': // status/alarm read
            if (body_length == 0) {
                char status_body[29];
                encode_status_body(state_.telemetry, status_body);
                reply('W', status_body, 28, emit);
            }
            return;

        case 'F': // configuration read/write
            if (body_length == 0) {
                char config_body[12];
                encode_config_body(state_.config, config_body);
                reply('F', config_body, 11, emit);
            } else {
                decode_config_body(body, body_length, state_.config);
            }
            return;

        case 'R': // working-area read (always all six, no write path confirmed)
            if (body_length == 0) {
                for (int i = 0; i < 6; ++i) {
                    char area_body[4];
                    encode_area_body(state_.areas[i], area_body);
                    reply('R', area_body, 3, emit);
                }
            }
            return;

        case 'S': // weekly schedule read/write
            if (body_length == 1 && body[0] >= '0' && body[0] <= '6') {
                const int day = body[0] - '0';
                char schedule_body[25];
                encode_schedule_body(state_.schedules[day], schedule_body);
                reply('S', schedule_body, 24, emit);
            } else if (body_length == 24) {
                MowerSchedule schedule;
                if (decode_schedule_body(body, body_length, schedule)) {
                    state_.schedules[schedule.day] = schedule;
                }
            }
            return;

        case 'T': // clock set (write only; no read path in the app)
            if (body_length == 15) {
                decode_clock_body(body, body_length, state_.clock);
            }
            return;

        case 'Y': // remote action (write only, no reply)
            if (body_length == 1) {
                apply_remote_action(state_, body[0]);
            }
            return;

        default:
            return;
    }
}

} // namespace mower_fw
