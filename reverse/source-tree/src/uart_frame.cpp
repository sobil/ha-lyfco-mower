#include "uart_frame.hpp"

#include <cstdint>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace mower_reconstructed {

namespace {

bool decimal_byte(std::string_view value) {
    return value.size() == 2 &&
           value[0] >= '0' && value[0] <= '9' &&
           value[1] >= '0' && value[1] <= '9';
}

InnerMark classify_mark(char mark) {
    switch (mark) {
        case 'O':
            return InnerMark::Pin;
        case 'N':
            return InnerMark::NewPin;
        case 'W':
            return InnerMark::Status;
        case 'S':
            return InnerMark::Schedule;
        case 'R':
            return InnerMark::Area;
        case 'T':
            return InnerMark::Clock;
        case 'F':
            return InnerMark::Configuration;
        case 'Y':
            return InnerMark::Remote;
        case 'V':
            return InnerMark::Version;
        default:
            return InnerMark::Unknown;
    }
}

} // namespace

std::string inner_frame_crc(std::string_view prefix) {
    std::uint32_t sum = 0;
    for (char character : prefix) {
        sum += static_cast<unsigned char>(character);
    }

    std::ostringstream stream;
    stream << std::uppercase << std::hex << std::setw(4) << std::setfill('0')
           << ((-static_cast<std::int32_t>(sum)) & 0xffff);
    return stream.str();
}

bool verify_inner_frame(std::string_view frame) {
    if (frame.size() < 11 || frame.substr(0, 2) != "##") {
        return false;
    }
    if (!decimal_byte(frame.substr(2, 2))) {
        return false;
    }

    const int declared = (frame[2] - '0') * 10 + (frame[3] - '0');
    if (declared < 6) {
        return false;
    }
    if (frame.size() != static_cast<std::size_t>(declared + 4)) {
        return false;
    }

    const std::size_t crc_start = static_cast<std::size_t>(declared - 2);
    if (frame.size() < crc_start + 6) {
        return false;
    }
    if (frame.substr(frame.size() - 2) != "\r\n") {
        return false;
    }

    const std::string_view crc = frame.substr(crc_start, 4);
    const std::string expected = inner_frame_crc(frame.substr(0, crc_start));
    for (std::size_t index = 0; index < 4; ++index) {
        const char actual = crc[index];
        const char upper_actual =
            actual >= 'a' && actual <= 'z'
                ? static_cast<char>(actual - 'a' + 'A')
                : actual;
        if (upper_actual != expected[index]) {
            return false;
        }
    }
    return true;
}

std::optional<InnerFrame> parse_inner_frame(std::string_view frame) {
    if (!verify_inner_frame(frame)) {
        return std::nullopt;
    }

    const int declared = (frame[2] - '0') * 10 + (frame[3] - '0');
    const std::size_t body_end = static_cast<std::size_t>(declared - 2);
    if (body_end < 5) {
        return std::nullopt;
    }

    return InnerFrame{
        classify_mark(frame[4]),
        std::string(frame.substr(5, body_end - 5)),
    };
}

std::string build_inner_frame(char mark, std::string_view body) {
    if (classify_mark(mark) == InnerMark::Unknown) {
        throw std::invalid_argument("unsupported inner UART mark");
    }
    if (body.size() > 92) {
        throw std::invalid_argument("inner UART body is too long");
    }

    const int declared = 1 + static_cast<int>(body.size()) + 6;
    if (declared > 99) {
        throw std::invalid_argument("inner UART frame is too long");
    }

    std::ostringstream prefix;
    prefix << "##" << std::setw(2) << std::setfill('0') << declared
           << mark << body;
    return prefix.str() + inner_frame_crc(prefix.str()) + "\r\n";
}

std::optional<std::string> host_version_reply(std::string_view request) {
    const auto frame = parse_inner_frame(request);
    if (!frame || frame->mark != InnerMark::Version || !frame->body.empty()) {
        return std::nullopt;
    }

    return build_inner_frame('V', "307");
}

} // namespace mower_reconstructed
