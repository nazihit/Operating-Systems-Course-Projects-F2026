#include "protocol.hpp"

#include <cerrno>
#include <algorithm>
#include <cstring>
#include <unistd.h>

namespace ipc {

bool write_all(int fd, const void* data, std::size_t size, std::string* error) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    std::size_t done = 0;
    while (done < size) {
        const ssize_t n = ::write(fd, bytes + done, size - done);
        if (n > 0) {
            done += static_cast<std::size_t>(n);
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (error) *error = (n == 0) ? "write returned zero" : std::strerror(errno);
        return false;
    }
    return true;
}

bool read_all(int fd, void* data, std::size_t size, std::string* error) {
    auto* bytes = static_cast<unsigned char*>(data);
    std::size_t done = 0;
    while (done < size) {
        const ssize_t n = ::read(fd, bytes + done, size - done);
        if (n > 0) {
            done += static_cast<std::size_t>(n);
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (error) {
            if (n == 0) *error = "unexpected EOF in IPC message";
            else *error = std::strerror(errno);
        }
        return false;
    }
    return true;
}

bool write_u32(int fd, std::uint32_t value, std::string* error) {
    return write_all(fd, &value, sizeof(value), error);
}

bool read_u32(int fd, std::uint32_t& value, std::string* error) {
    return read_all(fd, &value, sizeof(value), error);
}

bool write_u64(int fd, std::uint64_t value, std::string* error) {
    return write_all(fd, &value, sizeof(value), error);
}

bool read_u64(int fd, std::uint64_t& value, std::string* error) {
    return read_all(fd, &value, sizeof(value), error);
}

bool send_error(int fd, std::uint32_t code, const std::string& message) {
    const std::uint32_t length = static_cast<std::uint32_t>(std::min<std::size_t>(message.size(), 2048));
    if (!write_u32(fd, ERROR) || !write_u32(fd, code) || !write_u32(fd, length)) return false;
    return length == 0 || write_all(fd, message.data(), length);
}

bool receive_error(int fd, std::uint32_t& code, std::string& message) {
    std::uint32_t length = 0;
    if (!read_u32(fd, code) || !read_u32(fd, length)) return false;
    if (length > 2048) return false;
    message.assign(length, '\0');
    return length == 0 || read_all(fd, message.data(), length);
}

}
