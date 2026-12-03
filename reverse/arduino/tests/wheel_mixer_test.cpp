#include "wheel_mixer.h"

#include <cassert>

using mower_fw::WheelTargets;
using mower_fw::mix_left_wheel;

int main() {
    // Forward: both wheels follow base speed.
    {
        const WheelTargets targets = mix_left_wheel(400, 0);
        assert(targets.left == 400);
        assert(targets.right == 400);
    }

    // Steering only: wheels split in opposite directions (pivot turn).
    {
        const WheelTargets targets = mix_left_wheel(0, 300);
        assert(targets.left == 300);
        assert(targets.right == -300);
    }

    // Clamp applies independently to each wheel beyond +/-650.
    {
        const WheelTargets targets = mix_left_wheel(600, 200);
        assert(targets.left == 650);
        assert(targets.right == 400);
    }
    {
        const WheelTargets targets = mix_left_wheel(-600, -200);
        assert(targets.left == -650);
        assert(targets.right == -400);
    }

    return 0;
}
