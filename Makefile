CXX ?= clang++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -pthread
INCLUDES = -Icpp/common
LDFLAGS = -pthread

BUILD_DIR = build
COMMON_SRCS = cpp/common/telemetry.cpp cpp/common/serial_port.cpp
COMMON_OBJS = $(BUILD_DIR)/telemetry.o $(BUILD_DIR)/serial_port.o

.PHONY: all clean test dirs

all: dirs $(BUILD_DIR)/cansat_sim $(BUILD_DIR)/gcs_bridge $(BUILD_DIR)/telemetry_smoke

dirs:
	@mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/telemetry.o: cpp/common/telemetry.cpp cpp/common/telemetry.hpp cpp/common/protocol.hpp
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c cpp/common/telemetry.cpp -o $@

$(BUILD_DIR)/serial_port.o: cpp/common/serial_port.cpp cpp/common/serial_port.hpp
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c cpp/common/serial_port.cpp -o $@

$(BUILD_DIR)/cansat_sim: cpp/sim/main.cpp $(BUILD_DIR)/telemetry.o cpp/common/telemetry.hpp cpp/common/protocol.hpp
	$(CXX) $(CXXFLAGS) $(INCLUDES) cpp/sim/main.cpp $(BUILD_DIR)/telemetry.o -o $@ $(LDFLAGS)

$(BUILD_DIR)/gcs_bridge: cpp/bridge/main.cpp $(COMMON_OBJS) cpp/common/telemetry.hpp cpp/common/protocol.hpp cpp/common/serial_port.hpp
	$(CXX) $(CXXFLAGS) $(INCLUDES) cpp/bridge/main.cpp $(COMMON_OBJS) -o $@ $(LDFLAGS)

$(BUILD_DIR)/telemetry_smoke: cpp/common/telemetry_smoke.cpp $(BUILD_DIR)/telemetry.o
	$(CXX) $(CXXFLAGS) $(INCLUDES) cpp/common/telemetry_smoke.cpp $(BUILD_DIR)/telemetry.o -o $@ $(LDFLAGS)

test: $(BUILD_DIR)/telemetry_smoke
	./$(BUILD_DIR)/telemetry_smoke

clean:
	rm -rf $(BUILD_DIR)
