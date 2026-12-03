#include "uart_protocol.h"

namespace mower_fw {

namespace {

// Avoids depending on <string.h>, which some bare-metal ARM toolchains do
// not provide without a configured C library.
void copy_bytes(char* destination, const char* source, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        destination[i] = source[i];
    }
}

} // namespace

void frame_crc(const char* data, size_t length, char out_hex4[5]) {
    unsigned sum = 0;
    for (size_t i = 0; i < length; ++i) {
        sum += static_cast<unsigned char>(data[i]);
    }
    const unsigned value = static_cast<unsigned>(-static_cast<int>(sum)) & 0xFFFFu;
    static const char hex[] = "0123456789ABCDEF";
    out_hex4[0] = hex[(value >> 12) & 0xF];
    out_hex4[1] = hex[(value >> 8) & 0xF];
    out_hex4[2] = hex[(value >> 4) & 0xF];
    out_hex4[3] = hex[value & 0xF];
    out_hex4[4] = '\0';
}

size_t build_frame(
    char mark,
    const char* body,
    size_t body_length,
    char* out,
    size_t out_capacity
) {
    const size_t declared = 1 + body_length + 6;
    if (declared > 99 || out_capacity < declared + 4) {
        return 0;
    }

    out[0] = '#';
    out[1] = '#';
    out[2] = static_cast<char>('0' + (declared / 10) % 10);
    out[3] = static_cast<char>('0' + declared % 10);
    out[4] = mark;
    if (body_length > 0) {
        copy_bytes(out + 5, body, body_length);
    }

    char crc[5];
    frame_crc(out, 5 + body_length, crc);
    copy_bytes(out + 5 + body_length, crc, 4);
    out[5 + body_length + 4] = '\r';
    out[5 + body_length + 5] = '\n';
    return declared + 4;
}

void FrameReader::reset_buffer() {
    length_ = 0;
    declared_ = 0;
}

bool FrameReader::push(char byte) {
    if (length_ == 0) {
        if (byte != '#') {
            return false;
        }
        buffer_[length_++] = byte;
        return false;
    }

    if (length_ == 1) {
        if (byte != '#') {
            // Not a valid "##" header; try again treating this byte as a
            // fresh start so a stray byte before a real frame cannot wedge
            // the parser.
            reset_buffer();
            return push(byte);
        }
        buffer_[length_++] = byte;
        return false;
    }

    if (length_ == 2) {
        if (byte == '#') {
            // An extra header byte; the real "##" is already in place, so
            // discard it rather than shifting the window.
            return false;
        }
        if (byte < '0' || byte > '9') {
            reset_buffer();
            return push(byte);
        }
        buffer_[length_++] = byte;
        return false;
    }

    if (length_ == 3) {
        if (byte < '0' || byte > '9') {
            reset_buffer();
            return push(byte);
        }
        buffer_[length_++] = byte;
        declared_ = (buffer_[2] - '0') * 10 + (buffer_[3] - '0');
        if (declared_ < 7 || static_cast<size_t>(declared_) + 4 > kFrameCapacity) {
            reset_buffer();
        }
        return false;
    }

    if (length_ >= kFrameCapacity) {
        reset_buffer();
        return false;
    }
    buffer_[length_++] = byte;

    if (length_ != static_cast<size_t>(declared_) + 4) {
        return false;
    }

    const bool ok = finalize();
    reset_buffer();
    return ok;
}

bool FrameReader::finalize() {
    if (buffer_[length_ - 2] != '\r' || buffer_[length_ - 1] != '\n') {
        return false;
    }

    const size_t crc_start = static_cast<size_t>(declared_) - 2;
    char expected[5];
    frame_crc(buffer_, crc_start, expected);
    for (size_t i = 0; i < 4; ++i) {
        char actual = buffer_[crc_start + i];
        if (actual >= 'a' && actual <= 'f') {
            actual = static_cast<char>(actual - 'a' + 'A');
        }
        if (actual != expected[i]) {
            return false;
        }
    }

    mark_ = buffer_[4];
    body_length_ = crc_start - 5;
    copy_bytes(body_, buffer_ + 5, body_length_);
    body_[body_length_] = '\0';
    return true;
}

} // namespace mower_fw
