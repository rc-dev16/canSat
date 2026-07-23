#include "telemetry.hpp"
#include "protocol.hpp"
#include "serial_port.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace {

std::mutex g_wsMutex;
std::vector<int> g_wsClients;
std::mutex g_linkMutex;
int g_tcpFd = -1;
cansat::SerialPort g_serial;
std::atomic<bool> g_broadcasting{true};
std::atomic<bool> g_running{true};
std::atomic<bool> g_seenApogee{false};
std::atomic<float> g_peakAltitude{0.0f};
std::atomic<bool> g_forceReconnect{false};
std::mutex g_modeMutex;
cansat::DataMode g_mode = cansat::DataMode::Simulated;
std::string g_serialPath;
int g_baud = cansat::kDefaultBaud;
std::string g_frontendRoot;
std::deque<cansat::CanSatTelemetry> g_log;
constexpr std::size_t kLogCap = 5000;

std::string jsonEscape(const std::string& s) {
    std::ostringstream out;
    for (char c : s) {
        switch (c) {
            case '"': out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\n': out << "\\n"; break;
            default: out << c; break;
        }
    }
    return out.str();
}

std::string extractJsonString(const std::string& payload, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    const auto keyPos = payload.find(needle);
    if (keyPos == std::string::npos) return {};
    const auto colon = payload.find(':', keyPos + needle.size());
    if (colon == std::string::npos) return {};
    const auto q1 = payload.find('"', colon + 1);
    if (q1 == std::string::npos) return {};
    const auto q2 = payload.find('"', q1 + 1);
    if (q2 == std::string::npos) return {};
    return payload.substr(q1 + 1, q2 - q1 - 1);
}

int extractJsonInt(const std::string& payload, const std::string& key, int fallback) {
    const std::string needle = "\"" + key + "\"";
    const auto keyPos = payload.find(needle);
    if (keyPos == std::string::npos) return fallback;
    const auto colon = payload.find(':', keyPos + needle.size());
    if (colon == std::string::npos) return fallback;
    size_t i = colon + 1;
    while (i < payload.size() && (payload[i] == ' ' || payload[i] == '\t')) ++i;
    try { return std::stoi(payload.substr(i)); } catch (...) { return fallback; }
}

uint32_t rol(uint32_t value, int bits) {
    return (value << bits) | (value >> (32 - bits));
}

std::string sha1Binary(const std::string& data) {
    uint64_t bitLen = static_cast<uint64_t>(data.size()) * 8;
    std::string msg = data;
    msg.push_back(static_cast<char>(0x80));
    while ((msg.size() % 64) != 56) msg.push_back(0x00);
    for (int i = 7; i >= 0; --i) msg.push_back(static_cast<char>((bitLen >> (i * 8)) & 0xff));

    uint32_t h0 = 0x67452301, h1 = 0xEFCDAB89, h2 = 0x98BADCFE, h3 = 0x10325476, h4 = 0xC3D2E1F0;
    for (std::size_t chunk = 0; chunk < msg.size(); chunk += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint8_t>(msg[chunk + i * 4]) << 24) |
                   (static_cast<uint8_t>(msg[chunk + i * 4 + 1]) << 16) |
                   (static_cast<uint8_t>(msg[chunk + i * 4 + 2]) << 8) |
                   (static_cast<uint8_t>(msg[chunk + i * 4 + 3]));
        }
        for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6; }
            uint32_t temp = rol(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rol(b, 30); b = a; a = temp;
        }
        h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
    }
    std::string out(20, '\0');
    uint32_t hs[5] = {h0, h1, h2, h3, h4};
    for (int i = 0; i < 5; ++i) {
        out[i * 4] = static_cast<char>((hs[i] >> 24) & 0xff);
        out[i * 4 + 1] = static_cast<char>((hs[i] >> 16) & 0xff);
        out[i * 4 + 2] = static_cast<char>((hs[i] >> 8) & 0xff);
        out[i * 4 + 3] = static_cast<char>(hs[i] & 0xff);
    }
    return out;
}

