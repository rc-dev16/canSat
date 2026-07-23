#include "telemetry.hpp"
#include "protocol.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <chrono>
#include <atomic>
#include <algorithm>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {

std::mutex g_stateMutex;
std::atomic<bool> g_running{true};

struct SimState {
    int packetCount = 0;
    float altitude = 0.0f;
    float peakAltitude = 0.0f;
    bool ascending = true;
    bool payloadSeparated = false;
    bool parachuteDeployed = false;
    bool redundantActive = false;
    bool gpsAvailable = true;
    float latitude = 28.6139f;
    float longitude = 77.2090f;
    float batteryVoltage = 8.2f;
    float roll = 0.0f;
    float pitch = 0.0f;
    float yaw = 0.0f;
    int faultInjectCounter = 0;
    int groundedDwell = 0;  // packets spent on ground before next flight loop
};

float phaseNoise(int packet, float amplitude, float freq) {
    return amplitude * std::sin(packet * freq);
}

void restartFlight(SimState& state) {
    state.ascending = true;
    state.altitude = 0.0f;
    state.peakAltitude = 0.0f;
    state.payloadSeparated = false;
    state.parachuteDeployed = false;
    state.groundedDwell = 0;
    state.batteryVoltage = std::min(8.4f, state.batteryVoltage + 0.15f);
    std::cout << "[SIM] Restarting flight profile (loop) at packet "
              << state.packetCount << '\n';
}

void applyCommand(SimState& state, const std::string& cmd) {
    if (cmd == cansat::kCmdManualSep) {
        state.payloadSeparated = true;
        std::cout << "[SIM] Command MANUAL_SEP accepted\n";
    } else if (cmd == cansat::kCmdEmergencyChute) {
        state.parachuteDeployed = true;
        std::cout << "[SIM] Command EMERGENCY_CHUTE accepted\n";
    } else if (cmd == cansat::kCmdRedundantAct) {
        state.redundantActive = true;
        std::cout << "[SIM] Command REDUNDANT_ACT accepted\n";
    } else if (cmd == cansat::kCmdResetPacket) {
        state.packetCount = 0;
        restartFlight(state);
        std::cout << "[SIM] Command RESET_PACKET accepted\n";
    } else {
        std::cout << "[SIM] Unknown command: " << cmd << '\n';
    }
}

cansat::CanSatTelemetry generatePacket(SimState& state) {
    cansat::CanSatTelemetry t;
    ++state.packetCount;
    t.packetCount = state.packetCount;

    // Ballistic profile: climb → descend → short ground dwell → loop again
    // so graphs keep showing variation during long demos.
    if (state.ascending) {
        const float climb = 22.0f + phaseNoise(state.packetCount, 3.0f, 0.37f);
        state.altitude += climb;
        t.descentRate = -climb;
        if (state.altitude >= 500.0f) {
            state.ascending = false;
            state.peakAltitude = state.altitude;
        }
    } else if (state.altitude > 0.0f) {
        float rate = state.parachuteDeployed ? 12.5f : 9.0f;
        ++state.faultInjectCounter;
        if (!state.parachuteDeployed && (state.faultInjectCounter % 25) == 0) {
            rate = 11.5f;
        }
        // Continuous small variation so descent chart is never a flat line.
        rate += phaseNoise(state.packetCount, 0.35f, 0.55f);
        state.altitude = std::max(0.0f, state.altitude - rate);
        t.descentRate = rate;
        if (state.altitude <= 0.0f) {
            state.altitude = 0.0f;
            t.descentRate = 0.0f;
            state.groundedDwell = 0;
        }
    } else {
        // On ground: brief dwell, then relaunch.
        ++state.groundedDwell;
        t.descentRate = phaseNoise(state.packetCount, 0.05f, 0.9f);
        if (state.groundedDwell >= 8) {
            restartFlight(state);
            t.descentRate = -22.0f;
        }
    }

    t.altitude = state.altitude + phaseNoise(state.packetCount, 0.8f, 0.41f);
    if (t.altitude < 0.0f) {
        t.altitude = 0.0f;
    }

    // ISA-ish pressure/temp with visible sensor noise for graph motion.
    t.pressure = 1013.25f * std::exp(-t.altitude / 8500.0f) +
                 phaseNoise(state.packetCount, 1.2f, 0.29f);
    t.temperature = 25.0f - t.altitude * 0.0065f +
                    phaseNoise(state.packetCount, 0.4f, 0.33f);

    // Brief GPS dropout every ~50 packets for digit-2 demo.
    state.gpsAvailable = (state.packetCount % 50) != 0;
    t.gpsAvailable = state.gpsAvailable;

    if (t.gpsAvailable) {
        state.latitude += 0.00005f + phaseNoise(state.packetCount, 0.00001f, 0.2f);
        state.longitude += 0.00003f + phaseNoise(state.packetCount, 0.000008f, 0.23f);
    }
    t.latitude = state.latitude;
    t.longitude = state.longitude;

    // Auto-separation near 400 m on descent if not already commanded.
    if (!state.ascending && state.altitude < cansat::kSeparationAltitudeM &&
        state.altitude > 0.0f && !state.payloadSeparated) {
        if (state.altitude < 350.0f) {
            state.payloadSeparated = true;
        }
    }
    t.payloadSeparated = state.payloadSeparated;
    t.parachuteDeployed = state.parachuteDeployed;

    state.roll = 8.0f * std::sin(state.packetCount * 0.15f);
    state.pitch = 5.0f * std::cos(state.packetCount * 0.11f);
    state.yaw = std::fmod(state.yaw + 3.0f, 360.0f);
    t.roll = state.roll;
    t.pitch = state.pitch;
    t.yaw = state.yaw;

    state.batteryVoltage =
        std::max(6.5f, state.batteryVoltage - 0.004f +
                           phaseNoise(state.packetCount, 0.015f, 0.48f));
    if (state.redundantActive) {
        state.batteryVoltage = std::min(8.4f, state.batteryVoltage + 0.02f);
    }
    t.batteryVoltage = state.batteryVoltage;

    const bool separationExpected =
        !state.ascending && state.peakAltitude > 0.0f && state.altitude > 0.0f &&
        state.altitude <= cansat::kSeparationAltitudeM;
    t.errorCode = cansat::computeErrorCode(t, separationExpected);
    t.valid = true;
    return t;
}

