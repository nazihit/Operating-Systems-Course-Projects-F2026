#include "stages.hpp"

#include "algorithms.hpp"
#include "protocol.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

constexpr std::uint32_t ERR_INPUT = 100;
constexpr std::uint32_t ERR_PROTOCOL = 200;
constexpr std::uint32_t ERR_NORMALIZE = 300;
constexpr std::uint32_t ERR_WORKER = 400;
constexpr std::uint32_t MAX_LINE_VALUES = 100000;

bool fail_to(int fd, std::uint32_t code, const std::string& message) {
    ipc::send_error(fd, code, message);
    return false;
}

bool is_numeric_token(const std::string& token) {
    std::size_t i = 0;
    if (i < token.size() && (token[i] == '+' || token[i] == '-')) ++i;

    std::size_t integer_digits = 0;
    while (i < token.size() && token[i] >= '0' && token[i] <= '9') {
        ++integer_digits;
        ++i;
    }

    std::size_t fractional_digits = 0;
    if (i < token.size() && token[i] == '.') {
        ++i;
        while (i < token.size() && token[i] >= '0' && token[i] <= '9') {
            ++fractional_digits;
            ++i;
        }
    }
    if (integer_digits == 0 && fractional_digits == 0) return false;

    if (i < token.size() && (token[i] == 'e' || token[i] == 'E')) {
        ++i;
        if (i < token.size() && (token[i] == '+' || token[i] == '-')) ++i;
        std::size_t exponent_digits = 0;
        while (i < token.size() && token[i] >= '0' && token[i] <= '9') {
            ++exponent_digits;
            ++i;
        }
        if (exponent_digits == 0) return false;
    }
    return i == token.size();
}

bool parse_value(const std::string& token, double& value) {
    if (!is_numeric_token(token)) return false;
    errno = 0;
    char* end = nullptr;
    value = std::strtod(token.c_str(), &end);
    if (end != token.c_str() + token.size() || errno == ERANGE || !std::isfinite(value)) return false;
    return std::fabs(value) <= 1e100;
}

bool send_array(int fd, std::uint64_t sequence, const std::vector<double>& values, const std::vector<std::uint8_t>& mask) {
    if (values.empty() || values.size() > MAX_LINE_VALUES || values.size() != mask.size()) return false;
    const std::uint32_t count = static_cast<std::uint32_t>(values.size());
    return ipc::write_u32(fd, ipc::DATA) && ipc::write_u64(fd, sequence) &&
           ipc::write_u32(fd, count) &&
           ipc::write_all(fd, values.data(), values.size() * sizeof(double)) &&
           ipc::write_all(fd, mask.data(), mask.size() * sizeof(std::uint8_t));
}

bool read_array(int fd, std::uint64_t& sequence, std::vector<double>& values, std::vector<std::uint8_t>& mask) {
    std::uint32_t count = 0;
    if (!ipc::read_u64(fd, sequence) || !ipc::read_u32(fd, count)) return false;
    if (count == 0 || count > MAX_LINE_VALUES) return false;
    values.resize(count);
    mask.resize(count);
    if (!ipc::read_all(fd, values.data(), values.size() * sizeof(double)) ||
        !ipc::read_all(fd, mask.data(), mask.size() * sizeof(std::uint8_t))) return false;
    for (double value : values) if (!std::isfinite(value)) return false;
    for (std::uint8_t bit : mask) if (bit > 1) return false;
    return true;
}

bool relay_error(int from_fd, int to_fd) {
    std::uint32_t code = 0;
    std::string message;
    if (!ipc::receive_error(from_fd, code, message)) {
        fail_to(to_fd, ERR_PROTOCOL, "malformed error message from previous stage");
    } else {
        ipc::send_error(to_fd, code, message);
    }
    return false;
}

