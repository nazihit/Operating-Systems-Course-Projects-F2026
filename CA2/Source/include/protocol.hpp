#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace ipc {

enum Message : std::uint32_t {
    DATA = 1,
    END = 2,
    ERROR = 3,
    ROW = 10
};

bool write_all(int fd, const void* data, std::size_t size, std::string* error = nullptr);
bool read_all(int fd, void* data, std::size_t size, std::string* error = nullptr);

bool write_u32(int fd, std::uint32_t value, std::string* error = nullptr);
bool read_u32(int fd, std::uint32_t& value, std::string* error = nullptr);
bool write_u64(int fd, std::uint64_t value, std::string* error = nullptr);
bool read_u64(int fd, std::uint64_t& value, std::string* error = nullptr);

bool send_error(int fd, std::uint32_t code, const std::string& message);
bool receive_error(int fd, std::uint32_t& code, std::string& message);

}
