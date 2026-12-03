#pragma once

// Inner UART framing: "##LL<mark><body><crc4>\r\n".
// LL = len(mark) + len(body) + 6, decimal, zero-padded to 2 digits.
// crc4 = 16-bit two's complement of the ASCII-byte sum of everything
// before it, as 4 uppercase hex digits. Confirmed against the app's
// CommandBuilder/verify_command in custom_components/lyfco_mower/protocol.py.

#include <stddef.h>

namespace mower_fw {

constexpr size_t kFrameCapacity = 48;

// Writes 4 uppercase hex digits plus a NUL into out_hex4.
void frame_crc(const char* data, size_t length, char out_hex4[5]);

// Builds one reply frame into out. Returns the frame length, or 0 if
// body_length makes the frame too long or out_capacity is too small.
size_t build_frame(
    char mark,
    const char* body,
    size_t body_length,
    char* out,
    size_t out_capacity
);

// Accumulates incoming bytes and extracts one complete, checksum-valid
// frame at a time. Resynchronizes on a leading '#' after any mismatch.
class FrameReader {
public:
    // Returns true once mark()/body()/body_length() describe a complete,
    // verified frame.
    bool push(char byte);

    char mark() const { return mark_; }
    const char* body() const { return body_; }
    size_t body_length() const { return body_length_; }

private:
    void reset_buffer();
    bool finalize();

    char buffer_[kFrameCapacity];
    size_t length_ = 0;
    int declared_ = 0;

    char mark_ = '\0';
    char body_[kFrameCapacity];
    size_t body_length_ = 0;
};

} // namespace mower_fw
