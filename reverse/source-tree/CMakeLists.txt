cmake_minimum_required(VERSION 3.20)
project(mower_firmware_reverse_analysis LANGUAGES CXX)

# This project deliberately does not link or compile to an MCU target.
add_library(mower_reverse_analysis INTERPRETED)
file(GLOB PSEUDO_SOURCES src/fun_*.cpp)
# The generated files are unresolved pseudo-C and are validation-only.
# They are deliberately not added to a build target.
add_executable(wheel_mixer_inferred_test
    src/wheel_mixer.cpp
    tests/wheel_mixer_test.cpp
)
target_include_directories(wheel_mixer_inferred_test PRIVATE include)

add_executable(state_machine_inferred_test
    src/state_machine_inferred.cpp
    tests/state_machine_inferred_test.cpp
)
target_include_directories(state_machine_inferred_test PRIVATE include)