void clientReader(int clientFd, SimState* state) {
    std::string buffer;
    char chunk[256];
    while (g_running.load()) {
        const ssize_t n = ::recv(clientFd, chunk, sizeof(chunk), 0);
        if (n <= 0) {
            break;
        }
        buffer.append(chunk, static_cast<size_t>(n));
        std::size_t pos;
        while ((pos = buffer.find('\n')) != std::string::npos) {
            std::string line = buffer.substr(0, pos);
            buffer.erase(0, pos + 1);
            while (!line.empty() && (line.back() == '\r')) {
                line.pop_back();
            }
            if (line.empty()) {
                continue;
            }
            std::lock_guard<std::mutex> lock(g_stateMutex);
            applyCommand(*state, line);
        }
    }
}

}  // namespace

int main() {
    SimState state;

    const int serverFd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (serverFd < 0) {
        std::perror("socket");
        return 1;
    }

    int yes = 1;
    ::setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(cansat::kSimPort);
    addr.sin_addr.s_addr = inet_addr(cansat::kSimHost);

    if (::bind(serverFd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        std::perror("bind");
        ::close(serverFd);
        return 1;
    }
    if (::listen(serverFd, 1) < 0) {
        std::perror("listen");
        ::close(serverFd);
        return 1;
    }

    std::cout << "[SIM] CanSat simulator listening on "
              << cansat::kSimHost << ':' << cansat::kSimPort << '\n';

    while (g_running.load()) {
        std::cout << "[SIM] Waiting for GCS bridge...\n";
        sockaddr_in clientAddr{};
        socklen_t clientLen = sizeof(clientAddr);
        const int clientFd =
            ::accept(serverFd, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);
        if (clientFd < 0) {
            std::perror("accept");
            continue;
        }

        std::cout << "[SIM] GCS connected\n";
        std::thread reader(clientReader, clientFd, &state);

        while (g_running.load()) {
            cansat::CanSatTelemetry packet;
            {
                std::lock_guard<std::mutex> lock(g_stateMutex);
                packet = generatePacket(state);
            }
            const std::string line = cansat::toCsv(packet) + "\n";
            const ssize_t sent = ::send(clientFd, line.data(), line.size(), 0);
            if (sent < 0) {
                std::perror("send");
                break;
            }
            std::cout << "[SIM] TX " << line;
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }

        g_running.store(false);
        ::shutdown(clientFd, SHUT_RDWR);
        if (reader.joinable()) {
            reader.join();
        }
        ::close(clientFd);
        g_running.store(true);
        std::cout << "[SIM] GCS disconnected; ready for reconnect\n";
    }

    ::close(serverFd);
    return 0;
}
