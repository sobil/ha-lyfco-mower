#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace mower_reconstructed {

enum class InnerMark {
    Unknown,
    Pin,
    NewPin,
    Status,
    Schedule,
    Area,
    Clock,
    Configuration,
    Remote,
    Version,
};

struct InnerFrame {
    InnerMark mark;
    std::string body;
};

bool verify_inner_frame(std::string_view frame);

std::optional<InnerFrame> parse_inner_frame(std::string_view frame);

std::string inner_frame_crc(std::string_view prefix);

std::string build_inner_frame(char mark, std::string_view body = "");

std::optional<std::string> host_version_reply(std::string_view request);

} // namespace mower_reconstructed
