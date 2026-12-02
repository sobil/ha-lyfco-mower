CXX := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Werror -pedantic -Iinclude
BUILD_DIR := build

TESTS := \
	$(BUILD_DIR)/wheel_mixer_test \
	$(BUILD_DIR)/state_machine_inferred_test \
	$(BUILD_DIR)/uart_frame_test

.PHONY: all test clean

all: test

test: $(TESTS)
	./$(BUILD_DIR)/wheel_mixer_test
	./$(BUILD_DIR)/state_machine_inferred_test
	./$(BUILD_DIR)/uart_frame_test

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/wheel_mixer_test: $(BUILD_DIR) src/wheel_mixer.cpp tests/wheel_mixer_test.cpp include/wheel_mixer.hpp
	$(CXX) $(CXXFLAGS) src/wheel_mixer.cpp tests/wheel_mixer_test.cpp -o $@

$(BUILD_DIR)/state_machine_inferred_test: $(BUILD_DIR) src/state_machine_inferred.cpp tests/state_machine_inferred_test.cpp include/state_machine_inferred.hpp
	$(CXX) $(CXXFLAGS) src/state_machine_inferred.cpp tests/state_machine_inferred_test.cpp -o $@

$(BUILD_DIR)/uart_frame_test: $(BUILD_DIR) src/uart_frame.cpp tests/uart_frame_test.cpp include/uart_frame.hpp
	$(CXX) $(CXXFLAGS) src/uart_frame.cpp tests/uart_frame_test.cpp -o $@

clean:
	rm -rf $(BUILD_DIR)
