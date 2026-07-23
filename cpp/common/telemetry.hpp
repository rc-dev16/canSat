#pragma once

#include <string>
#include <vector>

namespace cansat {

struct CanSatTelemetry {
    int packetCount = 0;
    float altitude = 0.0f;
    float pressure = 0.0f;
    float temperature = 0.0f;
    float descentRate = 0.0f;
    float batteryVoltage = 0.0f;
    bool gpsAvailable = false;
    float latitude = 0.0f;
    float longitude = 0.0f;
    bool payloadSeparated = false;
    bool parachuteDeployed = false;
    float roll = 0.0f;
    float pitch = 0.0f;
    float yaw = 0.0f;
    std::string errorCode = "0000";
    bool valid = false;
};

std::vector<std::string> splitString(const std::string& str, char delimiter);

CanSatTelemetry parseTelemetryPacket(const std::string& rawPacket);

std::string computeErrorCode(const CanSatTelemetry& telemetry, bool separationExpected);

bool validateMissionHealth(const CanSatTelemetry& telemetry);

std::string toCsv(const CanSatTelemetry& telemetry);

std::string toJson(const CanSatTelemetry& telemetry);

}  // namespace cansat