std::string base64Encode(const std::string& data) {
    static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0, valb = -6;
    for (unsigned char c : data) {
        val = (val << 8) + c; valb += 8;
        while (valb >= 0) { out.push_back(table[(val >> valb) & 0x3F]); valb -= 6; }
    }
    if (valb > -6) out.push_back(table[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}

std::string wsAcceptKey(const std::string& clientKey) {
    return base64Encode(sha1Binary(clientKey + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"));
}

std::string wsFrameText(const std::string& payload) {
    std::string frame;
    frame.push_back(static_cast<char>(0x81));
    const std::size_t len = payload.size();
    if (len < 126) frame.push_back(static_cast<char>(len));
    else if (len <= 0xFFFF) {
        frame.push_back(126);
        frame.push_back(static_cast<char>((len >> 8) & 0xff));
        frame.push_back(static_cast<char>(len & 0xff));
    } else {
        frame.push_back(127);
        for (int i = 7; i >= 0; --i) frame.push_back(static_cast<char>((len >> (i * 8)) & 0xff));
    }
    frame += payload;
    return frame;
}

bool sendAll(int fd, const std::string& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, 0);
        if (n <= 0) return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

void broadcastWs(const std::string& json) {
    const std::string frame = wsFrameText(json);
    std::lock_guard<std::mutex> lock(g_wsMutex);
    std::vector<int> alive;
    for (int fd : g_wsClients) {
        if (sendAll(fd, frame)) alive.push_back(fd);
        else ::close(fd);
    }
    g_wsClients.swap(alive);
}

std::string modeStatusJson(bool ok, const std::string& message) {
    std::lock_guard<std::mutex> lock(g_modeMutex);
    std::ostringstream oss;
    oss << "{\"type\":\"mode\",\"mode\":\"" << cansat::dataModeName(g_mode) << "\""
        << ",\"ok\":" << (ok ? "true" : "false")
        << ",\"message\":\"" << jsonEscape(message) << "\""
        << ",\"port\":\"" << jsonEscape(g_serialPath) << "\""
        << ",\"baud\":" << g_baud << "}";
    return oss.str();
}

void closeLinkLocked() {
    if (g_tcpFd >= 0) {
        ::shutdown(g_tcpFd, SHUT_RDWR);
        ::close(g_tcpFd);
        g_tcpFd = -1;
    }
    g_serial.close();
}

bool sendLinkCommand(const std::string& cmd) {
    std::lock_guard<std::mutex> lock(g_linkMutex);
    const std::string line = cmd + "\n";
    cansat::DataMode mode;
    { std::lock_guard<std::mutex> mlock(g_modeMutex); mode = g_mode; }
    if (mode == cansat::DataMode::Simulated) {
        if (g_tcpFd < 0) return false;
        return sendAll(g_tcpFd, line);
    }
    if (!g_serial.isOpen()) return false;
    return g_serial.writeAll(line);
}

bool applyMode(cansat::DataMode mode, const std::string& port, int baud, std::string& message) {
    {
        std::lock_guard<std::mutex> lock(g_modeMutex);
        g_mode = mode;
        if (!port.empty()) g_serialPath = port;
        if (baud > 0) g_baud = baud;
    }
    if (mode == cansat::DataMode::Live) {
        std::string path; int b;
        { std::lock_guard<std::mutex> lock(g_modeMutex); path = g_serialPath; b = g_baud; }
        if (path.empty()) { message = "Live mode needs a serial port path"; return false; }
        message = "Switching to live hardware on " + path + " @ " + std::to_string(b);
    } else {
        message = "Switching to simulated mode (TCP cansat_sim)";
    }
    g_forceReconnect.store(true);
    { std::lock_guard<std::mutex> lock(g_linkMutex); closeLinkLocked(); }
    return true;
}

std::string headerValue(const std::string& req, const std::string& key) {
    const std::string needle = key + ":";
    const auto pos = req.find(needle);
    if (pos == std::string::npos) return {};
    auto start = pos + needle.size();
    while (start < req.size() && (req[start] == ' ' || req[start] == '\t')) ++start;
    auto end = req.find("\r\n", start);
    if (end == std::string::npos) end = req.size();
    return req.substr(start, end - start);
}

std::string mimeType(const fs::path& path) {
    const auto ext = path.extension().string();
    if (ext == ".html") return "text/html; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".js") return "application/javascript; charset=utf-8";
    if (ext == ".json") return "application/json";
    if (ext == ".png") return "image/png";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".ico") return "image/x-icon";
    return "application/octet-stream";
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::ostringstream ss; ss << in.rdbuf();
    return ss.str();
}

void handleWsCommand(int clientFd, const std::string& payload) {
    const std::string cmd = extractJsonString(payload, "cmd");
    bool ok = true;
    std::string message = "ok";

    if (cmd == cansat::kCmdStart) {
        g_broadcasting.store(true);
        message = "Telemetry broadcast started";
    } else if (cmd == cansat::kCmdStop) {
        g_broadcasting.store(false);
        message = "Telemetry broadcast stopped";
    } else if (cmd == cansat::kCmdSyncTime) {
        const auto now = std::chrono::system_clock::now().time_since_epoch();
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
        std::ostringstream sync;
        sync << "{\"type\":\"time_sync\",\"pcEpochMs\":" << ms << "}";
        sendAll(clientFd, wsFrameText(sync.str()));
        message = "PC time synced";
    } else if (cmd == cansat::kCmdListPorts) {
        const auto ports = cansat::listSerialPorts();
        std::ostringstream oss;
        oss << "{\"type\":\"ports\",\"ports\":[";
        for (size_t i = 0; i < ports.size(); ++i) {
            if (i) oss << ',';
            oss << '"' << jsonEscape(ports[i]) << '"';
        }
        oss << "]}";
        sendAll(clientFd, wsFrameText(oss.str()));
        message = std::to_string(ports.size()) + " serial port(s) found";
    } else if (cmd == cansat::kCmdSetMode) {
        const std::string modeStr = extractJsonString(payload, "mode");
        const std::string port = extractJsonString(payload, "serialPort");
        int baud;
        { std::lock_guard<std::mutex> lock(g_modeMutex); baud = extractJsonInt(payload, "baud", g_baud); }
        cansat::DataMode mode = cansat::DataMode::Simulated;
        if (modeStr == "live" || modeStr == "LIVE" || modeStr == "hardware") mode = cansat::DataMode::Live;
        else if (modeStr == "simulated" || modeStr == "sim" || modeStr == "SIMULATED") mode = cansat::DataMode::Simulated;
        else { ok = false; message = "mode must be simulated or live"; }
        if (ok) {
            ok = applyMode(mode, port, baud, message);
            broadcastWs(modeStatusJson(ok, message));
        }
    } else if (cmd == cansat::kCmdResetPacket || cmd == cansat::kCmdManualSep ||
               cmd == cansat::kCmdEmergencyChute || cmd == cansat::kCmdRedundantAct) {
        ok = sendLinkCommand(cmd);
        message = ok ? (std::string(cmd) + " forwarded to source") : "Telemetry link unavailable";
    } else if (!cmd.empty()) {
        ok = false; message = "Unknown command";
    } else {
        ok = false; message = "Missing cmd";
    }

    std::ostringstream ack;
    ack << "{\"type\":\"ack\",\"cmd\":\"" << jsonEscape(cmd) << "\",\"ok\":"
        << (ok ? "true" : "false") << ",\"message\":\"" << jsonEscape(message) << "\"}";
    sendAll(clientFd, wsFrameText(ack.str()));
    std::cout << "[BRIDGE] CMD " << cmd << " -> " << message << '\n';
}

void handleHttpOrWs(int clientFd) {
    std::string req;
    char buf[4096];
    while (req.find("\r\n\r\n") == std::string::npos) {
        const ssize_t n = ::recv(clientFd, buf, sizeof(buf), 0);
        if (n <= 0) { ::close(clientFd); return; }
        req.append(buf, static_cast<size_t>(n));
        if (req.size() > 65536) { ::close(clientFd); return; }
    }

    std::istringstream iss(req);
    std::string method, target, version;
    iss >> method >> target >> version;
    const std::string upgrade = headerValue(req, "Upgrade");
    const bool wantsWs = target == "/ws" && upgrade.find("websocket") != std::string::npos;

    if (wantsWs) {
        const std::string key = headerValue(req, "Sec-WebSocket-Key");
        if (key.empty()) { ::close(clientFd); return; }
        std::ostringstream resp;
        resp << "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
             << "Sec-WebSocket-Accept: " << wsAcceptKey(key) << "\r\n\r\n";
        if (!sendAll(clientFd, resp.str())) { ::close(clientFd); return; }
        { std::lock_guard<std::mutex> lock(g_wsMutex); g_wsClients.push_back(clientFd); }
        std::cout << "[BRIDGE] WebSocket client connected\n";
        sendAll(clientFd, wsFrameText(modeStatusJson(true, "Current data mode")));

        std::string pending;
        while (g_running.load()) {
            const ssize_t n = ::recv(clientFd, buf, sizeof(buf), 0);
            if (n <= 0) break;
            pending.append(buf, static_cast<size_t>(n));
            while (pending.size() >= 2) {
                const unsigned char b0 = static_cast<unsigned char>(pending[0]);
                const unsigned char b1 = static_cast<unsigned char>(pending[1]);
                const bool masked = (b1 & 0x80) != 0;
                uint64_t payloadLen = b1 & 0x7f;
                std::size_t headerLen = 2;
                if (payloadLen == 126) {
                    if (pending.size() < 4) break;
                    payloadLen = (static_cast<unsigned char>(pending[2]) << 8) | static_cast<unsigned char>(pending[3]);
                    headerLen = 4;
                } else if (payloadLen == 127) {
                    if (pending.size() < 10) break;
                    payloadLen = 0;
                    for (int i = 0; i < 8; ++i) payloadLen = (payloadLen << 8) | static_cast<unsigned char>(pending[2 + i]);
                    headerLen = 10;
                }
                const std::size_t maskLen = masked ? 4 : 0;
                if (pending.size() < headerLen + maskLen + payloadLen) break;
                std::string payload = pending.substr(headerLen + maskLen, static_cast<size_t>(payloadLen));
                if (masked) {
                    const unsigned char* mask = reinterpret_cast<const unsigned char*>(pending.data() + headerLen);
                    for (std::size_t i = 0; i < payload.size(); ++i) payload[i] = static_cast<char>(payload[i] ^ mask[i % 4]);
                }
                pending.erase(0, headerLen + maskLen + static_cast<size_t>(payloadLen));
                const int opcode = b0 & 0x0f;
                if (opcode == 0x8) goto ws_done;
                if (opcode == 0x9) {
                    std::string pong; pong.push_back(static_cast<char>(0x8A));
                    pong.push_back(static_cast<char>(payload.size())); pong += payload;
                    sendAll(clientFd, pong); continue;
                }
                if (opcode != 0x1) continue;
                handleWsCommand(clientFd, payload);
            }
        }
    ws_done:
        { std::lock_guard<std::mutex> lock(g_wsMutex);
          g_wsClients.erase(std::remove(g_wsClients.begin(), g_wsClients.end(), clientFd), g_wsClients.end()); }
        ::close(clientFd);
        std::cout << "[BRIDGE] WebSocket client disconnected\n";
        return;
    }

    if (method != "GET") {
        sendAll(clientFd, "HTTP/1.1 405 Method Not Allowed\r\nConnection: close\r\n\r\n");
        ::close(clientFd); return;
    }
    std::string path = target;
    const auto q = path.find('?');
    if (q != std::string::npos) path = path.substr(0, q);
    if (path == "/") path = "/index.html";
    if (path.find("..") != std::string::npos) {
        sendAll(clientFd, "HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\n");
        ::close(clientFd); return;
    }
    fs::path filePath = fs::path(g_frontendRoot) / path.substr(1);
    std::string body = readFile(filePath);
    if (body.empty()) {
        sendAll(clientFd, "HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 9\r\n\r\nNot Found");
        ::close(clientFd); return;
    }
    std::ostringstream resp;
    resp << "HTTP/1.1 200 OK\r\nContent-Type: " << mimeType(filePath) << "\r\n"
         << "Content-Length: " << body.size() << "\r\nConnection: close\r\nCache-Control: no-cache\r\n\r\n" << body;
    sendAll(clientFd, resp.str());
    ::close(clientFd);
}

void httpServerLoop(uint16_t port) {
    const int serverFd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (serverFd < 0) { std::perror("http socket"); return; }
    int yes = 1; ::setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_addr.s_addr = INADDR_ANY; addr.sin_port = htons(port);
    if (::bind(serverFd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) { std::perror("http bind"); ::close(serverFd); return; }
    if (::listen(serverFd, 16) < 0) { std::perror("http listen"); ::close(serverFd); return; }
    std::cout << "[BRIDGE] HTTP/WS listening on http://localhost:" << port << '\n';
    while (g_running.load()) {
        sockaddr_in clientAddr{}; socklen_t len = sizeof(clientAddr);
        const int clientFd = ::accept(serverFd, reinterpret_cast<sockaddr*>(&clientAddr), &len);
        if (clientFd < 0) continue;
        std::thread(handleHttpOrWs, clientFd).detach();
    }
    ::close(serverFd);
}

int connectSimTcp() {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_port = htons(cansat::kSimPort);
    addr.sin_addr.s_addr = inet_addr(cansat::kSimHost);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) { ::close(fd); return -1; }
    return fd;
}

void processTelemetryLine(const std::string& line) {
    auto telem = cansat::parseTelemetryPacket(line);
    if (!telem.valid) return;
    if (telem.altitude >= g_peakAltitude.load()) g_peakAltitude.store(telem.altitude);
    if (telem.descentRate > 0.0f && telem.altitude < g_peakAltitude.load()) g_seenApogee.store(true);
    const bool separationExpected = g_seenApogee.load() && telem.altitude <= cansat::kSeparationAltitudeM;
    telem.errorCode = cansat::computeErrorCode(telem, separationExpected);
    cansat::validateMissionHealth(telem);
    if (g_log.size() >= kLogCap) g_log.pop_front();
    g_log.push_back(telem);
    if (g_broadcasting.load()) {
        std::ostringstream msg;
        msg << "{\"type\":\"telemetry\",\"data\":" << cansat::toJson(telem) << "}";
        broadcastWs(msg.str());
    }
}

bool openCurrentSource() {
    cansat::DataMode mode; std::string path; int baud;
    { std::lock_guard<std::mutex> lock(g_modeMutex); mode = g_mode; path = g_serialPath; baud = g_baud; }
    std::lock_guard<std::mutex> lock(g_linkMutex);
    closeLinkLocked();
    g_forceReconnect.store(false);
    if (mode == cansat::DataMode::Simulated) {
        const int fd = connectSimTcp();
        if (fd < 0) return false;
        g_tcpFd = fd;
        std::cout << "[BRIDGE] Connected to cansat_sim\n";
        return true;
    }
    if (path.empty()) { std::cerr << "[BRIDGE] Live mode: serial port not set\n"; return false; }
    if (!g_serial.open(path, baud)) return false;
    std::cout << "[BRIDGE] Connected to live kit on " << path << '\n';
    return true;
}

ssize_t readFromCurrentSource(char* chunk, size_t maxLen) {
    cansat::DataMode mode;
    { std::lock_guard<std::mutex> mlock(g_modeMutex); mode = g_mode; }
    std::lock_guard<std::mutex> lock(g_linkMutex);
    if (mode == cansat::DataMode::Simulated) {
        if (g_tcpFd < 0) return -1;
        const ssize_t n = ::recv(g_tcpFd, chunk, maxLen, 0);
        // On a blocking TCP socket, 0 means the peer closed — treat as link loss.
        if (n == 0) return -1;
        return n;
    }
    if (!g_serial.isOpen()) return -1;
    return g_serial.readSome(chunk, maxLen);
}

void telemetryLoop() {
    while (g_running.load()) {
        cansat::DataMode mode;
        { std::lock_guard<std::mutex> lock(g_modeMutex); mode = g_mode; }
        while (g_running.load() && !g_forceReconnect.load()) {
            if (openCurrentSource()) break;
            if (mode == cansat::DataMode::Simulated) {
                std::cerr << "[BRIDGE] Waiting for cansat_sim on " << cansat::kSimHost << ':' << cansat::kSimPort << "...\n"
                          << std::flush;
            } else {
                std::string path; { std::lock_guard<std::mutex> lock(g_modeMutex); path = g_serialPath; }
                std::cerr << "[BRIDGE] Waiting for live serial " << (path.empty() ? "(no port set)" : path) << "...\n"
                          << std::flush;
            }
            std::this_thread::sleep_for(std::chrono::seconds(1));
            { std::lock_guard<std::mutex> lock(g_modeMutex); mode = g_mode; }
        }
        if (!g_running.load()) break;
        if (g_forceReconnect.load()) continue;

        std::string buffer; char chunk[1024];
        while (g_running.load() && !g_forceReconnect.load()) {
            cansat::DataMode modeNow;
            { std::lock_guard<std::mutex> lock(g_modeMutex); modeNow = g_mode; }
            const ssize_t n = readFromCurrentSource(chunk, sizeof(chunk));
            if (n < 0) break;
            // Serial idle (no bytes yet) — wait; TCP EOF already mapped to -1 above.
            if (n == 0) {
                if (modeNow == cansat::DataMode::Simulated) break;
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                continue;
            }
            buffer.append(chunk, static_cast<size_t>(n));
            std::size_t pos;
            while ((pos = buffer.find('\n')) != std::string::npos) {
                std::string line = buffer.substr(0, pos);
                buffer.erase(0, pos + 1);
                processTelemetryLine(line);
            }
        }
        { std::lock_guard<std::mutex> lock(g_linkMutex); closeLinkLocked(); }
        if (g_forceReconnect.load()) std::cout << "[BRIDGE] Reconnecting for mode/port change\n" << std::flush;
        else std::cerr << "[BRIDGE] Lost telemetry source connection — will retry\n" << std::flush;
    }
}

std::string resolveFrontendRoot(const std::vector<std::string>& args, const char* argv0) {
    std::vector<fs::path> candidates;
    for (const auto& a : args) {
        if (!a.empty() && a[0] != '-') { candidates.emplace_back(a); break; }
    }
    candidates.emplace_back("frontend");
    candidates.emplace_back("../frontend");
    candidates.emplace_back("../../frontend");
    const fs::path exe = fs::absolute(fs::path(argv0)).parent_path();
    candidates.push_back(exe / "frontend");
    candidates.push_back(exe / "../frontend");
    candidates.push_back(exe / "../../frontend");
    for (const auto& c : candidates) {
        if (fs::exists(c / "index.html")) return fs::weakly_canonical(c).string();
    }
    return "frontend";
}

void parseCli(int argc, char** argv) {
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--port" && i + 1 < argc) g_serialPath = argv[++i];
        else if (a == "--baud" && i + 1 < argc) g_baud = std::stoi(argv[++i]);
        else if (a == "--live") g_mode = cansat::DataMode::Live;
        else if (a == "--sim") g_mode = cansat::DataMode::Simulated;
        else args.push_back(a);
    }
    g_frontendRoot = resolveFrontendRoot(args, argv[0]);
}

}  // namespace

int main(int argc, char** argv) {
    parseCli(argc, argv);
    std::cout << "[BRIDGE] Serving frontend from " << g_frontendRoot << '\n';
    std::cout << "[BRIDGE] Data mode: " << cansat::dataModeName(g_mode);
    if (g_mode == cansat::DataMode::Live) std::cout << " port=" << g_serialPath << " baud=" << g_baud;
    std::cout << '\n';

    std::thread httpThread(httpServerLoop, cansat::kHttpPort);
    std::thread telemThread(telemetryLoop);
    std::cout << "[BRIDGE] Press Ctrl+C to exit\n";
    while (g_running.load()) std::this_thread::sleep_for(std::chrono::seconds(1));
    g_running.store(false);
    g_forceReconnect.store(true);
    { std::lock_guard<std::mutex> lock(g_linkMutex); closeLinkLocked(); }
    if (httpThread.joinable()) httpThread.join();
    if (telemThread.joinable()) telemThread.join();
    return 0;
}
