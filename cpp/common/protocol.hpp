#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace cansat {

constexpr const char* kSimHost = "127.0.0.1";
constexpr uint16_t kSimPort = 9001;
constexpr uint16_t kHttpPort = 8080;
constexpr int kDefaultBaud = 9600;

constexpr const char* kCmdStart = "START";
constexpr const char* kCmdStop = "STOP";
constexpr const char* kCmdSyncTime = "SYNC_TIME";
constexpr const char* kCmdResetPacket = "RESET_PACKET";
constexpr const char* kCmdManualSep = "MANUAL_SEP";
constexpr const char* kCmdEmergencyChute = "EMERGENCY_CHUTE";
constexpr const char* kCmdRedundantAct = "REDUNDANT_ACT";
constexpr const char* kCmdSetMode = "SET_MODE";
constexpr const char* kCmdListPorts = "LIST_PORTS";

constexpr float kDescentRateMin = 8.0f;
constexpr float kDescentRateMax = 10.0f;
constexpr float kSeparationAltitudeM = 400.0f;

enum class DataMode {
    Simulated = 0,
    Live = 1,
};

inline const char* dataModeName(DataMode mode) {
    return mode == DataMode::Live ? "live" : "simulated";
}

}  // namespace cansat
