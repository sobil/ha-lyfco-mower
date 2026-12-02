cmake_minimum_required(VERSION 3.20)
project(mower_firmware_reverse_analysis LANGUAGES CXX)

# This project deliberately does not link or compile to an MCU target.
enable_testing()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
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

add_executable(uart_frame_test
    src/uart_frame.cpp
    tests/uart_frame_test.cpp
)
target_include_directories(uart_frame_test PRIVATE include)

add_test(NAME wheel_mixer COMMAND wheel_mixer_inferred_test)
add_test(NAME state_machine COMMAND state_machine_inferred_test)
add_test(NAME uart_frame COMMAND uart_frame_test)
