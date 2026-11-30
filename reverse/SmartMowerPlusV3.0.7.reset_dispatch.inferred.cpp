/* GENERATED INFERENCE FROM GHIDRA PSEUDO-C
 * This is not original C/C++ source and is not buildable firmware source.
 * Verify every address, type, register, and branch before reuse.
 */

#include <cstdint>

namespace smart_mower_inferred {

struct StateOffsets {
    static constexpr std::uintptr_t state = 0x08006244;
};

enum class DispatchValue : std::uint32_t {
    one = 1,
    seven = 7,
    eleven = 11,
    thirteen = 13,
    fourteen = 14,
    zero_x110 = 0x110,
};

void FUN_080118a8();
void FUN_080017c0();
void FUN_0800bff8(std::uint32_t value);
void FUN_0800f528(std::uint32_t value);

extern std::uint8_t DAT_08006240;
extern std::uint16_t DAT_08006244[];
extern std::uint8_t DAT_08006248;
extern std::uint8_t DAT_0800624c;
extern std::uint32_t DAT_08006250;
extern std::uint32_t DAT_08006254;
extern std::uint32_t DAT_08006258;
extern std::uint8_t DAT_0800625c;
extern std::uint32_t DAT_08006260;

void reset_dispatch_handler(std::uint32_t dispatch_value) {
    if (dispatch_value == 0xd ||
        dispatch_value == 1 ||
        dispatch_value == 7 ||
        dispatch_value == 11 ||
        dispatch_value == 14) {
        // Ghidra's original pseudo-C fell through into this state check.
    } else if (dispatch_value == 0x110) {
        if (DAT_0800625c != 0) {
            --DAT_0800625c;
        }
        if (DAT_0800625c == 1) {
            DAT_0800624c = 0;
            FUN_080017c0();
            DAT_08006254 = *reinterpret_cast<std::uint32_t *>(DAT_08006260);
        }
        return;
    } else {
        return;
    }

    const bool state_two =
        DAT_08006240 == 2 &&
        DAT_08006244[6] < 0x100 &&
        (DAT_08006244[6] != 0 ||
         DAT_08006244[7] != 0 ||
         DAT_08006244[8] != 0 ||
         DAT_08006244[9] != 0 ||
         DAT_08006244[10] != 0 ||
         DAT_08006244[11] != 0);

    DAT_08006248 = 0;
    FUN_080118a8();
    DAT_08006244[2] = 0;
    DAT_0800624c = 0;
    FUN_080017c0();

    if (state_two) {
        DAT_08006254 = DAT_08006250;
        FUN_0800bff8(1);
    } else {
        DAT_08006254 = DAT_08006258;
        FUN_0800f528(0);
        FUN_0800bff8(1);
    }
}

} // namespace smart_mower_inferred
