#include <sys/wait.h>
#include <cerrno>
#include <unistd.h>

#include <iostream>

int main() {
    int value = 10;
    const pid_t child = fork();
    if (child < 0) return 1;
    if (child == 0) {
        value = 99;
        _exit(value == 99 ? 0 : 2);
    }

    int status = 0;
    while (waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) return 1;
    }
    const bool child_ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    std::cout << "parent value=" << value << " (expected 10); child changed its private copy to 99"
              << "; child_status=" << (child_ok ? "OK" : "FAIL") << '\n';
    return child_ok && value == 10 ? 0 : 1;
}