bool repair_and_run_batch(const std::vector<double>& normalized, const std::vector<std::uint8_t>& mask, std::size_t window_size,
                          std::size_t first_chunk, std::size_t batch_count, int from_stage2_fd, int to_main_fd, std::vector<double>& output, std::string& error) {
    struct WorkerPipe {
        int read_fd = -1;
        int write_fd = -1;
        pid_t pid = -1;
        std::size_t chunk_id = 0;
    };

    std::vector<WorkerPipe> workers(batch_count);
    for (std::size_t i = 0; i < batch_count; ++i) {
        workers[i].chunk_id = first_chunk + i;
        int fds[2];
        if (::pipe(fds) < 0) {
            error = std::string("worker pipe failed: ") + std::strerror(errno);
            for (auto& worker : workers) {
                if (worker.read_fd >= 0) ::close(worker.read_fd);
                if (worker.write_fd >= 0) ::close(worker.write_fd);
            }
            return false;
        }
        workers[i].read_fd = fds[0];
        workers[i].write_fd = fds[1];
    }

    std::size_t launched = 0;
    for (std::size_t i = 0; i < batch_count; ++i) {
        const pid_t pid = ::fork();
        if (pid < 0) {
            error = std::string("worker fork failed: ") + std::strerror(errno);
            break;
        }
        if (pid == 0) {
            const int own_write_fd = workers[i].write_fd;
            for (const auto& worker : workers) {
                if (worker.read_fd >= 0) ::close(worker.read_fd);
                if (worker.write_fd >= 0 && worker.write_fd != own_write_fd) ::close(worker.write_fd);
            }
            ::close(from_stage2_fd);
            ::close(to_main_fd);

            const std::size_t offset = workers[i].chunk_id * window_size;
            std::vector<double> repaired;
            try {
                repaired = repair_window_values(normalized.data() + offset,
                                                 mask.data() + offset,
                                                 window_size);
            } catch (...) {
                _exit(3);
            }
            const std::uint32_t chunk_id = static_cast<std::uint32_t>(workers[i].chunk_id);
            const std::uint32_t count = static_cast<std::uint32_t>(window_size);
            const bool ok = ipc::write_u32(own_write_fd, chunk_id) &&
                            ipc::write_u32(own_write_fd, count) &&
                            ipc::write_all(own_write_fd, repaired.data(), repaired.size() * sizeof(double));
            ::close(own_write_fd);
            _exit(ok ? 0 : 2);
        }

        workers[i].pid = pid;
        ++launched;
        ::close(workers[i].write_fd);
        workers[i].write_fd = -1;
    }

    bool all_data_ok = (launched == batch_count);
    for (std::size_t i = 0; i < launched; ++i) {
        std::uint32_t returned_chunk = 0;
        std::uint32_t returned_count = 0;
        std::vector<double> repaired(window_size);
        std::string read_error;
        const bool ok = ipc::read_u32(workers[i].read_fd, returned_chunk, &read_error) &&
                        ipc::read_u32(workers[i].read_fd, returned_count, &read_error) &&
                        returned_chunk == workers[i].chunk_id &&
                        returned_count == window_size &&
                        ipc::read_all(workers[i].read_fd, repaired.data(), repaired.size() * sizeof(double), &read_error);
        ::close(workers[i].read_fd);
        workers[i].read_fd = -1;
        if (!ok) {
            all_data_ok = false;
            if (error.empty()) error = "worker returned an incomplete or invalid message";
            continue;
        }
        for (double value : repaired) {
            if (!std::isfinite(value) || value < -1e-12 || value > 1.0 + 1e-12) {
                all_data_ok = false;
                if (error.empty()) error = "worker returned a value outside the normalized range";
                break;
            }
        }
        if (all_data_ok || launched == batch_count) {
            const std::size_t offset = workers[i].chunk_id * window_size;
            std::copy(repaired.begin(), repaired.end(), output.begin() + static_cast<std::ptrdiff_t>(offset));
        }
    }

    for (std::size_t i = launched; i < batch_count; ++i) {
        if (workers[i].read_fd >= 0) ::close(workers[i].read_fd);
        if (workers[i].write_fd >= 0) ::close(workers[i].write_fd);
    }

    bool statuses_ok = true;
    for (std::size_t i = 0; i < launched; ++i) {
        int status = 0;
        pid_t waited;
        do { waited = ::waitpid(workers[i].pid, &status, 0); } while (waited < 0 && errno == EINTR);
        if (waited < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            statuses_ok = false;
            if (error.empty()) error = "worker exited unsuccessfully";
        }
    }
    return all_data_ok && statuses_ok && launched == batch_count;
}

}

