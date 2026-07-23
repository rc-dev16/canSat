#include "telemetry.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

int main() {
    // Sample from design.md: descent 12.5 outside 8-10, GPS ok, separated, chute off → 1000
    const std::string sample =
        "104,450.2,959.2,22.4,12.5,7.4,1,28.61,77.20,1,0,0.5,1.2,-0.3,1000";

    cansat::CanSatTelemetry t = cansat::parseTelemetryPacket(sample);
    if (!t.valid) {
        std::cerr << "FAIL: parse\n";
        return 1;
    }

    const std::string code = cansat::computeErrorCode(t, false);
    if (code != "1000") {
        std::cerr << "FAIL: expected error 1000, got " << code << '\n';
        return 1;
    }

    // GPS unavailable → digit 2
    t.gpsAvailable = false;
    if (cansat::computeErrorCode(t, false) != "1100") {
        std::cerr << "FAIL: GPS digit\n";
        return 1;
    }

    // Separation expected but not separated → digit 3
    t.gpsAvailable = true;
    t.payloadSeparated = false;
    if (cansat::computeErrorCode(t, true) != "1010") {
        std::cerr << "FAIL: separation digit\n";
        return 1;
    }

    // Emergency chute → digit 4
    t.payloadSeparated = true;
    t.parachuteDeployed = true;
    t.descentRate = 9.0f;
    if (cansat::computeErrorCode(t, false) != "0001") {
        std::cerr << "FAIL: chute digit\n";
        return 1;
    }

    std::cout << "telemetry_smoke OK\n";
    return 0;
}
