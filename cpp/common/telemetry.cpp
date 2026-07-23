#include "telemetry.hpp"

#include "protocol.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>

namespace cansat {
namespace {

std::string jsonEscape(const std::string& s) {
    std::ostringstream out;
    for (char c : s) {
        switch (c) {
            case '"': out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            default: out << c; break;
        }
    }
    return out.str();
}

}  // namespace

std::vector<std::string> splitString(const std::string& str, char delimiter) {
    std::vector<std::string> tokens;
    std::string token;
    std::istringstream tokenStream(str);
    while (std::getline(tokenStream, token, delimiter)) {
        tokens.push_back(token);
    }
    return tokens;
}

CanSatTelemetry parseTelemetryPacket(const std::string& rawPacket) {
    CanSatTelemetry data;
    std::string trimmed = rawPacket;
    while (!trimmed.empty() && (trimmed.back() == '\n' || trimmed.back() == '\r')) {
        trimmed.pop_back();
    }

    std::vector<std::string> fields = splitString(trimmed, ',');
    if (fields.size() != 15) {
        std::cerr << "Invalid Packet Length. Expected 15 fields, got " << fields.size() << '\n';
        return data;
    }

    try {
        data.packetCount = std::stoi(fields[0]);
        data.altitude = std::stof(fields[1]);
        data.pressure = std::stof(fields[2]);
        data.temperature = std::stof(fields[3]);
        data.descentRate = std::stof(fields[4]);
        data.batteryVoltage = std::stof(fields[5]);
        data.gpsAvailable = (fields[6] == "1");
        data.latitude = std::stof(fields[7]);
        data.longitude = std::stof(fields[8]);
        data.payloadSeparated = (fields[9] == "1");
        data.parachuteDeployed = (fields[10] == "1");
        data.roll = std::stof(fields[11]);
        data.pitch = std::stof(fields[12]);
        data.yaw = std::stof(fields[13]);
        data.errorCode = fields[14];
        data.valid = true;
    } catch (const std::exception& e) {
        std::cerr << "Packet Parsing Error: " << e.what() << '\n';
        data.valid = false;
    }

    return data;
}

std::string computeErrorCode(const CanSatTelemetry& telemetry, bool separationExpected) {
    std::string code = "0000";
    // Descent-rate envelope applies only while descending (rate > 0).
    const bool descending = telemetry.descentRate > 0.0f;
    const bool descentFault = descending && (telemetry.descentRate < kDescentRateMin ||
                                             telemetry.descentRate > kDescentRateMax);
    code[0] = descentFault ? '1' : '0';
    code[1] = telemetry.gpsAvailable ? '0' : '1';
    code[2] = (separationExpected && !telemetry.payloadSeparated) ? '1' : '0';
    code[3] = telemetry.parachuteDeployed ? '1' : '0';
    return code;
}

bool validateMissionHealth(const CanSatTelemetry& telemetry) {
    if (telemetry.errorCode.size() < 4) {
        std::cerr << "WARNING: Invalid error code length\n";
        return false;
    }

    bool isHealthy = true;
    if (telemetry.errorCode[0] == '1') {
        std::cerr << "WARNING: Descent Rate Fault (Outside 8-10 m/s)\n";
        isHealthy = false;
    }
    if (telemetry.errorCode[1] == '1') {
        std::cerr << "WARNING: GPS Data Unavailable\n";
        isHealthy = false;
    }
    if (telemetry.errorCode[2] == '1') {
        std::cerr << "WARNING: Payload Separation Failure\n";
        isHealthy = false;
    }
    if (telemetry.errorCode[3] == '1') {
        std::cerr << "WARNING: Emergency Parachute Deployed\n";
        isHealthy = false;
    }
    return isHealthy;
}

std::string toCsv(const CanSatTelemetry& telemetry) {
    std::ostringstream oss;
    oss << telemetry.packetCount << ','
        << telemetry.altitude << ','
        << telemetry.pressure << ','
        << telemetry.temperature << ','
        << telemetry.descentRate << ','
        << telemetry.batteryVoltage << ','
        << (telemetry.gpsAvailable ? 1 : 0) << ','
        << telemetry.latitude << ','
        << telemetry.longitude << ','
        << (telemetry.payloadSeparated ? 1 : 0) << ','
        << (telemetry.parachuteDeployed ? 1 : 0) << ','
        << telemetry.roll << ','
        << telemetry.pitch << ','
        << telemetry.yaw << ','
        << telemetry.errorCode;
    return oss.str();
}

std::string toJson(const CanSatTelemetry& telemetry) {
    std::ostringstream oss;
    oss << '{'
        << "\"packetCount\":" << telemetry.packetCount << ','
        << "\"altitude\":" << telemetry.altitude << ','
        << "\"pressure\":" << telemetry.pressure << ','
        << "\"temperature\":" << telemetry.temperature << ','
        << "\"descentRate\":" << telemetry.descentRate << ','
        << "\"batteryVoltage\":" << telemetry.batteryVoltage << ','
        << "\"gpsAvailable\":" << (telemetry.gpsAvailable ? "true" : "false") << ','
        << "\"latitude\":" << telemetry.latitude << ','
        << "\"longitude\":" << telemetry.longitude << ','
        << "\"payloadSeparated\":" << (telemetry.payloadSeparated ? "true" : "false") << ','
        << "\"parachuteDeployed\":" << (telemetry.parachuteDeployed ? "true" : "false") << ','
        << "\"roll\":" << telemetry.roll << ','
        << "\"pitch\":" << telemetry.pitch << ','
        << "\"yaw\":" << telemetry.yaw << ','
        << "\"errorCode\":\"" << jsonEscape(telemetry.errorCode) << "\""
        << '}';
    return oss.str();
}

}  // namespace cansat
