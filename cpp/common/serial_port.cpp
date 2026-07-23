#include "serial_port.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <iostream>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

namespace cansat {
namespace {

bool looksLikeSerial(const std::string& name) {
    if (name.rfind("tty.", 0) == 0 || name.rfind("cu.", 0) == 0) {
        return name.find("usb") != std::string::npos ||
               name.find("USB") != std::string::npos ||
               name.find("modem") != std::string::npos ||
               name.find("serial") != std::string::npos ||
               name.find("SLAB") != std::string::npos ||
               name.find("wchusb") != std::string::npos ||
               name.find("ACM") != std::string::npos;
    }
    if (name.rfind("ttyUSB", 0) == 0 || name.rfind("ttyACM", 0) == 0) {
        return true;
    }
    return false;
}

}  // namespace

int baudToFlag(int baud) {
    switch (baud) {
        case 4800: return B4800;
        case 9600: return B9600;
        case 19200: return B19200;
        case 38400: return B38400;
        case 57600: return B57600;
        case 115200: return B115200;
        case 230400: return B230400;
        default: return B9600;
    }
}

SerialPort::~SerialPort() {
    close();
}

bool SerialPort::open(const std::string& path, int baud) {
    close();
    fd_ = ::open(path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd_ < 0) {
        std::cerr << "[SERIAL] open failed " << path << ": " << std::strerror(errno) << '\n';
        return false;
    }

    termios tty{};
    if (tcgetattr(fd_, &tty) != 0) {
        std::cerr << "[SERIAL] tcgetattr failed: " << std::strerror(errno) << '\n';
        close();
        return false;
    }

    cfmakeraw(&tty);
    const speed_t speed = static_cast<speed_t>(baudToFlag(baud));
    cfsetispeed(&tty, speed);
    cfsetospeed(&tty, speed);
    tty.c_cflag |= (CLOCAL | CREAD);
    tty.c_cflag &= ~CRTSCTS;
    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 1;  // 100ms

    if (tcsetattr(fd_, TCSANOW, &tty) != 0) {
        std::cerr << "[SERIAL] tcsetattr failed: " << std::strerror(errno) << '\n';
        close();
        return false;
    }

    // Clear O_NONBLOCK for simpler blocking reads with VTIME.
    int flags = fcntl(fd_, F_GETFL, 0);
    if (flags >= 0) {
        fcntl(fd_, F_SETFL, flags & ~O_NONBLOCK);
    }

    tcflush(fd_, TCIOFLUSH);
    std::cout << "[SERIAL] Opened " << path << " @ " << baud << " baud\n";
    return true;
}

void SerialPort::close() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

ssize_t SerialPort::readSome(char* buf, size_t maxLen) {
    if (fd_ < 0) {
        return -1;
    }
    const ssize_t n = ::read(fd_, buf, maxLen);
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
            return 0;
        }
        return -1;
    }
    return n;
}

bool SerialPort::writeAll(const std::string& data) {
    if (fd_ < 0) {
        return false;
    }
    size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t n = ::write(fd_, data.data() + sent, data.size() - sent);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

std::vector<std::string> listSerialPorts() {
    std::vector<std::string> ports;
    DIR* dir = opendir("/dev");
    if (!dir) {
        return ports;
    }
    while (dirent* ent = readdir(dir)) {
        const std::string name = ent->d_name;
        if (looksLikeSerial(name)) {
            ports.push_back("/dev/" + name);
        }
    }
    closedir(dir);
    std::sort(ports.begin(), ports.end());
    return ports;
}

}  // namespace cansat
