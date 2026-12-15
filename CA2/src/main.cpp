#include "protocol.hpp"
#include "stages.hpp"

#include <cerrno>
#include <csignal>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <iomanip>
#include <locale>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace {

constexpr std::size_t DEFAULT_WINDOW = 44100;
constexpr unsigned DEFAULT_WORKERS = 4;
constexpr std::size_t MIN_WINDOW = 2;
constexpr std::size_t MAX_WINDOW = 44100;
constexpr unsigned MAX_WORKERS = 4;
constexpr std::uint32_t MAX_CHUNKS_PER_ROW = 50000;

struct PipeSet {
    int path[2] = {-1, -1};
    int stage12[2] = {-1, -1};
    int stage23[2] = {-1, -1};
    int stage3main[2] = {-1, -1};
};

bool parse_positive_integer(const char* text, unsigned long long& value) {
    if (!text || *text == '\0') return false;
    for (const char* p = text; *p; ++p) if (*p < '0' || *p > '9') return false;
    errno = 0;
    char* end = nullptr;
    const unsigned long long parsed = std::strtoull(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0' || parsed == 0) return false;
    value = parsed;
    return true;
}

void close_one(int& fd) {
    if (fd >= 0) {
        ::close(fd);
        fd = -1;
    }
}

void close_all(PipeSet& pipes) {
    close_one(pipes.path[0]); close_one(pipes.path[1]);
    close_one(pipes.stage12[0]); close_one(pipes.stage12[1]);
    close_one(pipes.stage23[0]); close_one(pipes.stage23[1]);
    close_one(pipes.stage3main[0]); close_one(pipes.stage3main[1]);
}

bool create_pipes(PipeSet& pipes, std::string& error) {
    int* all[] = {pipes.path, pipes.stage12, pipes.stage23, pipes.stage3main};
    for (int* pair : all) {
        if (::pipe(pair) < 0) {
            error = std::string("pipe failed: ") + std::strerror(errno);
            close_all(pipes);
            return false;
        }
    }
    return true;
}

bool wait_for(pid_t pid, int& status) {
    if (pid <= 0) return true;
    pid_t result;
    do { result = ::waitpid(pid, &status, 0); } while (result < 0 && errno == EINTR);
    return result == pid;
}

void stop_and_reap(const std::vector<pid_t>& pids) {
    for (pid_t pid : pids) if (pid > 0) ::kill(pid, SIGTERM);
    for (pid_t pid : pids) {
        if (pid > 0) {
            int status = 0;
            wait_for(pid, status);
        }
    }
}

bool make_temp_file(std::string& path, int& fd) {
    for (unsigned attempt = 0; attempt < 100; ++attempt) {
        path = ".output.txt.tmp." + std::to_string(::getpid()) + "." + std::to_string(attempt);
        fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (fd >= 0) return true;
        if (errno != EEXIST) return false;
    }
    errno = EEXIST;
    return false;
}

bool write_text(int fd, const std::string& text, std::string& error) {
    return ipc::write_all(fd, text.data(), text.size(), &error);
}

bool write_row_to_file(int fd, std::uint64_t sequence,
                       const std::vector<std::vector<double>>& chunks,
                       std::string& error) {
    std::ostringstream line;
    line << "ROW " << sequence << ' ' << chunks.size() << '\n';
    for (std::size_t chunk = 0; chunk < chunks.size(); ++chunk) {
        line << "CHUNK " << chunk;
        for (double value : chunks[chunk]) {
            if (!std::isfinite(value) || value < -1e-12 || value > 1.0 + 1e-12) {
                error = "received value outside normalized range";
                return false;
            }
            line << ' ' << std::fixed << std::setprecision(6) << value;
        }
        line << '\n';
    }
    return write_text(fd, line.str(), error);
}

bool read_and_write_results(int result_fd, int output_fd, std::size_t window_size, std::uint64_t& total_rows, bool& write_failed, std::string& error, bool& received_end) {
    total_rows = 0;
    received_end = false;
    for (;;) {
        std::uint32_t kind = 0;
        if (!ipc::read_u32(result_fd, kind, &error)) {
            if (error.empty()) error = "missing result message";
            return false;
        }

        if (kind == ipc::ROW) {
            std::uint64_t sequence = 0;
            std::uint32_t chunk_count = 0;
            if (!ipc::read_u64(result_fd, sequence, &error) ||
                !ipc::read_u32(result_fd, chunk_count, &error)) return false;
            if (sequence != total_rows || chunk_count > MAX_CHUNKS_PER_ROW) {
                error = "out-of-order or invalid ROW message";
                return false;
            }

            std::vector<std::vector<double>> chunks;
            chunks.reserve(chunk_count);
            for (std::uint32_t chunk = 0; chunk < chunk_count; ++chunk) {
                std::uint32_t chunk_id = 0;
                std::uint32_t count = 0;
                if (!ipc::read_u32(result_fd, chunk_id, &error) ||
                    !ipc::read_u32(result_fd, count, &error)) return false;
                if (chunk_id != chunk || count != window_size) {
                    error = "invalid chunk identifier or sample count";
                    return false;
                }
                std::vector<double> values(count);
                if (!ipc::read_all(result_fd, values.data(), values.size() * sizeof(double), &error)) return false;
                for (double value : values) {
                    if (!std::isfinite(value) || value < -1e-12 || value > 1.0 + 1e-12) {
                        error = "invalid normalized value in result message";
                        return false;
                    }
                }
                chunks.push_back(std::move(values));
            }

            if (!write_failed) {
                std::string write_error;
                if (!write_row_to_file(output_fd, sequence, chunks, write_error)) {
                    write_failed = true;
                    error = "failed writing temporary output: " + write_error;
                }
            }
            ++total_rows;
        } else if (kind == ipc::END) {
            std::uint64_t declared_rows = 0;
            if (!ipc::read_u64(result_fd, declared_rows, &error)) return false;
            if (declared_rows != total_rows) {
                error = "END row count does not match received ROW records";
                return false;
            }
            char extra = 0;
            for (;;) {
                const ssize_t n = ::read(result_fd, &extra, 1);
                if (n == 0) break;
                if (n < 0 && errno == EINTR) continue;
                if (n < 0) error = std::string("error checking result EOF: ") + std::strerror(errno);
                else error = "unexpected bytes after END message";
                return false;
            }
            received_end = true;
            return true;
        } else if (kind == ipc::ERROR) {
            std::uint32_t code = 0;
            std::string message;
            if (!ipc::receive_error(result_fd, code, message)) {
                error = "malformed ERROR message from Stage 3";
            } else {
                error = "pipeline error " + std::to_string(code) + ": " + message;
            }
            return false;
        } else {
            error = "unknown message type from Stage 3";
            return false;
        }
    }
}

}