int run_stage1(int path_read_fd, int to_stage2_fd) {
    std::uint32_t path_length = 0;
    if (!ipc::read_u32(path_read_fd, path_length) || path_length == 0 || path_length > 4096) {
        fail_to(to_stage2_fd, ERR_PROTOCOL, "invalid or incomplete input-path message");
        return 1;
    }

    std::string path(path_length, '\0');
    if (!ipc::read_all(path_read_fd, path.data(), path.size())) {
        fail_to(to_stage2_fd, ERR_PROTOCOL, "incomplete input-path message");
        return 1;
    }

    std::ifstream input(path);
    if (!input) {
        fail_to(to_stage2_fd, ERR_INPUT, "cannot open input file: " + path);
        return 1;
    }

    std::string line;
    std::uint64_t physical_line = 0;
    std::uint64_t sequence = 0;
    while (std::getline(input, line)) {
        ++physical_line;
        std::vector<double> values;
        std::size_t pos = 0;
        while (pos < line.size()) {
            while (pos < line.size() && (line[pos] == ' ' || line[pos] == '\t' || line[pos] == '\r')) ++pos;
            if (pos == line.size()) break;
            const std::size_t start = pos;
            while (pos < line.size() && line[pos] != ' ' && line[pos] != '\t' && line[pos] != '\r') ++pos;
            const std::string token = line.substr(start, pos - start);
            double value = 0.0;
            if (!parse_value(token, value)) {
                fail_to(to_stage2_fd, ERR_INPUT,
                        "invalid numeric token at physical line " + std::to_string(physical_line) + ": " + token);
                return 1;
            }
            values.push_back(value);
            if (values.size() > MAX_LINE_VALUES) {
                fail_to(to_stage2_fd, ERR_INPUT,
                        "more than 100000 values at physical line " + std::to_string(physical_line));
                return 1;
            }
        }

        if (values.empty()) continue;

        std::vector<std::uint8_t> mask(values.size(), 0);
        if (values.size() >= 50) {
            std::vector<double> sorted = values;
            std::sort(sorted.begin(), sorted.end());
            const std::size_t n = values.size();
            const std::size_t lower_index = (n - 1) / 50;
            const std::size_t upper_index = (49 * (n - 1) + 49) / 50;
            const double lower = sorted[lower_index];
            const double upper = sorted[upper_index];
            for (std::size_t i = 0; i < values.size(); ++i) {
                if (values[i] < lower || values[i] > upper) mask[i] = 1;
            }
        }

        if (!send_array(to_stage2_fd, sequence, values, mask)) return 1;
        ++sequence;
    }

    if (input.bad()) {
        fail_to(to_stage2_fd, ERR_INPUT, "error while reading input file near physical line " +
                std::to_string(physical_line + 1));
        return 1;
    }

    if (!ipc::write_u32(to_stage2_fd, ipc::END) || !ipc::write_u64(to_stage2_fd, sequence)) return 1;
    return 0;
}

int run_stage2(int from_stage1_fd, int to_stage3_fd) {
    std::uint64_t expected_sequence = 0;
    for (;;) {
        std::uint32_t kind = 0;
        if (!ipc::read_u32(from_stage1_fd, kind)) {
            fail_to(to_stage3_fd, ERR_PROTOCOL, "Stage 1 closed the pipe before a valid END message");
            return 1;
        }

        if (kind == ipc::DATA) {
            std::uint64_t sequence = 0;
            std::vector<double> values;
            std::vector<std::uint8_t> mask;
            if (!read_array(from_stage1_fd, sequence, values, mask) || sequence != expected_sequence) {
                fail_to(to_stage3_fd, ERR_PROTOCOL, "invalid array message received from Stage 1");
                return 1;
            }

            const auto minmax = std::minmax_element(values.begin(), values.end());
            const double minimum = *minmax.first;
            const double maximum = *minmax.second;
            if (minimum == maximum) {
                std::fill(values.begin(), values.end(), 0.0);
            } else {
                const double range = maximum - minimum;
                if (!std::isfinite(range) || range <= 0.0) {
                    fail_to(to_stage3_fd, ERR_NORMALIZE, "invalid Min-Max range");
                    return 1;
                }
                for (double& value : values) {
                    value = (value - minimum) / range;
                    if (!std::isfinite(value)) {
                        fail_to(to_stage3_fd, ERR_NORMALIZE, "non-finite Min-Max result");
                        return 1;
                    }
                    if (value < 0.0) {
                        if (value >= -1e-12) value = 0.0;
                        else {
                            fail_to(to_stage3_fd, ERR_NORMALIZE, "Min-Max result is below zero");
                            return 1;
                        }
                    }
                    if (value > 1.0) {
                        if (value <= 1.0 + 1e-12) value = 1.0;
                        else {
                            fail_to(to_stage3_fd, ERR_NORMALIZE, "Min-Max result is above one");
                            return 1;
                        }
                    }
                }
            }

            if (!send_array(to_stage3_fd, sequence, values, mask)) return 1;
            ++expected_sequence;
        } else if (kind == ipc::END) {
            std::uint64_t total_rows = 0;
            if (!ipc::read_u64(from_stage1_fd, total_rows) || total_rows != expected_sequence) {
                fail_to(to_stage3_fd, ERR_PROTOCOL, "invalid END message from Stage 1");
                return 1;
            }
            return (ipc::write_u32(to_stage3_fd, ipc::END) &&
                    ipc::write_u64(to_stage3_fd, total_rows)) ? 0 : 1;
        } else if (kind == ipc::ERROR) {
            return relay_error(from_stage1_fd, to_stage3_fd) ? 0 : 1;
        } else {
            fail_to(to_stage3_fd, ERR_PROTOCOL, "unknown message type from Stage 1");
            return 1;
        }
    }
}

