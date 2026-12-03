#include "command_dispatch.h"

#include <cassert>
#include <string>
#include <vector>

#include "mower_status.h"
#include "uart_protocol.h"

using namespace mower_fw;

namespace {

std::vector<std::string>* g_replies = nullptr;

void collect_reply(const char* frame, size_t length) {
    g_replies->emplace_back(frame, length);
}

std::string make_frame(char mark, const std::string& body) {
    char buffer[kFrameCapacity];
    const size_t length = build_frame(mark, body.c_str(), body.size(), buffer, sizeof(buffer));
    assert(length > 0);
    return std::string(buffer, length);
}

// Feeds one framed command through FrameReader, then through the
// dispatcher, returning every reply frame it emitted.
std::vector<std::string> run_command(MowerState& state, const std::string& frame_text) {
    std::vector<std::string> replies;
    g_replies = &replies;

    FrameReader reader;
    CommandDispatcher dispatcher(state);
    for (char character : frame_text) {
        if (reader.push(character)) {
            dispatcher.dispatch(reader.mark(), reader.body(), reader.body_length(), collect_reply);
        }
    }

    g_replies = nullptr;
    return replies;
}

std::string body_of(const std::string& frame) {
    // frame = "##LL<mark><body><crc4>\r\n"
    const int declared = (frame[2] - '0') * 10 + (frame[3] - '0');
    return frame.substr(5, static_cast<size_t>(declared) - 7);
}

} // namespace

int main() {
    // V read replies once with the candidate image's version string.
    {
        MowerState state;
        const auto replies = run_command(state, make_frame('V', ""));
        assert(replies.size() == 1);
        assert(body_of(replies[0]) == "307");
    }

    // W read replies once with the encoded telemetry body.
    {
        MowerState state;
        state.telemetry.runtime_hours = 5;
        state.telemetry.charge_hours = 1;
        state.telemetry.voltage_centivolts = 2500;
        const auto replies = run_command(state, make_frame('W', ""));
        assert(replies.size() == 1);
        assert(body_of(replies[0]) == "0000050001250000000000000000");
    }

    // F write is silent; a later read reflects it.
    {
        MowerState state;
        MowerConfig config;
        config.mower_address = 9;
        config.rain_sensor = true;
        char config_body[12];
        encode_config_body(config, config_body);

        const auto write_replies = run_command(state, make_frame('F', config_body));
        assert(write_replies.empty());
        assert(state.config.mower_address == 9);
        assert(state.config.rain_sensor);

        const auto read_replies = run_command(state, make_frame('F', ""));
        assert(read_replies.size() == 1);
        assert(body_of(read_replies[0]) == std::string(config_body));
    }

    // R read always replies with all six configured areas, in order.
    {
        MowerState state;
        const auto replies = run_command(state, make_frame('R', ""));
        assert(replies.size() == 6);
        for (size_t i = 0; i < 6; ++i) {
            assert(body_of(replies[i])[0] == static_cast<char>('1' + i));
        }
    }

    // S write is silent; S<day> read reflects it for that day only.
    {
        MowerState state;
        const auto write_replies = run_command(
            state, make_frame('S', "210630020000000000000250")
        );
        assert(write_replies.empty());
        assert(state.schedules[2].start_hour == 6);

        const auto day2 = run_command(state, make_frame('S', "2"));
        assert(day2.size() == 1);
        assert(body_of(day2[0]) == "210630020000000000000250");

        const auto day3 = run_command(state, make_frame('S', "3"));
        assert(day3.size() == 1);
        assert(body_of(day3[0]) == "300000000000000000000000");
    }

    // Y commands apply to state and never reply.
    {
        MowerState state;
        const auto replies = run_command(state, make_frame('Y', "5"));
        assert(replies.empty());
        assert(state.activity == Activity::Automatic);
    }

    // T clock set is silent and applies the parsed fields.
    {
        MowerState state;
        const auto replies = run_command(state, make_frame('T', "202603157143000"));
        assert(replies.empty());
        assert(state.clock.hour == 14);
    }

    // Unknown marks, including undocumented O/N password bodies, are ignored.
    {
        MowerState state;
        const auto replies = run_command(state, make_frame('O', ""));
        assert(replies.empty());
    }

    return 0;
}