int main(int argc, char* argv[]) {
    std::locale::global(std::locale::classic());
    if (argc < 2 || argc > 4 || !argv[1] || argv[1][0] == '\0') {
        std::cerr << "Usage: ./os_project2 <input-file> [W [C]]\n";
        return 2;
    }

    std::size_t window_size = DEFAULT_WINDOW;
    unsigned worker_limit = DEFAULT_WORKERS;
    unsigned long long parsed = 0;

    if (argc >= 3) {
        if (!parse_positive_integer(argv[2], parsed) || parsed < MIN_WINDOW || parsed > MAX_WINDOW) {
            std::cerr << "Invalid W: expected a decimal integer in [2, 44100]\n";
            return 2;
        }
        window_size = static_cast<std::size_t>(parsed);
    }
    if (argc == 4) {
        if (!parse_positive_integer(argv[3], parsed) || parsed < 1 || parsed > MAX_WORKERS) {
            std::cerr << "Invalid C: expected a decimal integer in [1, 4]\n";
            return 2;
        }
        worker_limit = static_cast<unsigned>(parsed);
    }

    std::signal(SIGPIPE, SIG_IGN);

    PipeSet pipes;
    std::string error;
    if (!create_pipes(pipes, error)) {
        std::cerr << error << '\n';
        return 1;
    }

    std::vector<pid_t> children;
    children.reserve(3);

    pid_t stage1 = ::fork();
    if (stage1 == 0) {
        ::close(pipes.path[1]);
        ::close(pipes.stage12[0]);
        ::close(pipes.stage23[0]); ::close(pipes.stage23[1]);
        ::close(pipes.stage3main[0]); ::close(pipes.stage3main[1]);
        const int result = run_stage1(pipes.path[0], pipes.stage12[1]);
        ::close(pipes.path[0]); ::close(pipes.stage12[1]);
        _exit(result);
    }
    if (stage1 < 0) {
        error = std::string("fork Stage 1 failed: ") + std::strerror(errno);
        close_all(pipes);
        std::cerr << error << '\n';
        return 1;
    }
    children.push_back(stage1);

    pid_t stage2 = ::fork();
    if (stage2 == 0) {
        ::close(pipes.path[0]); ::close(pipes.path[1]);
        ::close(pipes.stage12[1]);
        ::close(pipes.stage23[0]);
        ::close(pipes.stage3main[0]); ::close(pipes.stage3main[1]);
        const int result = run_stage2(pipes.stage12[0], pipes.stage23[1]);
        ::close(pipes.stage12[0]); ::close(pipes.stage23[1]);
        _exit(result);
    }
    if (stage2 < 0) {
        error = std::string("fork Stage 2 failed: ") + std::strerror(errno);
        close_all(pipes);
        stop_and_reap(children);
        std::cerr << error << '\n';
        return 1;
    }
    children.push_back(stage2);

    pid_t stage3 = ::fork();
    if (stage3 == 0) {
        ::close(pipes.path[0]); ::close(pipes.path[1]);
        ::close(pipes.stage12[0]); ::close(pipes.stage12[1]);
        ::close(pipes.stage23[1]);
        ::close(pipes.stage3main[0]);
        const int result = run_stage3(pipes.stage23[0], pipes.stage3main[1],
                                      window_size, worker_limit);
        ::close(pipes.stage23[0]); ::close(pipes.stage3main[1]);
        _exit(result);
    }
    if (stage3 < 0) {
        error = std::string("fork Stage 3 failed: ") + std::strerror(errno);
        close_all(pipes);
        stop_and_reap(children);
        std::cerr << error << '\n';
        return 1;
    }
    children.push_back(stage3);

    ::close(pipes.path[0]); pipes.path[0] = -1;
    ::close(pipes.stage12[0]); pipes.stage12[0] = -1;
    ::close(pipes.stage12[1]); pipes.stage12[1] = -1;
    ::close(pipes.stage23[0]); pipes.stage23[0] = -1;
    ::close(pipes.stage23[1]); pipes.stage23[1] = -1;
    ::close(pipes.stage3main[1]); pipes.stage3main[1] = -1;

    std::string temp_path;
    int temp_fd = -1;
    if (!make_temp_file(temp_path, temp_fd)) {
        error = std::string("cannot create temporary output: ") + std::strerror(errno);
        close_one(pipes.path[1]);
        close_one(pipes.stage3main[0]);
        stop_and_reap(children);
        std::cerr << error << '\n';
        return 1;
    }

    const std::string input_path(argv[1]);
    const std::uint32_t path_length = static_cast<std::uint32_t>(input_path.size());
    bool path_sent = input_path.size() <= 4096 && path_length > 0 &&
                     ipc::write_u32(pipes.path[1], path_length, &error) &&
                     ipc::write_all(pipes.path[1], input_path.data(), input_path.size(), &error);
    close_one(pipes.path[1]);

    if (!path_sent) {
        if (error.empty()) error = "input path is longer than 4096 bytes";
        close_one(pipes.stage3main[0]);
        close_one(temp_fd);
        ::unlink(temp_path.c_str());
        stop_and_reap(children);
        std::cerr << error << '\n';
        return 1;
    }

    std::uint64_t total_rows = 0;
    bool write_failed = false;
    bool received_end = false;
    const bool protocol_ok = read_and_write_results(pipes.stage3main[0], temp_fd,
                                                    window_size, total_rows,
                                                    write_failed, error, received_end);
    close_one(pipes.stage3main[0]);

    bool child_status_ok = true;
    for (pid_t pid : children) {
        int status = 0;
        if (!wait_for(pid, status) || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            child_status_ok = false;
        }
    }

    bool file_ok = !write_failed;
    if (file_ok && protocol_ok && received_end && child_status_ok) {
        if (::fsync(temp_fd) < 0) {
            error = std::string("fsync failed: ") + std::strerror(errno);
            file_ok = false;
        }
    }
    if (::close(temp_fd) < 0) {
        if (error.empty()) error = std::string("closing temporary output failed: ") + std::strerror(errno);
        file_ok = false;
    }

    if (file_ok && protocol_ok && received_end && child_status_ok) {
        if (::rename(temp_path.c_str(), "output.txt") < 0) {
            error = std::string("cannot publish output.txt: ") + std::strerror(errno);
            ::unlink(temp_path.c_str());
            std::cerr << error << '\n';
            return 1;
        }
        return 0;
    }

    ::unlink(temp_path.c_str());
    if (error.empty()) {
        if (!child_status_ok) error = "one or more Stage processes exited unsuccessfully";
        else if (!protocol_ok || !received_end) error = "pipeline did not produce a valid successful END";
        else if (write_failed) error = "failed writing temporary output";
        else error = "pipeline failed";
    }
    std::cerr << error << '\n';
    return 1;
}