int run_stage3(int from_stage2_fd, int to_main_fd, std::size_t window_size, unsigned worker_limit) {
    std::uint64_t expected_sequence = 0;
    for (;;) {
        std::uint32_t kind = 0;
        if (!ipc::read_u32(from_stage2_fd, kind)) {
            fail_to(to_main_fd, ERR_PROTOCOL, "Stage 2 closed the pipe before a valid END message");
            return 1;
        }

        if (kind == ipc::DATA) {
            std::uint64_t sequence = 0;
            std::vector<double> normalized;
            std::vector<std::uint8_t> mask;
            if (!read_array(from_stage2_fd, sequence, normalized, mask) || sequence != expected_sequence) {
                fail_to(to_main_fd, ERR_PROTOCOL, "invalid array message received from Stage 2");
                return 1;
            }

            const std::size_t count = normalized.size();
            const std::size_t chunk_count = count / window_size;
            const std::size_t processed = chunk_count * window_size;
            std::vector<double> repaired(processed, 0.0);
            std::size_t next_chunk = 0;

            while (next_chunk < chunk_count) {
                const std::size_t batch_count = std::min<std::size_t>(worker_limit, chunk_count - next_chunk);
                std::string worker_error;
                if (!repair_and_run_batch(normalized, mask, window_size,
                                          next_chunk, batch_count,
                                          from_stage2_fd, to_main_fd,
                                          repaired, worker_error)) {
                    fail_to(to_main_fd, ERR_WORKER, worker_error.empty() ? "worker batch failed" : worker_error);
                    return 1;
                }
                next_chunk += batch_count;
            }

            if (!ipc::write_u32(to_main_fd, ipc::ROW) ||
                !ipc::write_u64(to_main_fd, sequence) ||
                !ipc::write_u32(to_main_fd, static_cast<std::uint32_t>(chunk_count))) return 1;

            for (std::size_t chunk = 0; chunk < chunk_count; ++chunk) {
                const std::uint32_t chunk_id = static_cast<std::uint32_t>(chunk);
                const std::uint32_t values_count = static_cast<std::uint32_t>(window_size);
                const double* begin = repaired.data() + chunk * window_size;
                if (!ipc::write_u32(to_main_fd, chunk_id) ||
                    !ipc::write_u32(to_main_fd, values_count) ||
                    !ipc::write_all(to_main_fd, begin, window_size * sizeof(double))) return 1;
            }
            ++expected_sequence;
        } else if (kind == ipc::END) {
            std::uint64_t total_rows = 0;
            if (!ipc::read_u64(from_stage2_fd, total_rows) || total_rows != expected_sequence) {
                fail_to(to_main_fd, ERR_PROTOCOL, "invalid END message from Stage 2");
                return 1;
            }
            return (ipc::write_u32(to_main_fd, ipc::END) &&
                    ipc::write_u64(to_main_fd, total_rows)) ? 0 : 1;
        } else if (kind == ipc::ERROR) {
            return relay_error(from_stage2_fd, to_main_fd) ? 0 : 1;
        } else {
            fail_to(to_main_fd, ERR_PROTOCOL, "unknown message type from Stage 2");
            return 1;
        }
    }
}
