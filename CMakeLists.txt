cmake_minimum_required(VERSION 3.16)
project(cansat_gcs LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(cansat_common
    cpp/common/telemetry.cpp
    cpp/common/serial_port.cpp
)
target_include_directories(cansat_common PUBLIC cpp/common)

add_executable(cansat_sim cpp/sim/main.cpp)
target_link_libraries(cansat_sim PRIVATE cansat_common pthread)

add_executable(gcs_bridge cpp/bridge/main.cpp)
target_link_libraries(gcs_bridge PRIVATE cansat_common pthread)

add_executable(telemetry_smoke cpp/common/telemetry_smoke.cpp)
target_link_libraries(telemetry_smoke PRIVATE cansat_common)

enable_testing()
add_test(NAME telemetry_smoke COMMAND telemetry_smoke)

# Note: Crow/nlohmann FetchContent omitted — bridge uses a zero-dependency
# POSIX HTTP+WebSocket server so the project builds with only a C++17 toolchain.
