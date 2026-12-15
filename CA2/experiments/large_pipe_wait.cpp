#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

namespace {
volatile sig_atomic_t alarm_fired = 0;
void on_alarm(int) { alarm_fired = 1; }

bool write_all(int fd, const char* data, std::size_t size) {
    std::size_t done = 0;
    while (done < size) {
        const ssize_t n = write(fd, data + done, size - done);
        if (n > 0) done += static_cast<std::size_t>(n);
        else if (n < 0 && errno == EINTR) continue;
        else return false;
    }
    return true;
}

bool read_until_eof(int fd) {
    std::vector<char> buffer(16384);
    for (;;) {
        const ssize_t n = read(fd, buffer.data(), buffer.size());
        if (n > 0) continue;
        if (n == 0) return true;
        if (errno == EINTR && !alarm_fired) continue;
        return false;
    }
}

pid_t create_writer(int read_fd, int write_fd, std::size_t bytes) {
    const pid_t child = fork();
    if (child == 0) {
        close(read_fd);
        std::vector<char> buffer(16384, 'P');
        std::size_t left = bytes;
        while (left > 0) {
            const std::size_t part = left < buffer.size() ? left : buffer.size();
            if (!write_all(write_fd, buffer.data(), part)) _exit(2);
            left -= part;
        }
        close(write_fd);
        _exit(0);
    }
    return child;
}
}

int main() {
    constexpr std::size_t bytes = 8U * 1024U * 1024U;
    struct sigaction action{};
    action.sa_handler = on_alarm;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    if (sigaction(SIGALRM, &action, nullptr) < 0) return 1;

    int blocked_pipe[2];
    if (pipe(blocked_pipe) < 0) return 1;
    const pid_t blocked_writer = create_writer(blocked_pipe[0], blocked_pipe[1], bytes);
    if (blocked_writer < 0) return 1;
    close(blocked_pipe[1]);

    alarm_fired = 0;
    alarm(1);
    int blocked_status = 0;
    pid_t waited;
    do { waited = waitpid(blocked_writer, &blocked_status, 0); }
    while (waited < 0 && errno == EINTR && !alarm_fired);
    alarm(0);

    const bool wait_timed_out = alarm_fired && waited < 0 && errno == EINTR;
    if (wait_timed_out) {
        kill(blocked_writer, SIGTERM);
        while (waitpid(blocked_writer, &blocked_status, 0) < 0 && errno == EINTR) {}
    }
    close(blocked_pipe[0]);
    if (!wait_timed_out) {
        std::cerr << "The intentionally blocked case did not time out as expected\n";
        return 1;
    }
    std::cout << "waitpid-before-read: timed out as expected (writer filled the pipe)\n";

    int drained_pipe[2];
    if (pipe(drained_pipe) < 0) return 1;
    const pid_t writer = create_writer(drained_pipe[0], drained_pipe[1], bytes);
    if (writer < 0) return 1;
    close(drained_pipe[1]);
    alarm_fired = 0;
    alarm(8);
    const bool drained = read_until_eof(drained_pipe[0]);
    alarm(0);
    close(drained_pipe[0]);
    int status = 0;
    while (waitpid(writer, &status, 0) < 0 && errno == EINTR) {}
    if (!drained || !WIFEXITED(status) || WEXITSTATUS(status) != 0) return 1;
    std::cout << "read-before-waitpid: drained 8 MiB and then collected worker successfully\n";
    return 0;
}
