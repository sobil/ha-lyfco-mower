#include "../include/uart_frame.hpp"

#include <cassert>
#include <string>

int main() {
    using mower_reconstructed::InnerMark;
    using mower_reconstructed::build_inner_frame;
    using mower_reconstructed::host_version_reply;
    using mower_reconstructed::parse_inner_frame;
    using mower_reconstructed::verify_inner_frame;

    const std::string version = build_inner_frame('V');
    assert(version == "##07VFEFD\r\n");
    assert(verify_inner_frame(version));

    const std::string forward = build_inner_frame('Y', "1");
    assert(forward == "##08Y1FEC8\r\n");
    assert(verify_inner_frame(forward));

    const auto parsed = parse_inner_frame(forward);
    assert(parsed.has_value());
    assert(parsed->mark == InnerMark::Remote);
    assert(parsed->body == "1");

    assert(build_inner_frame('Y', "0") == "##08Y0FEC9\r\n");
    assert(build_inner_frame('Y', "2") == "##08Y2FEC7\r\n");
    assert(build_inner_frame('Y', "3") == "##08Y3FEC6\r\n");
    assert(build_inner_frame('Y', "4") == "##08Y4FEC5\r\n");
    assert(build_inner_frame('Y', "5") == "##08Y5FEC4\r\n");
    assert(build_inner_frame('Y', "6") == "##08Y6FEC3\r\n");
    assert(build_inner_frame('Y', "7") == "##08Y7FEC2\r\n");
    assert(build_inner_frame('Y', "8") == "##08Y8FEC1\r\n");

    assert(!verify_inner_frame("##08Y1FEC7\r\n"));
    assert(!verify_inner_frame("##08Y1FEC8"));
    assert(!verify_inner_frame("##08Y1FEC8\r\nextra"));
    assert(!parse_inner_frame("##08Y1FEC7\r\n").has_value());

    const auto reply = host_version_reply("##07VFEFD\r\n");
    assert(reply && *reply == "##10V307FE69\r\n");
    assert(!host_version_reply("##07VFEFC\r\n"));
    assert(!host_version_reply("##07WFEFC\r\n"));
    assert(!host_version_reply(*reply));
    return 0;
}
