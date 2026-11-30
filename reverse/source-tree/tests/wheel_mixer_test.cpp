#include "../include/wheel_mixer.hpp"

#include <cassert>

int main() {
    using mower_reconstructed::clamp_wheel_targets;
    using mower_reconstructed::mix_left_wheel;
    using mower_reconstructed::mix_right_wheel;

    const auto forward = mix_left_wheel(400, 0);
    assert(forward.left == 400);
    assert(forward.right == 400);

    const auto left = mix_left_wheel(400, 200);
    assert(left.left == 600);
    assert(left.right == 200);

    const auto right = mix_right_wheel(400, 200);
    assert(right.left == 200);
    assert(right.right == 600);

    const auto clamp = clamp_wheel_targets({700, -700});
    assert(clamp.left == 650);
    assert(clamp.right == -650);
    return 0;
}
