#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <time.h>
#include <iostream>

int main() {
    int pipe_fds[2];
    if (pipe(pipe_fds) < 0) return 1;

    const pid_t child = fork();
    if (child < 0) return 1;
    if (child == 0) {
        close(pipe_fds[0]);
        const char message = 'X';
	ssize_t bytes_written = write(pipe_fds[1], &message, 1);
	if (bytes_written != 1) {
    		_exit(1);
	}
        timespec delay{0, 900000000};
        while (nanosleep(&delay, &delay) < 0 && errno == EINTR) {}
        close(pipe_fds[1]);
        _exit(0);
    }

    close(pipe_fds[1]);
    int status = 0;
    const auto start = time(nullptr);
    char byte = 0;
    const ssize_t first_read = read(pipe_fds[0], &byte, 1);
    char extra = 0;
    ssize_t final_read = -1;
    do { final_read = read(pipe_fds[0], &extra, 1); } while (final_read < 0 && errno == EINTR);
    const auto elapsed = static_cast<long long>(time(nullptr) - start) * 1000;
    close(pipe_fds[0]);
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}

    std::cout << "first_read=" << first_read << ", EOF_read=" << final_read
              << ", EOF arrived after about " << elapsed
              << " ms because the child kept an extra write end open\n";
    return final_read == 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : 1;
}
