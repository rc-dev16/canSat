#pragma once

#include <string>
#include <vector>

namespace cansat {

class SerialPort {
public:
    SerialPort() = default;
    ~SerialPort();

    SerialPort(const SerialPort&) = delete;
    SerialPort& operator=(const SerialPort&) = delete;

    bool open(const std::string& path, int baud);
    void close();
    bool isOpen() const { return fd_ >= 0; }
    int fd() const { return fd_; }

    // Non-blocking-ish read: returns bytes read, 0 on timeout/none, -1 on error.
    ssize_t readSome(char* buf, size_t maxLen);
    bool writeAll(const std::string& data);

private:
    int fd_ = -1;
};

std::vector<std::string> listSerialPorts();
int baudToFlag(int baud);

}  // namespace cansat
