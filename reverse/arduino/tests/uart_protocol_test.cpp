#include "uart_protocol.h"

#include <cassert>
#include <cstring>
#include <string>

using mower_fw::FrameReader;
using mower_fw::build_frame;
using mower_fw::kFrameCapacity;

namespace {

bool feed_all(FrameReader& reader, const char* text) {
    bool complete = false;
    for (; *text; ++text) {
        complete = reader.push(*text) || complete;
    }
    return complete;
}

} // namespace

int main() {
    // Known vectors from reverse/egrobot-6.1.1-command-map.md.
    {
        FrameReader reader;
        assert(feed_all(reader, "##08Y1FEC8\r\n"));
        assert(reader.mark() == 'Y');
        assert(reader.body_length() == 1);
        assert(reader.body()[0] == '1');
    }
    {
        FrameReader reader;
        assert(feed_all(reader, "##07VFEFD\r\n"));
        assert(reader.mark() == 'V');
        assert(reader.body_length() == 0);
    }

    // Lowercase checksum digits are accepted, as the host reconstruction does.
    {
        FrameReader reader;
        assert(feed_all(reader, "##08Y1fec8\r\n"));
        assert(reader.mark() == 'Y');
    }

    // Bad checksum is rejected.
    {
        FrameReader reader;
        assert(!feed_all(reader, "##08Y1FFFF\r\n"));
    }

    // Noise before a real frame does not wedge the parser.
    {
        FrameReader reader;
        assert(feed_all(reader, "garbage###08Y1FEC8\r\n"));
        assert(reader.mark() == 'Y');
    }

    // One reader recovers and parses the next frame after a bad one.
    {
        FrameReader reader;
        assert(!feed_all(reader, "##08Y1FFFF\r\n"));
        assert(feed_all(reader, "##08Y2FEC7\r\n"));
        assert(reader.mark() == 'Y');
        assert(reader.body()[0] == '2');
    }

    // build_frame + FrameReader round trip for a body long enough to need
    // the two-digit length field's tens place (S write body is 24 chars).
    {
        char frame[kFrameCapacity];
        const std::string body(24, '3');
        const size_t length = build_frame('S', body.c_str(), body.size(), frame, sizeof(frame));
        assert(length == body.size() + 11);

        FrameReader reader;
        bool complete = false;
        for (size_t i = 0; i < length; ++i) {
            complete = reader.push(frame[i]) || complete;
        }
        assert(complete);
        assert(reader.mark() == 'S');
        assert(reader.body_length() == body.size());
        assert(std::memcmp(reader.body(), body.c_str(), body.size()) == 0);
    }

    // A too-long body is rejected by the builder, not silently truncated.
    {
        char frame[kFrameCapacity];
        const std::string body(94, 'x');
        assert(build_frame('F', body.c_str(), body.size(), frame, sizeof(frame)) == 0);
    }

    return 0;
}
